"""Audit PE32 imports and optionally package the native Windows 7 player."""

import argparse
import hashlib
import json
from pathlib import Path
import tempfile
import zipfile

import pefile


APP = 'OpenPAL4-RmlUi.exe'
LAUNCHER = 'OP4Launcher.exe'
SHIM = 'pal4_d3dx9_native.dll'
SDL = 'SDL2.dll'
ORIGINAL_DLLS = ('binkw32.dll', 'Mss32.dll')
WIN7 = (6, 1)
DYNAMIC_CRT = ('api-ms-win-crt-', 'ucrtbase.', 'vcruntime', 'msvcp14', 'concrt14')
POST_WIN7_IMPORTS = {
    'AdjustWindowRectExForDpi', 'CreateFile2', 'DiscardVirtualMemory',
    'GetCurrentThreadStackLimits', 'GetDpiForMonitor', 'GetDpiForWindow',
    'GetPackageFamilyName', 'GetPackageFullName', 'GetPointerInfo',
    'GetSystemTimePreciseAsFileTime', 'GetTempPath2W', 'GetThreadDescription',
    'IsWow64Process2', 'SetProcessDpiAwarenessContext', 'SetThreadDescription',
    'WaitOnAddress', 'WakeByAddressAll', 'WakeByAddressSingle',
}


def image(path):
    data = path.read_bytes()
    pe = pefile.PE(data=data, fast_load=True)
    if pe.FILE_HEADER.Machine != 0x14C or pe.OPTIONAL_HEADER.Magic != 0x10B:
        raise ValueError(f'{path}: expected an x86 PE32 image')
    return pe, data


def import_rows(pe):
    directories = ('IMAGE_DIRECTORY_ENTRY_IMPORT', 'IMAGE_DIRECTORY_ENTRY_DELAY_IMPORT')
    pe.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY[k] for k in directories])
    for field, delay in (('DIRECTORY_ENTRY_IMPORT', False), ('DIRECTORY_ENTRY_DELAY_IMPORT', True)):
        for entry in getattr(pe, field, ()):
            symbols = [item.name.decode('ascii') if item.name else item.ordinal
                       for item in entry.imports]
            yield dict(dll=entry.dll.decode('ascii').lower(), delay=delay, symbols=symbols)


def export_symbols(pe):
    pe.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY['IMAGE_DIRECTORY_ENTRY_EXPORT']])
    exports = set()
    for entry in pe.DIRECTORY_ENTRY_EXPORT.symbols:
        if entry.name:
            exports.add(entry.name.decode('ascii'))
        exports.add(entry.ordinal)
    return exports


def verify_symbols(module, needed, available, source):
    missing = set(needed) - available
    if missing:
        raise ValueError(f'{source}: {module} missing exports {sorted(missing, key=str)}')


class WindowsExports:
    def __init__(self, system32):
        self.files = {path.name.lower(): path for path in system32.iterdir() if path.is_file()}
        self.exports = {}
        if 'kernel32.dll' not in self.files:
            raise ValueError(f'{system32}: Windows baseline is missing kernel32.dll')
        pe, _ = image(self.files['kernel32.dll'])
        pe.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY['IMAGE_DIRECTORY_ENTRY_RESOURCE']])
        version = pe.VS_FIXEDFILEINFO[0]
        if (version.FileVersionMS, version.FileVersionLS >> 16) != (0x00060001, 7601):
            raise ValueError('baseline kernel32.dll is not Windows 7 SP1 x86 (6.1.7601)')

    def verify(self, module, symbols, source):
        if module not in self.exports:
            if module not in self.files:
                raise ValueError(f'{source}: {module} missing from the Windows 7 baseline')
            pe, _ = image(self.files[module])
            self.exports[module] = export_symbols(pe)
        verify_symbols(module, symbols, self.exports[module], source)


def audit(files, win7_system32=None):
    baseline = WindowsExports(win7_system32) if win7_system32 else None
    report = dict(windows_7_exports_verified=baseline is not None, images={})
    images = {name: image(path) for name, path in files.items()}
    libraries = {name.lower(): pe for name, (pe, _) in images.items() if name.lower().endswith('.dll')}
    exports = {}
    for name, (pe, data) in images.items():
        header = pe.OPTIONAL_HEADER
        os_version = (header.MajorOperatingSystemVersion, header.MinorOperatingSystemVersion)
        subsystem_version = (header.MajorSubsystemVersion, header.MinorSubsystemVersion)
        if os_version > WIN7 or subsystem_version > WIN7:
            raise ValueError(f'{name}: OS/subsystem {os_version}/{subsystem_version} exceeds Windows 7')
        if name in (APP, SHIM, LAUNCHER) and subsystem_version != WIN7:
            raise ValueError(f'{name}: expected Win7 profile subsystem 6.1, got {subsystem_version}')
        imports = list(import_rows(pe))
        for row in imports:
            module = row['dll']
            if module.startswith(DYNAMIC_CRT):
                raise ValueError(f'{name}: dynamically imports {module}, expected static CRT')
            newer = set(row['symbols']) & POST_WIN7_IMPORTS
            if newer:
                raise ValueError(f'{name}: post-Windows 7 imports in {module}: {sorted(newer)}')
            if module in libraries:
                if module not in exports:
                    exports[module] = export_symbols(libraries[module])
                verify_symbols(module, row['symbols'], exports[module], name)
            elif baseline:
                baseline.verify(module, row['symbols'], name)
        report['images'][name] = dict(sha256=hashlib.sha256(data).hexdigest(),
                                      os_version=os_version, subsystem_version=subsystem_version,
                                      imports=imports)
    return report


def package(args, files, report):
    assets = args.assets
    if not (assets / 'manifest.json').is_file():
        raise ValueError('expected the deployed ui/rmlui tree containing manifest.json')
    if args.output.exists():
        raise FileExistsError(args.output)
    asset_files = sorted(path for path in assets.rglob('*') if path.is_file())
    readme = (
        'OpenPAL4 RmlUi for Windows 7 SP1 (32-bit game)\r\n\r\n'
        'Extract into the original game directory. This package adds OP4Launcher.exe and mods/openpal4.\r\n'
        'Keep the original gamedata, mss, binkw32.dll and Mss32.dll.\r\n'
        'Run OP4Launcher.exe.\r\n'
        'On first start the launcher copies the original config, or uses the included defaults.\r\n'
        'No Visual C++ Redistributable or PowerShell startup step is required.\r\n'
        'win7-imports.json records the static checks, which do not launch the game.\r\n'
    )
    with tempfile.TemporaryDirectory(dir=args.output.parent, prefix='.openpal4-win7-') as directory:
        staged = Path(directory) / args.output.name
        mod = 'mods/openpal4'
        with zipfile.ZipFile(staged, 'w', compression=zipfile.ZIP_DEFLATED) as output:
            output.write(files[LAUNCHER], LAUNCHER)
            for name in (APP, SHIM, SDL):
                output.write(files[name], f'{mod}/{name}')
            output.write(args.default_config, f'{mod}/defaults/config.cfg')
            output.write(args.sdl2_license, f'{mod}/licenses/SDL2-LICENSE.txt')
            for name in ('CHANGELOG.txt', 'CREDITS.txt'):
                document = Path(__file__).with_name('launcher') / name
                content = document.read_text(encoding='utf-8').replace('\n', '\r\n')
                output.writestr(f'{mod}/{name}', content.encode('utf-8-sig'))
            for path in asset_files:
                output.write(path, f'{mod}/gamedatas/ui/{path.relative_to(assets).as_posix()}')
            output.writestr(f'{mod}/README.txt', readme)
            output.writestr(f'{mod}/win7-imports.json', json.dumps(report, indent=2) + '\n')
        staged.rename(args.output)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'd3dx9', 'sdl2', 'game-root'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--win7-system32', type=Path,
                        help='Windows 7 SP1 x86 System32 or Windows 7 SP1 x64 SysWOW64 DLL exports')
    for name in ('launcher', 'assets', 'default-config', 'sdl2-license', 'output'):
        parser.add_argument('--' + name, type=Path)
    args = parser.parse_args()
    if args.output and not all((args.launcher, args.assets, args.default_config, args.sdl2_license)):
        parser.error('--output requires --launcher, --assets, --default-config and --sdl2-license')
    files = {APP: args.exe, SHIM: args.d3dx9, SDL: args.sdl2}
    if args.launcher:
        files[LAUNCHER] = args.launcher
    files.update((name, args.game_root / name) for name in ORIGINAL_DLLS)
    try:
        report = audit(files, args.win7_system32)
        if args.output:
            package(args, files, report)
    except (OSError, ValueError, KeyError, AttributeError, pefile.PEFormatError) as error:
        parser.exit(1, f'{error}\n')
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()
