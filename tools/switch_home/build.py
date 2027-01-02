"""Build and round-trip check an offline, self-seeding OpenPAL4 HOME package."""
import argparse
import hashlib
import importlib.util
import json
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
PORT = ROOT / 'game/ports/switch'
LOCAL = Path('H:/PAL4/Tools/switch')
SDK = '/opt/devkitpro/tools/bin/'
TITLE_ID = '01004f50414c6000'
REVISION = '82b95122c5ae8dc059bf23893ba7623c72c86773'
sys.path.insert(0, str(PORT))
import package_launcher as release

spec = importlib.util.spec_from_file_location('nsp_tools', PORT / 'build-nsp.py')
tools = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tools)
from switch_capture_metadata import enable_capture, nro_metadata, require_capture

linux = tools.linux_path


def validate_player(data, expected):
    end, nacp = nro_metadata(data)
    for pos in range(32, 56, 8):
        start, size = struct.unpack_from('<II', data, pos)
        if start >= end or start + size > end or (pos == 32 and (start != 0 or size < 128)):
            raise ValueError('Invalid NRO segment')
    if data[nacp+512:nacp+521] != b'OpenPAL4\0':
        raise ValueError('Expected an OpenPAL4 player')
    if release.version_from_nro(data) != expected:
        raise ValueError('NRO version differs from launcher/versions/switch.txt')
    require_capture(data[nacp:nacp+0x4000])


def patch_loader(text):
    replacements = [
        ('static char g_innerheap[0x4000];', 'static char g_innerheap[0x20000];'),
        ('#define DEFAULT_NRO "sdmc:/hbmenu.nro"', '#define DEFAULT_NRO PAL4_PLAYER'),
        ('void loadNro(void)\n{', '#include "bootstrap.h"\n\nvoid loadNro(void)\n{'),
        ('        memcpy(g_nextNroPath, DEFAULT_NRO, sizeof(DEFAULT_NRO));',
         '        if (player_started) exit_to_home();\n'
         '        memcpy(g_nextNroPath, DEFAULT_NRO, sizeof(DEFAULT_NRO));'),
        ('    int fd = open(g_nextNroPath, O_RDONLY);',
         '    if (!bootstrap_player())\n'
         '        diagAbortWithResult(MAKERESULT(Module_HomebrewLoader, install_step));\n\n'
         '    int fd = open(g_nextNroPath, O_RDONLY);'),
    ]
    for before, after in replacements:
        if text.count(before) != 1:
            raise ValueError('Unexpected upstream loader layout')
        text = text.replace(before, after)
    return text


def prepare(source, build, romfs, player, version):
    validate_player(player, version)
    revision = subprocess.check_output(['git', '-C', source, 'rev-parse', 'HEAD'], text=True).strip()
    if revision != REVISION or subprocess.check_output(['git', '-C', source, 'status', '--porcelain']):
        raise ValueError('Expected a clean nx-hbloader checkout at ' + REVISION)
    build.mkdir()
    src = build / 'source'
    src.mkdir()
    romfs.mkdir()
    (romfs / 'player.nro').write_bytes(player)
    shutil.copyfile(source / 'LICENSE.md', romfs / 'nx-hbloader-LICENSE.md')
    shutil.copyfile(source / 'Makefile', build / 'Makefile')
    shutil.copyfile(source / 'source/trampoline.s', src / 'trampoline.s')
    code = patch_loader((source / 'source/main.c').read_text(encoding='utf8'))
    (src / 'main.c').write_text(code, encoding='utf8', newline='\n')
    for name in ('install.h', 'bootstrap.h'):
        shutil.copyfile(HERE / name, src / name)
    shutil.copyfile(ROOT / 'launcher/ports/switch/player_identity.h', src / 'player_identity.h')
    target = 'sdmc:/' + release.INSTALL
    policy = (ROOT / 'launcher/ports/switch/launch_policy.h').read_text(encoding='utf8')
    if f'playerPath[] = "{target}"' not in policy:
        raise ValueError('Launcher SD path changed')
    major, minor, patch = release.version(version)
    packed = (major * 1000000 + minor) * 1000000 + patch
    digest = ','.join(str(n) for n in hashlib.sha256(player).digest())
    (src / 'payload.h').write_text(
        f'static const uint64_t payload_version = {packed}ULL;\n'
        f'static const size_t payload_size = {len(player)};\n'
        f'static const unsigned char payload_hash[32] = {{{digest}}};\n',
        encoding='ascii', newline='\n')
    # Match the existing HOME application's NPDM and stack settings.
    config = json.loads((source / 'hbl.json').read_text(encoding='utf8'))
    config.update(name='OpenPAL4', main_thread_stack_size='0x400000')
    for key in ('title_id', 'title_id_range_min', 'title_id_range_max'):
        config[key] = '0x' + TITLE_ID
    config['filesystem_access']['content_owner_ids'] = ['0x' + TITLE_ID]
    for entry in config['kernel_capabilities']:
        if entry['type'] == 'application_type':
            entry['value'] = 1
    (build / 'hbl.json').write_text(json.dumps(config, indent=2), encoding='utf8')


def private_tool(directory, arguments):
    # Third-party tool output can contain sensitive diagnostics. Do not
    # persist it, include command lines in exceptions or echo it to stdout.
    result = subprocess.run(['wsl', '--cd', linux(directory), '--exec', *arguments],
                            capture_output=True)
    if result.returncode:
        raise RuntimeError(f'{Path(arguments[0]).name} failed ({result.returncode})')
    return result.stdout.decode('utf8', errors='replace')


def verify(package, out, keys):
    extracted = out / 'verified-nca'
    entries = tools.extract_pfs0(package, extracted)
    kinds = set()
    check = out / 'verified'
    check.mkdir()
    for entry in entries:
        path = linux(extracted / entry['name'])
        common = ['-k', linux(keys), '--disablekeywarns', '--suppresskeys', '-t', 'nca']
        info = private_tool(out, [SDK+'hactool', '-i', '-y', *common, path])
        match = re.search(r'Content Type:\s*(\w+)', info)
        if (not match or not re.search(r'Title ID:\s*'+TITLE_ID+r'\b', info, re.I)
                or re.search(r'(?:hash|superblock).*\(FAIL\)', info, re.I)):
            raise ValueError('NCA identity/hash verification failed')
        kind = match[1].lower()
        if kind in kinds:
            raise ValueError('Duplicate NCA kind')
        kinds.add(kind)
        if kind == 'program':
            destinations = {'exefs': 'exefs', 'romfs': 'romfs'}
        elif kind == 'control':
            destinations = {'romfs': 'control'}
        else:
            continue
        flags = []
        for section, name in destinations.items():
            (check / name).mkdir()
            flags.append('--'+section+'dir='+linux(check / name))
        private_tool(out, [SDK+'hactool', '-x', *common, *flags, path])
    if kinds != {'program', 'control', 'meta'}:
        raise ValueError('Unexpected NCA kinds')
    for name in ('exefs/main', 'exefs/main.npdm', 'control/control.nacp',
                 'control/icon_AmericanEnglish.dat', 'romfs/player.nro', 'romfs/nx-hbloader-LICENSE.md'):
        if tools.sha(check / name) != tools.sha(out / name):
            raise ValueError('Roundtrip mismatch: ' + name)
    require_capture((check / 'control/control.nacp').read_bytes())
    return entries


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--loader-source', type=Path, default=LOCAL/'nx-hbloader')
    parser.add_argument('--hacbrewpack', type=Path, default=LOCAL/'hacBrewPack/hacbrewpack')
    for name in ('keys', 'nro', 'output-dir'):
        parser.add_argument('--'+name, type=Path, required=True)
    args = parser.parse_args()
    if not args.keys.is_file() or not args.hacbrewpack.is_file():
        raise ValueError('Missing local packaging dependencies')
    _, version = release.source_versions()
    out = args.output_dir.resolve()
    out.mkdir(parents=True, exist_ok=True)
    if any(out.iterdir()):
        raise ValueError('Use a new empty output directory')
    build = out / 'loader'
    prepare(args.loader_source.resolve(), build, out/'romfs', args.nro.read_bytes(), version)
    tools.run_wsl(['env', 'DEVKITPRO=/opt/devkitpro',
                   'PATH='+SDK+':/opt/devkitpro/devkitA64/bin:/usr/bin:/bin',
                   'make', '-j4', 'RELEASE=1'], build, out/'build.log')
    exefs, control = out/'exefs', out/'control'
    exefs.mkdir()
    control.mkdir()
    shutil.copyfile(build/'hbl.nso', exefs/'main')
    shutil.copyfile(build/'hbl.npdm', exefs/'main.npdm')
    nacp = control/'control.nacp'
    tools.run_wsl([SDK+'nacptool', '--create', 'OpenPAL4', 'OpenPAL4', version, linux(nacp)],
                  build, out/'nacp.log')
    enable_capture(nacp)
    tools.icon(control/'icon_AmericanEnglish.dat')
    options = []
    for name in ('exefs', 'control', 'romfs', 'nsp', 'nca', 'temp', 'backup'):
        options.extend(['--'+name+'dir', linux(out/name)])
    private_tool(build, [linux(args.hacbrewpack), '-k', linux(args.keys), *options,
                         '--titleid', TITLE_ID, '--titlename', 'OpenPAL4', '--titlepublisher', 'OpenPAL4',
                         '--keygeneration', '1', '--nologo', '--keepncadir'])
    package, = (out/'nsp').glob('*.nsp')
    entries = verify(package, out, args.keys)
    final = out / f'OpenPAL4-HOME-{version}.nsp'
    package.rename(final)
    digest = tools.sha(final)
    final.with_suffix('.sha256').write_text(digest+'  '+final.name+'\n', encoding='ascii')
    report = dict(package=final.name, title_id=TITLE_ID, sha256=digest, version=version,
                  target='sdmc:/'+release.INSTALL, player_sha256=tools.sha(out/'verified/romfs/player.nro'),
                  loader_revision=REVISION, nca_entries=entries, roundtrip=True, hardware_tested=False)
    (out/'verification.json').write_text(json.dumps(report, indent=2), encoding='utf8')
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()
