"""Build a HOME forwarder to the SD development launcher using nx-hbloader.

Local packaging keys are read in place, never copied into output or logs.
This is separate from a direct launcher NSO: nx-hbloader provides the
NextLoadPath ABI required for launcher -> game -> launcher handoffs.
"""
import argparse
import importlib.util
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / 'portable'))
from switch_capture_metadata import enable_capture, require_capture

TITLE_ID = '01004f50414c5000'
TARGET = 'sdmc:/switch/pal4-dev/pal4_dev_launcher.nro'
UPSTREAM = '82b95122c5ae8dc059bf23893ba7623c72c86773'
VERSION = '1.4'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('loader-source', 'build-dir', 'output-dir', 'keys', 'hacbrewpack'):
        parser.add_argument('--' + name, type=Path, required=True)
    args = parser.parse_args()
    source, build, output = (p.resolve() for p in (args.loader_source, args.build_dir, args.output_dir))
    if build.exists():
        raise ValueError('Use a new dedicated build directory')
    revision = subprocess.check_output(['git', '-C', str(source), 'rev-parse', 'HEAD'], text=True).strip()
    if revision != UPSTREAM or subprocess.check_output(['git', '-C', str(source), 'status', '--porcelain'], text=True).strip():
        raise ValueError('Expected the clean, pinned nx-hbloader source revision')
    helper_path = Path(__file__).resolve().parents[2] / 'src' / 'ports' / 'switch' / 'build-nsp.py'
    spec = importlib.util.spec_from_file_location('nsp_tools', helper_path)
    tools = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(tools)
    build.mkdir(parents=True)
    output.mkdir(parents=True, exist_ok=True)
    shutil.copytree(source / 'source', build / 'source')
    for name in ('Makefile', 'LICENSE.md'):
        shutil.copy2(source / name, build / name)
    code = build / 'source' / 'main.c'
    text = code.read_text(encoding='utf-8')
    original = '#define DEFAULT_NRO "sdmc:/hbmenu.nro"'
    if text.count(original) != 1:
        raise ValueError('Unexpected upstream default NRO definition')
    code.write_text(text.replace(original, '#define DEFAULT_NRO "' + TARGET + '"'), encoding='utf-8')
    config = json.loads((source / 'hbl.json').read_text(encoding='utf-8'))
    config['name'] = 'PAL4Dev'
    config['main_thread_stack_size'] = '0x400000'
    for key in ('title_id', 'title_id_range_min', 'title_id_range_max'):
        config[key] = '0x' + TITLE_ID
    config['filesystem_access']['content_owner_ids'] = ['0x' + TITLE_ID]
    for entry in config['kernel_capabilities']:
        if entry['type'] == 'application_type':
            entry['value'] = 1
    (build / 'hbl.json').write_text(json.dumps(config, indent=2), encoding='utf-8')
    tools.run_wsl(['env', 'DEVKITPRO=/opt/devkitpro',
                   'PATH=/opt/devkitpro/tools/bin:/opt/devkitpro/devkitA64/bin:/usr/bin:/bin',
                   'make', '-j', '4', 'RELEASE=1'], build, output / 'loader-build.log')
    exefs, control = output / 'exefs', output / 'control'
    exefs.mkdir(exist_ok=True)
    control.mkdir(exist_ok=True)
    shutil.copy2(build / 'hbl.nso', exefs / 'main')
    shutil.copy2(build / 'hbl.npdm', exefs / 'main.npdm')
    tools.run_wsl(['/opt/devkitpro/tools/bin/nacptool', '--create', 'P4Dev',
                   'OpenPAL4', VERSION, tools.linux_path(control / 'control.nacp')], build, output / 'nacp.log')
    enable_capture(control / 'control.nacp')
    from PIL import Image, ImageDraw, ImageFont
    image = Image.new('RGB', (256, 256), '#152736')
    draw = ImageDraw.Draw(image)
    for y, label, size, color in ((68, 'PAL4', 61, '#d6eeee'),
                                   (140, 'DEV', 55, '#59d8af'), (211, 'LAUNCHER', 23, '#d6eeee')):
        font = ImageFont.truetype('C:/Windows/Fonts/segoeuib.ttf', size)
        draw.text((128, y), label, font=font, fill=color, anchor='mm')
    image.save(control / 'icon_AmericanEnglish.dat', format='JPEG', quality=95)
    tools.run_wsl([tools.linux_path(args.hacbrewpack), '-k', tools.linux_path(args.keys),
                   '--exefsdir', tools.linux_path(exefs), '--controldir', tools.linux_path(control),
                   '--nspdir', tools.linux_path(output / 'nsp'), '--ncadir', tools.linux_path(output / 'nca'),
                   '--tempdir', tools.linux_path(output / 'temp'), '--backupdir', tools.linux_path(output / 'backup'),
                   '--titleid', TITLE_ID, '--titlename', 'P4Dev', '--titlepublisher', 'OpenPAL4',
                   '--keygeneration', '1', '--noromfs', '--nologo', '--keepncadir'], build, output / 'packaging.log')
    packages = list((output / 'nsp').glob('*.nsp'))
    if len(packages) != 1:
        raise ValueError('Expected one installable NSP')
    final = output / ('PAL4_Dev_Launcher_' + VERSION + '.nsp')
    shutil.copy2(packages[0], final)
    extracted = output / 'verified-nca'
    entries = tools.extract_pfs0(final, extracted)
    kinds = set()
    for entry in entries:
        nca = extracted / entry['name']
        info = tools.run_wsl(['/opt/devkitpro/tools/bin/hactool', '-i', '-y', '-k', tools.linux_path(args.keys),
                              '--disablekeywarns', '--suppresskeys', '-t', 'nca', tools.linux_path(nca)],
                             build, output / (nca.name + '.verification.log'))
        kind = re.search(r'Content Type:\s*(\w+)', info)[1].lower()
        if kind in kinds or not re.search(r'Title ID:\s*' + TITLE_ID, info, re.I) or re.search(r'(?:hash|superblock).*\(FAIL\)', info, re.I):
            raise ValueError('NCA identity/hash verification failed')
        kinds.add(kind)
        if kind in ('program', 'control'):
            dest = output / ('verified-' + kind)
            dest.mkdir(exist_ok=True)
            flag = '--exefsdir' if kind == 'program' else '--romfsdir'
            tools.run_wsl(['/opt/devkitpro/tools/bin/hactool', '-x', '-k', tools.linux_path(args.keys),
                           '--disablekeywarns', '--suppresskeys', '-t', 'nca', flag + '=' + tools.linux_path(dest),
                           tools.linux_path(nca)], build, output / (kind + '-extract.log'))
    if kinds != {'program', 'control', 'meta'}:
        raise ValueError('Unexpected NCA kinds')
    for name in ('main', 'main.npdm'):
        if tools.sha(output / 'verified-program' / name) != tools.sha(exefs / name):
            raise ValueError('Program roundtrip mismatch')
    if tools.sha(output / 'verified-control' / 'control.nacp') != tools.sha(control / 'control.nacp'):
        raise ValueError('NACP roundtrip mismatch')
    capture = require_capture((output / 'verified-control' / 'control.nacp').read_bytes())
    report = dict(package=str(final), title_id=TITLE_ID, target=TARGET, sha256=tools.sha(final),
                  upstream='https://github.com/switchbrew/nx-hbloader', revision=revision,
                  loader_source_sha256=tools.sha(source / 'source/main.c'),
                  patched_source_sha256=tools.sha(code), bytes=final.stat().st_size,
                  program_roundtrip_matches=True, nacp_roundtrip_matches=True,
                  local_keys_not_copied=True, hardware_tested=False, capture=capture)
    (output / 'verification.json').write_text(json.dumps(report, indent=2), encoding='utf-8')
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()
