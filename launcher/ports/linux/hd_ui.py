"""Verified standalone HD UI release installation, independent of game data."""
import hashlib
import json
import re
from pathlib import Path, PurePosixPath
import shutil
import stat
import tempfile
import zipfile
import linux_update

PIN_FILE = Path(__file__).with_name('hd-ui.json')
if not PIN_FILE.is_file():
    PIN_FILE = Path(__file__).resolve().parent.parent.parent / 'versions/hd-ui.json'
MAX_UNPACKED = 512 * 1024 * 1024


def pin():
    value = json.loads(PIN_FILE.read_text(encoding='utf-8'))
    version = value['version']
    if (not re.fullmatch(r'[0-9]+\.[0-9]+\.[0-9]+', version) or
            type(value['size']) is not int or not 0 < value['size'] <= MAX_UNPACKED or
            not re.fullmatch(r'[0-9a-f]{64}', value['sha256'])):
        raise ValueError('高清界面版本或校验信息无效')
    return value


def install(source, destination_root, expected=None):
    expected = expected or pin()
    source, destination_root = Path(source), Path(destination_root)
    digest = hashlib.sha256()
    size = 0
    with tempfile.TemporaryFile() as verified, source.open('rb') as stream:
        while True:
            chunk = stream.read(1024 * 1024)
            if not chunk:
                break
            size += len(chunk)
            if size > expected['size']:
                raise ValueError('高清界面 ZIP 大小不匹配')
            digest.update(chunk)
            verified.write(chunk)
        if size != expected['size'] or digest.hexdigest() != expected['sha256']:
            raise ValueError('高清界面 ZIP 校验失败，请使用官方对应版本')
        verified.seek(0)
        return _install_verified(verified, destination_root, expected)


def _install_verified(source, destination_root, expected):
    destination_root.mkdir(parents=True, exist_ok=True)
    target = destination_root / ('hd-ui-' + expected['version'])
    if target.exists() or target.is_symlink():
        raise FileExistsError('高清界面目录已存在，未覆盖：' + str(target))
    with tempfile.TemporaryDirectory(prefix='.hd-ui-', dir=destination_root) as tmp:
        stage = Path(tmp) / 'content'
        stage.mkdir()
        with zipfile.ZipFile(source) as archive:
            entries = archive.infolist()
            names = set()
            total = 0
            for entry in entries:
                name = entry.filename
                parts = PurePosixPath(name).parts
                mode = entry.external_attr >> 16
                if (not parts or name.startswith('/') or '\\' in name or
                        any(p in ('.', '..') for p in name.split('/')) or
                        ':' in name or name in names or stat.S_ISLNK(mode)):
                    raise ValueError('高清界面 ZIP 包含不安全路径')
                names.add(name)
                total += entry.file_size
                if total > MAX_UNPACKED:
                    raise ValueError('高清界面 ZIP 解压大小超限')
            for entry in entries:
                target_file = stage.joinpath(*PurePosixPath(entry.filename).parts)
                if entry.is_dir():
                    target_file.mkdir(parents=True, exist_ok=True)
                else:
                    target_file.parent.mkdir(parents=True, exist_ok=True)
                    with archive.open(entry) as src, target_file.open('xb') as dst:
                        shutil.copyfileobj(src, dst)
        from pal4_data_package import UI_REQUIRED
        if not all((stage / name).is_file() for name in UI_REQUIRED):
            raise ValueError('高清界面 ZIP 内容不完整')
        # rename does not replace a nonempty existing directory; reserve the name
        # before moving contents to avoid replacing a concurrently created path.
        target.mkdir()
        try:
            for item in stage.iterdir():
                item.rename(target / item.name)
        except BaseException:
            shutil.rmtree(target)
            raise
    return target


def download_and_install(destination_root, cancelled=None):
    expected = pin()
    version = expected['version']
    with tempfile.TemporaryFile() as verified:
        # The installed updater embeds the same policy as the source module.
        # Pass the verified handle directly; never reopen a replaceable path.
        linux_update.download_asset(f'hd-ui-v{version}', f'OpenPAL4-HD-UI-{version}.zip',
                                    expected['size'], expected['sha256'], verified, cancelled)
        linux_update.check_active(cancelled)
        return _install_verified(verified, Path(destination_root), expected)
