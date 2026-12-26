"""Official Linux desktop releases only. No game data, settings or save paths."""
import hashlib
from http.client import HTTPException
import json
import os
from pathlib import Path
import re
import select
import shutil
import stat
import subprocess
import tarfile
import tempfile
import threading
from urllib.parse import urlsplit
from urllib.request import HTTPRedirectHandler, build_opener

REPO = "betesla/OpenPAL4"
PACKAGE = "OpenPAL4-Linux-x86_64.tar.gz"
INDEXES = (f"https://gitee.com/{REPO}/raw/updates/linux.json",
           f"https://raw.githubusercontent.com/{REPO}/updates/linux.json")
LIMIT = 512 * 1024 * 1024
PROGRAMS = {"OpenPAL4", "pal4-linux-vulkan"}
OPTIONAL_FILES = {"openpal4.png"}
FILES = PROGRAMS | {
    "desktop.py", "home_ui.py", "linux_update.py", "hd_ui.py", "hd-ui.json", "port_version.py",
    "pal4_data_package.py", "pal4_original_cpks.py", "README.md", "LICENSE", "THIRD_PARTY_NOTICES.md",
    "atomic_basic.vert.spv", "atomic_basic.frag.spv", "combat_oldtv.frag.spv",
    "scene_invert.frag.spv", "scene_blur.frag.spv",
}


def version(value):
    part = r"(?:0|[1-9][0-9]{0,5})"
    if not isinstance(value, str) or not re.fullmatch(part + r"(?:\." + part + r"){2}", value):
        raise ValueError("Linux 版本号无效")
    return tuple(map(int, value.split(".")))


def unique(fields):
    result = dict(fields)
    if len(result) != len(fields):
        raise ValueError("更新清单包含重复字段")
    return result


def manifest(raw):
    if len(raw) > 4096:
        raise ValueError("更新清单过大")
    info = json.loads(raw.decode("utf-8"), object_pairs_hook=unique)
    if not isinstance(info, dict):
        raise ValueError("无效的更新清单")
    name = info.get("versionName")
    version(name)
    version(info.get("coreVersion"))
    if (info.get("platform") != "linux" or info.get("portVersion") != name or
            info.get("tag") != "linux-v" + name or info.get("file") != PACKAGE or
            type(info.get("size")) is not int or not 0 < info["size"] <= LIMIT or
            not isinstance(info.get("sha256"), str) or not re.fullmatch("[0-9a-f]{64}", info["sha256"]) or
            not isinstance(info.get("releaseNotes", ""), str)):
        raise ValueError("Linux 更新清单校验失败")
    return info


class ReleaseRedirect(HTTPRedirectHandler):
    def __init__(self, url):
        self.url = url

    def redirect_request(self, req, fp, code, msg, headers, newurl):
        u = urlsplit(newurl)
        if self.url in INDEXES:
            trusted = (self.url == INDEXES[0] and u.netloc == "raw.giteeusercontent.com" and
                       u.path == f"/{REPO}/raw/updates/linux.json")
        elif urlsplit(self.url).netloc == "github.com":
            trusted = u.netloc == "release-assets.githubusercontent.com"
        else:
            name = re.escape(PACKAGE)
            trusted = ((u.netloc == "gitee.com" and not u.query and
                        re.fullmatch(f"/{REPO}/attach_files/[0-9]+/download/{name}", u.path)) or
                       (u.netloc == "foruda.gitee.com" and
                        re.fullmatch(f"/attach_file/[0-9]+/{name}", u.path, re.I | re.ASCII)))
        if u.scheme != "https" or u.fragment or not trusted:
            raise ValueError("拒绝非官方更新地址")
        return super().redirect_request(req, fp, code, msg, headers, newurl)


def fetch(url):
    return build_opener(ReleaseRedirect(url)).open(url, timeout=15)


def check(current):
    installed = version(current)
    for url in INDEXES:
        try:
            with fetch(url) as response:
                info = manifest(response.read(4097))
            return info if version(info["versionName"]) > installed else None
        except (OSError, ValueError, HTTPException) as error:
            failure = error
    raise RuntimeError("检查更新失败：" + str(failure))


def download(info, stream):
    for host in ("gitee.com", "github.com"):
        stream.seek(0)
        stream.truncate()
        digest = hashlib.sha256()
        try:
            with fetch(f"https://{host}/{REPO}/releases/download/{info['tag']}/{PACKAGE}") as response:
                while chunk := response.read(1024 * 1024):
                    if stream.tell() + len(chunk) > info["size"]:
                        raise ValueError("更新包过大")
                    digest.update(chunk)
                    stream.write(chunk)
            if stream.tell() != info["size"] or digest.hexdigest() != info["sha256"]:
                raise ValueError("更新包大小或 SHA-256 校验失败")
            stream.seek(0)
            return
        except (OSError, ValueError, HTTPException) as error:
            failure = error
    raise RuntimeError("下载失败：" + str(failure))


def unpack(stream, stage, expected):
    seen = set()
    remaining = LIMIT
    with tarfile.open(fileobj=stream, mode="r|gz") as archive:
        for member in archive:
            if member.isdir() and member.name == "OpenPAL4":
                continue
            name = member.name.removeprefix("OpenPAL4/")
            if (name not in FILES | OPTIONAL_FILES or member.name != "OpenPAL4/" + name or name in seen or
                    not member.isfile() or member.issparse() or not 0 < member.size <= remaining):
                raise ValueError("Linux 更新包包含异常文件")
            seen.add(name)
            remaining -= member.size
            target = stage / name
            with archive.extractfile(member) as source, target.open("xb") as output:
                shutil.copyfileobj(source, output)
            target.chmod(0o755 if name in PROGRAMS else 0o644)
    if not FILES <= seen or f'VERSION = "{expected}"' not in (stage / "port_version.py").read_text("utf8").splitlines():
        raise ValueError("Linux 更新包文件不完整或版本不符")


READY_FD = "_OPENPAL4_LINUX_UPDATE_READY_FD"


def restart(root):
    # Don't discard the backup until the replacement has entered its Tk event loop.
    reader, writer = os.pipe()
    try:
        env = dict(os.environ, PYTHONDONTWRITEBYTECODE="1", PYTHONPYCACHEPREFIX=str(root / ".update-bytecode"))
        env[READY_FD] = str(writer)
        try:
            child = subprocess.Popen([str(root / "OpenPAL4")], cwd=root, env=env, pass_fds=(writer,))
        finally:
            os.close(writer)
        try:
            if not select.select([reader], [], [], 20)[0] or os.read(reader, 1) != b"1":
                raise RuntimeError("新版启动器未能正常打开")
            # Retain the process handle until the old event loop shuts down.
            threading.Thread(target=child.wait, daemon=True).start()
        except BaseException:
            child.kill()
            child.wait()
            raise
    finally:
        os.close(reader)


def install(root, current, info):
    import fcntl
    root = Path(root)
    if version(info["versionName"]) <= version(current):
        raise ValueError("不能重复安装或降级")
    with tempfile.TemporaryDirectory(prefix=".openpal4-new-", dir=root) as directory:
        stage = Path(directory)
        with (stage / PACKAGE).open("x+b") as stream:
            download(info, stream)
            unpack(stream, stage, info["versionName"])
        lock = os.open(root, os.O_DIRECTORY | os.O_RDONLY)
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
            metadata = root / "port_version.py"
            if not stat.S_ISREG(metadata.lstat().st_mode) or f'VERSION = "{current}"' not in metadata.read_text("utf8").splitlines():
                raise ValueError("安装目录版本已变化，请重新打开启动器")
            replace_files(root, stage)
        finally:
            os.close(lock)


def replace_files(root, stage):
    # Keep old inodes until the new launcher starts; unrelated files never move.
    backup = Path(tempfile.mkdtemp(prefix=".openpal4-backup-", dir=root))
    changed = []
    try:
        package = FILES | {name for name in OPTIONAL_FILES if (stage / name).is_file()}
        for name in sorted(package, key=lambda n: (n == "OpenPAL4", n)):
            target = root / name
            try:
                mode = target.lstat().st_mode
            except FileNotFoundError:
                mode = None
            if mode is not None:
                if not stat.S_ISREG(mode):
                    raise ValueError("拒绝替换链接或目录：" + name)
                os.link(target, backup / name)
            os.replace(stage / name, target)
            changed.append((name, mode is not None))
        restart(root)
    except BaseException as failure:
        incomplete = False
        for name, existed in reversed(changed):
            try:
                if existed:
                    os.replace(backup / name, root / name)
                else:
                    (root / name).unlink()
            except OSError:
                incomplete = True
        if incomplete:
            raise RuntimeError("未能完全回滚，备份保留在：" + str(backup)) from failure
        shutil.rmtree(backup, ignore_errors=True)
        raise
    shutil.rmtree(backup, ignore_errors=True)
