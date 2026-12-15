"""将已构建的 PAL4 ExeFS 打包为直接运行的 NSP，并解包核验。

密钥只从调用方提供的原位置读取，不复制到输出或归档。
在 Windows 上通过 WSL 使用 devkitPro 与用户指定的 hacBrewPack。
"""
import argparse
import hashlib
import json
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / 'tools' / 'portable'))
from switch_capture_metadata import enable_capture, require_capture


def sha(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def linux_path(path):
    path = path.resolve()
    if not path.drive or len(path.drive) != 2:
        raise ValueError('Expected a Windows drive path')
    return '/mnt/' + path.drive[0].lower() + path.as_posix()[2:]


def run_wsl(arguments, cwd, log):
    process = subprocess.run(['wsl', '--cd', linux_path(cwd), '--exec', *arguments],
                             capture_output=True, encoding='utf-8', errors='replace')
    # The third-party builder prints its generated content key. Never retain
    # key values (including malformed key-parser diagnostics) in build logs.
    output = re.sub(r'(?i)(?<![0-9a-f])[0-9a-f]{32,}(?![0-9a-f])',
                    '<redacted-hex>', process.stdout + process.stderr)
    log.write_text(output, encoding='utf-8')
    if process.returncode:
        raise RuntimeError(f'Tool failed ({process.returncode}); see {log}')
    return output


def extract_pfs0(archive, target):
    data = archive.read_bytes()
    if data[:4] != b'PFS0':
        raise ValueError('NSP has no PFS0 header')
    count, strings_size = struct.unpack_from('<II', data, 4)
    if not 1 <= count <= 16:
        raise ValueError('Unexpected NSP content count')
    string_offset = 16 + count * 24
    data_offset = string_offset + strings_size
    if data_offset > len(data):
        raise ValueError('Truncated NSP directory')
    target.mkdir(parents=True, exist_ok=True)
    entries, ranges = [], []
    for index in range(count):
        offset, size, name_offset = struct.unpack_from('<QQI', data, 16 + index * 24)
        name_end = data.find(b'\0', string_offset + name_offset, data_offset)
        if name_offset >= strings_size or name_end < 0:
            raise ValueError('Invalid NSP name')
        name = data[string_offset + name_offset:name_end].decode('ascii')
        if not re.fullmatch(r'[0-9a-f]{32}(?:\.cnmt)?\.nca', name):
            raise ValueError('Unexpected NSP entry: ' + name)
        start, end = data_offset + offset, data_offset + offset + size
        if end > len(data) or any(start < b and end > a for a, b in ranges):
            raise ValueError('Invalid or overlapping NSP contents')
        ranges.append((start, end))
        payload = data[start:end]
        digest = hashlib.sha256(payload).hexdigest()
        if digest[:32] != name[:32]:
            raise ValueError('NCA filename does not match content hash')
        path = target / name
        path.write_bytes(payload)
        entries.append({'name': name, 'bytes': size, 'sha256': digest})
    return entries


def icon(path):
    from PIL import Image, ImageDraw, ImageFont
    image = Image.new('RGB', (256, 256), '#102b40')
    draw = ImageDraw.Draw(image)
    for y in range(256):
        draw.line((0, y, 255, y), fill=(12, 30 + y // 7, 48 + y // 5))
    font = ImageFont.truetype('C:/Windows/Fonts/segoeuib.ttf', 68)
    draw.text((128, 95), 'PAL4', anchor='mm', font=font, fill='#e1f4f5')
    font = ImageFont.truetype('C:/Windows/Fonts/msyh.ttc', 24)
    draw.text((128, 158), '仙剑四', anchor='mm', font=font, fill='#b5e3df')
    font = ImageFont.truetype('C:/Windows/Fonts/segoeui.ttf', 14)
    draw.text((128, 209), 'PORT TEST', anchor='mm', font=font, fill='#b5c7d5')
    image.save(path, format='JPEG', quality=95, exif=b'')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build-dir', type=Path, required=True)
    parser.add_argument('--output-dir', type=Path, required=True)
    parser.add_argument('--keys', type=Path, required=True)
    parser.add_argument('--hacbrewpack', type=Path, required=True)
    args = parser.parse_args()
    build, output = args.build_dir.resolve(), args.output_dir.resolve()
    profile = json.loads((build / 'optimization-verification.json').read_text(encoding='utf-8'))
    if not profile['every_unit_O3_and_LTO']:
        raise ValueError('This release requires verified O3/LTO flags for all units')
    # Validate required key syntax without writing or printing any key material.
    required = {'header_key': 64, 'key_area_key_application_00': 32}
    found = set()
    for line in args.keys.read_text(encoding='utf-8-sig').splitlines():
        if '=' not in line:
            continue
        name, value = (part.strip() for part in line.split('=', 1))
        if name in required and re.fullmatch('[0-9a-fA-F]{' + str(required[name]) + '}', value):
            found.add(name)
    if found != set(required):
        raise ValueError('Required local packaging key names missing: ' + ', '.join(set(required) - found))
    nacp = (build / 'pal4_test.nacp').read_bytes()
    version = nacp[0x3060:0x3070].split(b'\0')[0].decode('ascii')
    stage = output / ('stage-' + version)
    stage.mkdir(parents=True, exist_ok=True)
    exefs, control = stage / 'exefs', stage / 'control'
    exefs.mkdir(exist_ok=True)
    control.mkdir(exist_ok=True)
    for name in ('main', 'main.npdm'):
        shutil.copy2(build / 'exefs' / name, exefs / name)
    shutil.copy2(build / 'pal4_test.nacp', control / 'control.nacp')
    enable_capture(control / 'control.nacp')
    icon(control / 'icon_AmericanEnglish.dat')
    title_id = '01004f50414c4000'
    run_wsl([linux_path(args.hacbrewpack), '-k', linux_path(args.keys),
             '--exefsdir', linux_path(exefs), '--controldir', linux_path(control),
             '--nspdir', linux_path(stage / 'nsp'), '--ncadir', linux_path(stage / 'nca'),
             '--tempdir', linux_path(stage / 'temp'), '--backupdir', linux_path(stage / 'backup'),
             '--titleid', title_id, '--titlename', '仙剑奇侠传四（移植试玩）',
             '--titlepublisher', 'PAL4 rewrite', '--keygeneration', '1',
             '--noromfs', '--nologo', '--keepncadir'], stage, output / 'packaging.log')
    packages = list((stage / 'nsp').glob('*.nsp'))
    if len(packages) != 1:
        raise ValueError('Expected exactly one NSP')
    final = output / f'PAL4_Switch_{version}_Release_O3_LTO.nsp'
    shutil.copy2(packages[0], final)
    extracted = stage / 'verified-nca'
    entries = extract_pfs0(final, extracted)
    sdk = '/opt/devkitpro/tools/bin/hactool'
    content = stage / 'verified-content'
    content.mkdir(exist_ok=True)
    types = {}
    for entry in entries:
        name = entry['name']
        info = run_wsl([sdk, '-i', '-y', '-k', linux_path(args.keys), '--disablekeywarns',
                        '--suppresskeys', '-t', 'nca', linux_path(extracted / name)],
                       stage, output / (name + '.verification.log'))
        match = re.search(r'Content Type:\s*(\w+)', info)
        if not match:
            raise ValueError('Cannot verify NCA content type')
        kind = match[1].lower()
        if kind in types:
            raise ValueError('Duplicate NCA type')
        types[kind] = name
        if re.search(r'(?:hash|superblock).*\(FAIL\)', info, re.I):
            raise ValueError('NCA content hash verification failed')
        if not re.search(r'Title ID:\s*' + title_id, info, re.I):
            raise ValueError('NCA Title ID mismatch')
        if kind in ('program', 'control'):
            destination = content / kind
            destination.mkdir(exist_ok=True)
            flag = '--exefsdir' if kind == 'program' else '--romfsdir'
            run_wsl([sdk, '-x', '-k', linux_path(args.keys), '--disablekeywarns', '--suppresskeys',
                     '-t', 'nca', flag + '=' + linux_path(destination), linux_path(extracted / name)],
                    stage, output / (kind + '-extract.log'))
    if set(types) != {'program', 'control', 'meta'}:
        raise ValueError('NSP must contain exactly Program, Control and Meta NCAs')
    if sha(content / 'program' / 'main') != sha(build / 'exefs' / 'main'):
        raise ValueError('NSP program differs from compiled NSO')
    if sha(content / 'program' / 'main.npdm') != sha(exefs / 'main.npdm'):
        raise ValueError('NSP metadata differs from staged NPDM')
    installed_nacp = (content / 'control' / 'control.nacp').read_bytes()
    capture = require_capture(installed_nacp)
    if installed_nacp[0x3060:0x3070].split(b'\0')[0].decode() != version:
        raise ValueError('NSP display version mismatch')
    run_wsl([sdk, '-i', '-y', '-t', 'nso0', linux_path(content / 'program' / 'main')],
            stage, output / 'nso-verification.log')
    run_wsl([sdk, '-i', '-t', 'npdm', '--json=' + linux_path(output / 'npdm-verification.json'),
             linux_path(content / 'program' / 'main.npdm')], stage, output / 'npdm-verification.log')
    report = {'version': version, 'title_id': title_id, 'package': str(final),
              'bytes': final.stat().st_size, 'sha256': sha(final), 'nca_entries': entries,
              'optimization': profile, 'direct_application': True, 'program_romfs': False,
              'program_roundtrip_matches': True, 'local_keys_not_copied': True,
              'switch_hardware_tested': False, 'capture': capture}
    (output / 'nsp-verification.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
    final.with_suffix('.sha256').write_text(sha(final) + '  ' + final.name + '\n', encoding='ascii')
    print(json.dumps({'package': str(final), 'bytes': report['bytes'], 'sha256': report['sha256']}, indent=2))


if __name__ == '__main__':
    main()
