"""OpenPAL4 portable user data package v1. No network access."""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import stat
import subprocess
import sys
import tempfile
import unicodedata
import zipfile

from pal4_original_cpks import ORIGINAL_CPK_SHA256
from pal4_layer_archive import MAX_SAVE, validate_layer_archive
from package_sound import AUDIO_CPK_SHA256, build_archive

STOCK_NOTICE = "仅支持正版 Steam / WeGame / 方块游戏《仙剑奇侠传四》的原始资源。"
REPAIR_NOTICE = "请先在 Steam、WeGame 或方块游戏中修复游戏文件，再重试。"
HEADER = "OPENPAL4-DATA-1"
SAVE_HEADER = "OPENPAL4-SAVE-1"
MANIFEST = "manifest.tsv"
UI_PREFIX = "mods/openpal4/gamedatas/ui/"
UI_REQUIRED = frozenset(("manifest.json", "pal4.rcss", "catalog.txt", "sprites.txt",
                         "sequences.txt", "font-metrics.txt", "layouts/MainWindow.rml"))
UI_DIRS = frozenset(("layouts", "sprites", "fonts", "sequences", "templates", "skins", "buttons", "toolbar"))
UI_SUFFIX = (".rml", ".rcss", ".txt", ".json", ".tga", ".xml", ".ttf", ".seqimage")
CPKS = frozenset(Path(name).stem for name in ORIGINAL_CPK_SHA256 if name.count("/") == 1)
DIRS = ("Common", "cursor", "Music", "PALWorld")
AUDIO_DIRS = ("Music", "PALSound")
SAVE = re.compile(r"[0-9]{1,4}\.(?:dat|png|bmp|jpg|jpeg)")
HEX = re.compile(r"[a-f0-9]{64}")
RESERVED = re.compile(r"(?:CON|PRN|AUX|NUL|COM[1-9\u00b9\u00b2\u00b3]|LPT[1-9\u00b9\u00b2\u00b3])", re.I)
BLOCK = 1024 * 1024
MAX_INDEX = 8 * BLOCK
MAX_FILES = 50000
MAX_BYTES = 32 * 1024**3
ZERO = lambda *_: None


def portable_part(s):
    return (s and s not in (".", "..") and not s.endswith((" ", ".")) and
            not RESERVED.fullmatch(s.split(".", 1)[0]) and
            unicodedata.normalize("NFC", s) == s and
            len(s.encode("utf-8")) <= 255 and
            not any(ord(c) < 32 or ord(c) == 127 or c in '<>:"\\|?*' for c in s))


def kind(name):
    parts = name.split("/")
    if len(name.encode("utf-8")) > 1024 or not all(map(portable_part, parts)):
        raise ValueError(f"无法跨平台使用的路径：{name!r}")
    if len(parts) == 2 and parts[0] == "save" and SAVE.fullmatch(parts[1]):
        return "save"
    if parts[0] == "gamedata" and len(parts) >= 2:
        if len(parts) == 2 and parts[1] in {s + ".cpk" for s in (*CPKS, *AUDIO_DIRS)}:
            return "resource"
        if len(parts) >= 3 and parts[1] in (*DIRS, "PALSound"):
            if parts[-1].lower().endswith((".exe", ".dll", ".bat", ".cmd", ".ps1", ".sh", ".apk", ".lnk")):
                raise ValueError(f"资源目录中有不应打包的文件：{name}")
            return "resource"
    if name.startswith(UI_PREFIX):
        p = name[len(UI_PREFIX):].split("/")
        if (len(p) == 1 or p[0] in UI_DIRS) and p[-1].lower().endswith(UI_SUFFIX):
            return "resource"
    raise ValueError(f"数据包不允许该路径：{name}")


def real_file(path, directory=False):
    s = path.lstat()
    if (getattr(s, "st_file_attributes", 0) & 0x400 or
            not (stat.S_ISDIR(s.st_mode) if directory else stat.S_ISREG(s.st_mode))):
        raise ValueError(f"不支持链接、重解析点或特殊文件：{path}")
    return s


def children_by_name(path):
    real_file(path, True)
    entries = {}
    for f in path.iterdir():
        k = f.name.casefold()
        if k in entries:
            raise ValueError(f"大小写冲突：{entries[k].name} / {f.name}")
        entries[k] = f
    return entries


def tree(directory, prefix):
    real_file(directory, True)
    for f in sorted(directory.iterdir(), key=lambda p: p.name.casefold()):
        if f.is_symlink() or getattr(f.lstat(), "st_file_attributes", 0) & 0x400:
            raise ValueError(f"不支持链接：{f}")
        if f.is_dir():
            yield from tree(f, prefix + "/" + f.name)
        elif f.name.casefold() not in ("thumbs.db", "desktop.ini", ".ds_store"):
            yield prefix + "/" + f.name, f


def canonical_save_name(filename):
    stem, ext = filename.rsplit(".", 1)
    return f"save/{int(stem)}.{ext}"


def paired_saves(candidates):
    """Use the same numeric slots for full packages and standalone saves."""
    slots = {canonical_save_name(n) for n in candidates if n.endswith(".dat") and SAVE.fullmatch(n)}
    if not slots:
        raise ValueError("未找到编号存档（如 1.dat）。请选择存档目录或含 save 的游戏根目录。")
    files = {}
    for n, path in candidates.items():
        if not SAVE.fullmatch(n):
            continue
        name = canonical_save_name(n)
        if name.rsplit(".", 1)[0] + ".dat" not in slots:
            continue
        if name in files:
            raise ValueError(f"存档编号重复：{files[name].name} / {path.name}")
        files[name] = path
    return sorted(files.items())


def validate_names(names, *, save_only=False):
    paths = set()
    dirs = {}
    categories = set()
    full = set()
    saves = set()
    for name in names:
        category = kind(name)
        if save_only and category != "save":
            raise ValueError(f"存档包不允许该路径：{name}")
        if category == "save":
            canonical = canonical_save_name(name[5:])
            if canonical in saves:
                raise ValueError(f"存档编号重复：{name}")
            saves.add(canonical)
        key = name.casefold()
        if key in paths:
            raise ValueError(f"文件名冲突：{name}")
        paths.add(key)
        full.add(name)
        parts = name.split("/")
        for i in range(1, len(parts)):
            prefix = "/".join(parts[:i])
            prior = dirs.setdefault(prefix.casefold(), prefix)
            if prior != prefix:
                raise ValueError(f"目录大小写冲突：{prior} / {prefix}")
        if len(parts) >= 3 and parts[0] == "gamedata":
            categories.add(parts[1])
    if paths.intersection(dirs):
        raise ValueError("文件与目录重名")
    saves = {}
    for name in sorted(full):
        if not name.startswith("save/"):
            continue
        stem, ext = name[5:].rsplit(".", 1)
        key = (int(stem), ext)
        if key in saves:
            raise ValueError(f"存档编号重复：{name}")
        saves[key] = name
    for (slot, _), name in saves.items():
        if (slot, "dat") not in saves:
            raise ValueError(f"缩略图没有对应存档：{name}")
    if save_only:
        if not saves:
            raise ValueError("存档包中没有编号存档。")
        return
    required = {f"gamedata/{s}.cpk" for s in CPKS}
    missing = required - full
    missing.update(set(DIRS) - set(AUDIO_DIRS) - categories)
    if missing:
        raise ValueError("原版资源不完整：" + "、".join(sorted(missing)))
    for audio in AUDIO_DIRS:
        packed = f"gamedata/{audio}.cpk" in full
        if (audio in categories) == packed:
            raise ValueError(f"{audio} 目录和 {audio}.cpk 必须且只能包含一种")
    ui = {name[len(UI_PREFIX):] for name in full if name.startswith(UI_PREFIX)}
    if ui and not UI_REQUIRED <= ui:
        raise ValueError("转换界面不完整：" + "、".join(sorted(UI_REQUIRED - ui)))


def stock_error(reason):
    return ValueError(f"{STOCK_NOTICE}\n{reason}\n{REPAIR_NOTICE}")


def check_cpk_digest(name, digest):
    key = name.casefold()
    expected = ORIGINAL_CPK_SHA256.get(key) or AUDIO_CPK_SHA256.get(key)
    if key.endswith(".cpk") and expected != digest:
        raise stock_error(f"CPK 的 SHA-256 校验失败：{name}")


def check_cpk_paths(files, base):
    actual = {name.casefold() for name, _ in files if name.casefold().endswith(".cpk")}
    # Unknown directories are not packaged, but can still contain mod CPKs.
    stock_dirs = {s.casefold() for s in (*DIRS, "PALSound")}
    for key, directory in base.items():
        if key not in stock_dirs and directory.is_dir():
            actual.update(name.casefold() for name, _ in tree(directory, "gamedata/" + directory.name)
                          if name.casefold().endswith(".cpk"))
    missing = ORIGINAL_CPK_SHA256.keys() - actual
    extra = actual - ORIGINAL_CPK_SHA256.keys() - AUDIO_CPK_SHA256.keys()
    if missing or extra:
        problems = []
        for label, paths in (("缺少原版 CPK", missing), ("请移出非原版 CPK", extra)):
            if paths:
                detail = "、".join(sorted(paths)[:3])
                if len(paths) > 3:
                    detail += f" 等 {len(paths)} 个文件"
                problems.append(f"{label}：{detail}")
        raise stock_error("\n".join(problems))


def game_files(gamedata, audio_stage=None, progress=ZERO):
    """Collect stock assets. Pass a private staging directory to pack loose audio."""
    base = children_by_name(gamedata)
    result = [("gamedata/" + name, path) for name, path in sorted(base.items())
              if name.endswith(".cpk") and "gamedata/" + name not in AUDIO_CPK_SHA256]
    for directory in DIRS:
        if directory not in AUDIO_DIRS and directory.casefold() in base:
            result.extend(tree(base[directory.casefold()], "gamedata/" + directory))
    check_cpk_paths(result, base)
    for audio in AUDIO_DIRS:
        name = f"gamedata/{audio}.cpk"
        archive = base.get(audio.casefold() + ".cpk")
        folder = base.get(audio.casefold())
        if archive is not None:
            # Upgrades keep old loose files in place. Match the runtime and LAN:
            # select only the archive, never silently fall back if its hash fails.
            if folder is not None:
                real_file(folder, True)
            real_file(archive)
            result.append((name, archive))
            continue
        if folder is None and audio == "PALSound":
            patch = gamedata.parent / "gamepatch" / "gamedata" / audio
            if patch.is_dir():
                for parent in (patch.parent.parent, patch.parent, patch):
                    real_file(parent, True)
                folder = patch
        if folder is None:
            raise stock_error(f"缺少 gamedata/{audio} 或 {name}")
        if audio_stage is None:
            result.extend(tree(folder, "gamedata/" + audio))
            continue
        label = f"正在合并并校验 {audio}.cpk"
        progress(label, 0, 0)
        path = audio_stage / (audio + ".cpk")
        try:
            build_archive(folder, path, lambda done, total: progress(f"{label}（{done}/{total}）", 0, 0))
        except ValueError as error:
            raise stock_error(f"音频资源不符合原版要求：{name}，{error}") from error
        result.append((name, path))
    validate_names(n for n, _ in result)
    return result


def source_files(root, include_saves=False, saves_dir=None, ui_dir=None, *, audio_stage=None, progress=ZERO):
    root = Path(root).absolute()
    outer = children_by_name(root)
    if "gamedata" not in outer:
        raise ValueError("选的是仙剑四游戏根目录吗？应包含 gamedata 文件夹。")
    result = game_files(outer["gamedata"], audio_stage, progress)
    if include_saves:
        folder = Path(saves_dir) if saves_dir else outer.get("save")
        if folder is None or not folder.is_dir():
            raise ValueError("已勾选包含存档，但找不到 save 文件夹。可手动指定存档文件夹。")
        result.extend(paired_saves(children_by_name(folder)))
    if ui_dir is not None:
        result.extend(tree(Path(ui_dir), UI_PREFIX.rstrip("/")))
    validate_names(n for n, _ in result)
    return [(name, path, real_file(path)) for name, path in result]


def publish_new(src, dst):
    # Atomic no-replace in the same directory. FAT/exFAT does not support links,
    # but Windows rename fails rather than overwrites if a destination exists.
    if os.name == "nt":
        src.rename(dst)
    else:
        os.link(src, dst)
        src.unlink()


def build(root, output, include_saves=False, saves_dir=None, progress=ZERO, *, ui_dir=None):
    output = Path(output).absolute()
    if output.suffix.casefold() != ".pal4data":
        raise ValueError("输出文件必须使用 .pal4data 扩展名。")
    if output.exists():
        raise FileExistsError(f"不会覆盖现有文件：{output}")
    with tempfile.TemporaryDirectory(prefix=".openpal4-audio-", dir=output.parent) as temp:
        files = source_files(root, include_saves, saves_dir, ui_dir, audio_stage=Path(temp), progress=progress)
        return _build_files(files, output, HEADER, progress)


def build_saves(saves_dir, output, progress=ZERO):
    """Package numbered saves without requiring game resources or prepared UI."""
    output = Path(output).absolute()
    if output.suffix.casefold() != ".pal4save":
        raise ValueError("输出文件必须使用 .pal4save 扩展名。")
    if output.exists():
        raise FileExistsError(f"不会覆盖现有文件：{output}")
    folder = Path(saves_dir).absolute()
    candidates = children_by_name(folder)
    if not any(n.endswith(".dat") and SAVE.fullmatch(n) for n in candidates):
        child = candidates.get("save")
        if child is not None and child.is_dir():
            candidates = children_by_name(child)
    files = [(name, path, real_file(path)) for name, path in paired_saves(candidates)]
    validate_names((name for name, _, _ in files), save_only=True)
    return _build_files(files, output, SAVE_HEADER, progress)


def _scan(src, name, layered, dst=None, advance=None):
    """Hash the same bytes that are checked and staged. Buffer one S4 save at most."""
    h = hashlib.sha256()
    copied = 0
    envelope = None
    while block := src.read(BLOCK):
        if not copied and name.startswith("save/") and name.endswith(".dat") and block.startswith(b"P4LAY"):
            envelope = bytearray()
        copied += len(block)
        if envelope is not None:
            if copied > MAX_SAVE:
                raise ValueError(f"分层存档过大：{name}")
            envelope.extend(block)
        h.update(block)
        if dst is not None:
            dst.write(block)
        if advance:
            advance(copied)
    if envelope is not None:
        validate_layer_archive(envelope)
        layered.add(int(Path(name).stem))
    return copied, h.hexdigest()


def _external_cache(name, layered):
    return name.startswith("save/") and not name.endswith(".dat") and int(Path(name).stem) in layered


def _build_files(files, output, header, progress):
    if any(name.startswith("save/") and not 0 < info.st_size <= MAX_SAVE for name, _, info in files):
        raise ValueError("存档包内每个文件大小必须大于 0 且不超过 64 MiB。")
    sizes = sum(s.st_size for _, _, s in files)
    if len(files) > MAX_FILES or sizes > MAX_BYTES:
        raise ValueError("超过 v1 文件数或总大小限制。")
    if shutil.disk_usage(output.parent).free < sizes + 2 * 1024 * len(files) + 16 * BLOCK:
        raise OSError("输出位置可用空间不足。")
    index = [header]
    # First hash the source, then stream it into the ZIP and check it again.
    # The manifest being first makes Android's streaming import possible.
    scans = []
    layered = set()
    done = 0
    for name, path, initial in files:
        with path.open("rb") as src:
            copied, digest = _scan(src, name, layered, advance=lambda n: progress(
                "正在校验文件（SHA-256）", done + n, sizes * 2))
        check_cpk_digest(name, digest)
        if copied != initial.st_size or real_file(path).st_mtime_ns != initial.st_mtime_ns:
            raise ValueError(f"制作时原文件发生变化：{path}")
        scans.append((name, path, initial, digest))
        done += copied
    for name, _, initial, digest in scans:
        if _external_cache(name, layered):
            done += initial.st_size
        else:
            index.append(f"{initial.st_size}\t{digest}\t{name}")
    manifest = ("\n".join(index) + "\n").encode("utf-8")
    if len(manifest) > MAX_INDEX:
        raise ValueError("资源清单过大。")
    fd, tmp = tempfile.mkstemp(prefix=".openpal4-", suffix=".part", dir=output.parent)
    os.close(fd)
    pending = Path(tmp)
    try:
        with zipfile.ZipFile(pending, "w", compression=zipfile.ZIP_STORED, allowZip64=True) as archive:
            archive.writestr(MANIFEST, manifest)
            for name, path, initial, expected in scans:
                if _external_cache(name, layered):
                    continue
                h = hashlib.sha256()
                copied = 0
                member = zipfile.ZipInfo(name)
                member.file_size = initial.st_size
                with path.open("rb") as src, archive.open(member, "w") as dst:
                    while block := src.read(BLOCK):
                        h.update(block)
                        dst.write(block)
                        copied += len(block)
                        progress("正在生成数据包", done + copied, sizes * 2)
                digest = h.hexdigest()
                check_cpk_digest(name, digest)
                if copied != initial.st_size or digest != expected or real_file(path).st_mtime_ns != initial.st_mtime_ns:
                    raise ValueError(f"制作时原文件发生变化：{path}")
                done += copied
        publish_new(pending, output)
    finally:
        pending.unlink(missing_ok=True)
    return len(index)-1, sum(n.startswith("save/") and n.endswith(".dat") for n, *_ in files)


def _hd_images(files):
    """Collect logical images shared by loose and packed adaptive deployments."""
    manifest = json.loads(files["manifest.json"].read_text(encoding="utf-8"))
    images = manifest.get("project_images") if isinstance(manifest, dict) else None
    if not isinstance(images, list) or not all(isinstance(row, dict) and isinstance(row.get("file"), str)
                                               for row in images):
        raise ValueError("高清 UI 缺少原始图像清单。")
    expected = {row["file"] for row in images}
    if any(not name.startswith(("buttons/", "skins/", "toolbar/")) or name.startswith("skins/atlases/")
           for name in expected):
        raise ValueError("高清 UI 原始图像路径错误。")
    for line in files["sprites.txt"].read_text(encoding="utf-8").splitlines():
        fields = line.split("\t")
        if len(fields) != 2 or not fields[0] or not fields[1].startswith("sprites/"):
            raise ValueError("高清 UI 精灵索引格式错误。")
        expected.add(fields[1])
    for name in expected:
        kind(UI_PREFIX + name)
        if not name.endswith(".tga"):
            raise ValueError(f"高清 UI 图像格式错误：{name}")
    required = {"buttons/xindekaishi1.tga", "skins/title-Sample01logo.tga",
                "skins/hd-sidebar-xianshu.tga", "skins/hd-kuang0-xianshukuang1.tga"}
    if not required <= expected or not any(name.startswith("sprites/") for name in expected):
        raise ValueError("高清 UI 缺少主菜单、仙术或基础精灵资源。")
    return expected


def _tga_size(file, name):
    with file.open("rb") as stream:
        header = stream.read(18)
    if len(header) != 18 or header[1:3] != b"\x00\x02" or header[16] != 32:
        raise ValueError(f"高清 UI 图像不是未压缩的 32 位 TGA：{name}")
    width = int.from_bytes(header[12:14], "little")
    height = int.from_bytes(header[14:16], "little")
    if not (0 < width <= 16384 and 0 < height <= 16384) or (
            file.stat().st_size < 18 + header[0] + width * height * 4):
        raise ValueError(f"高清 UI 图像尺寸错误或文件不完整：{name}")
    return width, height


def _validate_hd_images(files, deployment):
    expected = _hd_images(files)
    for name in expected & files.keys():
        _tga_size(files[name], name)
    if "atlas_format" not in deployment:
        missing = expected - files.keys()
        if missing:
            raise ValueError(f"高清 UI 缺少单图：{min(missing)}")
        return

    pages = {}
    mapped = set()
    for number, line in enumerate(files["atlases.txt"].read_text(encoding="utf-8").splitlines(), 1):
        fields = line.split("\t")
        if len(fields) != 3 or not re.fullmatch(r"[0-9]+(?: [0-9]+){3}", fields[2]):
            raise ValueError(f"高清 UI 图集索引第 {number} 行格式错误。")
        name, page, region = fields
        if name not in expected or name in mapped or name in files:
            raise ValueError(f"高清 UI 图集条目无效或重复：{name}")
        if not re.fullmatch(r"skins/atlases/[a-zA-Z0-9_-]+-[0-9]+\.tga", page) or page not in files:
            raise ValueError(f"高清 UI 图集文件无效或缺失：{page}")
        if page not in pages:
            pages[page] = _tga_size(files[page], page)
        x, y, w, h = map(int, region.split())
        if not w or not h or x + w > pages[page][0] or y + h > pages[page][1]:
            raise ValueError(f"高清 UI 图集裁剪范围错误：{name}")
        mapped.add(name)
    # State transitions and explicit source rectangles can retain standalone
    # textures. They are authenticated in deployment.json like the atlas pages.
    if (not mapped or mapped != expected - files.keys() or
            pages.keys() != {name for name in files if name.startswith("skins/atlases/")}):
        raise ValueError("高清 UI 图集索引与资源清单不一致。")
    for key, count in (("packed_images", len(mapped)), ("atlas_pages", len(pages))):
        if key in deployment and (type(deployment[key]) is not int or deployment[key] != count):
            raise ValueError(f"高清 UI 图集数量与部署清单不一致：{key}")


def _validate_ui_fonts(files):
    if "custom-fonts.txt" not in files:
        return
    from hd_ui import validate_font

    families = set()
    for line in files["custom-fonts.txt"].read_text(encoding="utf-8").splitlines():
        if not line:
            continue
        name, _, family = line.partition("\t")
        if (not re.fullmatch(r"[a-zA-Z0-9_-]+", family) or family in families or
                not name.startswith("fonts/") or not name.lower().endswith(".ttf") or name not in files):
            raise ValueError(f"高清 UI 字体索引无效或缺少文件：{name}")
        families.add(family)
        validate_font(files[name])


def validate_ui_atlas(files):
    """Validate virtual TGA bindings without requiring Pillow in the maker."""
    manifest = json.loads(files["manifest.json"].read_bytes())
    atlas = manifest.get("texture_atlas", {})
    if atlas.get("version") != 1 or atlas.get("index") != "sprites/atlas.txt" or "sprite-map.json" not in files:
        raise ValueError("不支持的高清 UI 图集格式。")
    pages = {}
    for page in atlas["pages"]:
        name = page["file"]
        if name in pages or not re.fullmatch(r"sprites/atlas-[0-9]+\.tga", name) or name not in files:
            raise ValueError(f"高清 UI 图集缺失或重复：{name}")
        with files[name].open("rb") as stream:
            header = stream.read(18)
        w, h = (int.from_bytes(header[i:i+2], "little") for i in (12, 14))
        if (len(header) != 18 or header[1:3] != b"\0\2" or header[16] != 32 or
                not 0 < max(w, h) <= 4096 or min(w, h) == 0 or [w, h] != page["size"] or
                files[name].stat().st_size < 18 + header[0] + w*h*4):
            raise ValueError(f"高清 UI 图集尺寸或格式错误：{name}")
        pages[name] = w, h
    if set(pages) != {name for name in files if name.endswith(".tga")}:
        raise ValueError("图集包中存在未登记的贴图。")
    expected = {s["file"].removeprefix("../") for s in json.loads(files["sprite-map.json"].read_bytes()).values()}
    expected.update(s["file"] for s in manifest["project_images"])
    seen, used = set(), set()
    for line in files["sprites/atlas.txt"].read_text(encoding="ascii").splitlines():
        key, name, *fields = line.split("\t")
        x, y, w, h, lw, lh = map(int, fields)
        if (key in seen or name not in pages or min(x, y, w, h, lw, lh) <= 0 or
                x+w >= pages[name][0] or y+h >= pages[name][1] or
                (key not in expected and not re.fullmatch(r"pal4-ui:imagesets/[\w.-]+\.png\?(?:[0-9]+,){4}0", key))):
            raise ValueError(f"高清 UI 图集索引错误：{key}")
        seen.add(key)
        used.add(name)
    if expected - seen or used != pages.keys():
        raise ValueError("高清 UI 图集索引不完整。")
    return seen


def validate_prepared_hd_ui(ui_dir):
    """Require the compiled runtime, including known processed artwork."""
    source = Path(ui_dir)
    if not source.is_dir():
        raise FileNotFoundError(f"缺少高清 UI 部署目录：{source}")
    files = {name[len(UI_PREFIX):]: file for name, file in tree(source, UI_PREFIX.rstrip("/"))}
    if "deployment.json" not in files:
        raise ValueError("高清 UI 资源包不完整：deployment.json")
    real_file(files["deployment.json"])
    deployment = json.loads(files["deployment.json"].read_text(encoding="utf-8"))
    if not isinstance(deployment, dict):
        raise ValueError("高清 UI 部署清单格式错误。")
    atlas = "atlas_format" in deployment
    if atlas and (type(deployment["atlas_format"]) is not int or deployment["atlas_format"] != 1):
        raise ValueError("高清 UI 图集版本不受支持。")
    if not atlas and ("atlases.txt" in files or any(n.startswith("skins/atlases/") for n in files)):
        raise ValueError("高清 UI 图集缺少版本声明。")
    # Loose deployments have no format tag. Recognize the adaptive inventory
    # art even when stale legacy files are present, then check the full catalog.
    adaptive = atlas or "skins/hd-sidebar-xianshu.tga" in files or "skins/hd-kuang0-xianshukuang1.tga" in files
    required = UI_REQUIRED | ({"layouts/magicWindow.rml"} if adaptive else
                              set() if "sprites/atlas.txt" in files else
                              {"skins/battle-text-hkab.tga", "toolbar/juqing-frame-1.tga"})
    if atlas:
        required |= {"atlases.txt"}
    if not required <= files.keys():
        raise ValueError("高清 UI 资源包不完整：" + "、".join(sorted(required - files.keys())))
    for name in files:
        kind(UI_PREFIX + name)
    members = deployment.get("members")
    if not isinstance(members, dict) or set(members) != files.keys() - {"deployment.json"}:
        raise ValueError("高清 UI 资源包的清单与文件不一致。")
    for name, expected in members.items():
        real_file(files[name])
        with files[name].open("rb") as stream:
            if hashlib.file_digest(stream, "sha256").hexdigest() != expected:
                raise ValueError(f"高清 UI 文件校验失败：{name}")
    if adaptive:
        _validate_hd_images(files, deployment)
    _validate_ui_fonts(files)
    if not adaptive:
        images = validate_ui_atlas(files) if "sprites/atlas.txt" in files else files.keys()
        if not {"skins/battle-text-hkab.tga", "toolbar/juqing-frame-1.tga"} <= images:
            raise ValueError("高清 UI 资源包缺少处理过的战斗或工具栏贴图。")
    return source


def build_with_hd_ui(root, output, include_saves=False, saves_dir=None, progress=ZERO, *, ui_dir=None):
    """Pack the publisher's prepared HD UI without converting player assets."""
    if ui_dir is None:
        base = Path(sys._MEIPASS) if getattr(sys, "frozen", False) else Path(__file__).resolve().parents[2]
        ui_dir = base / "prepared-hd-ui"
    progress("正在核对预制高清 UI", 0, 0)
    return build(root, output, include_saves, saves_dir, progress,
                 ui_dir=validate_prepared_hd_ui(ui_dir))


def prepare_hd_ui(root, output, progress=ZERO, *, exporter=None):
    """Generate the portable UI privately from this player's original CPK."""
    frozen = getattr(sys, "frozen", False)
    repo = Path(__file__).resolve().parents[2] if not frozen else Path(sys._MEIPASS)
    tools = repo / "tools/ui/rmlui"
    if not frozen:
        sys.path.insert(0, str(tools))
    from hd_ui import compile_hd_ui
    exporter = Path(exporter) if exporter is not None else repo / "pal4-rmlui-export.exe"
    if not exporter.is_file():
        raise FileNotFoundError("缺少本地界面转换工具 pal4-rmlui-export.exe。")
    output = Path(output).absolute()
    if output.exists():
        raise FileExistsError(f"不会覆盖现有文件：{output}")
    root = Path(root).absolute()
    data = children_by_name(root).get("gamedata")
    if not data:
        raise ValueError("未找到原版 gamedata 文件夹。")
    cpk = children_by_name(data).get("ui.cpk")
    if not cpk:
        raise stock_error("缺少原版 CPK：gamedata/ui.cpk")
    real_file(cpk)
    with cpk.open("rb") as stream:
        check_cpk_digest("gamedata/ui.cpk", hashlib.file_digest(stream, "sha256").hexdigest())
    progress("正在从本机原版生成界面", 0, 0)
    with tempfile.TemporaryDirectory(prefix=".openpal4-ui-", dir=output.parent) as tmp:
        stage = Path(tmp)
        orig = stage / "original"
        deployed = stage / "runtime"
        run = subprocess.run([str(exporter), str(cpk), str(orig)], capture_output=True,
                             creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        if run.returncode:
            raise OSError("无法读取原版 UI.CPK：" + run.stderr.decode(errors="replace").strip())
        compile_hd_ui(orig, deployed, root, progress)
        validate_prepared_hd_ui(deployed)
        deployed.rename(output)
    return output


def build_full(root, output, include_saves=False, saves_dir=None, progress=ZERO, *, exporter=None):
    output = Path(output).absolute()
    if output.exists():
        raise FileExistsError(f"不会覆盖现有文件：{output}")
    with tempfile.TemporaryDirectory(prefix=".openpal4-maker-", dir=output.parent) as tmp:
        deployed = prepare_hd_ui(root, Path(tmp) / "runtime", progress, exporter=exporter)
        return build(root, output, include_saves, saves_dir, progress, ui_dir=deployed)


def read_index(archive):
    members = archive.infolist()
    if not members or len(members) > MAX_FILES + 1 or members[0].filename != MANIFEST:
        raise ValueError("无效数据包：缺少前置数据清单或文件数超限。")
    if members[0].file_size > MAX_INDEX:
        raise ValueError("资源清单过大。")
    for m in members:
        mode = (m.external_attr >> 16) & 0xffff
        if (m.orig_filename != m.filename or m.is_dir() or m.compress_type != zipfile.ZIP_STORED
                or m.compress_size != m.file_size or m.flag_bits & 9
                or stat.S_IFMT(mode) not in (0, stat.S_IFREG)):
            raise ValueError(f"无效 ZIP 条目：{m.filename}")
    lines = archive.read(members[0]).decode("utf-8").split("\n")
    if lines[0] not in (HEADER, SAVE_HEADER) or lines[-1] != "" or len(lines) != len(members) + 1:
        raise ValueError("不支持的数据包格式或清单条目数不一致。")
    rows = {}
    total = 0
    for line, m in zip(lines[1:-1], members[1:]):
        size, digest, name = line.split("\t")
        if not re.fullmatch(r"(?:0|[1-9][0-9]{0,11})", size) or int(size) != m.file_size or not HEX.fullmatch(digest) or name != m.filename or name in rows:
            raise ValueError(f"资源清单与 ZIP 条目不一致：{m.filename}")
        total += int(size)
        if name.startswith("save/") and not 0 < int(size) <= MAX_SAVE:
            raise ValueError(f"存档文件大小不合法：{name}")
        if total > MAX_BYTES:
            raise ValueError("资源总大小超限。")
        rows[name] = (m, digest)
    validate_names(rows, save_only=lines[0] == SAVE_HEADER)
    # Legacy v1 allowed tool-specific PALSound.cpk alongside loose Music.
    # Music.cpk first appeared with the deterministic two-archive writer.
    if "gamedata/Music.cpk" in rows:
        for name, (_, digest) in rows.items():
            if name.casefold() in AUDIO_CPK_SHA256:
                check_cpk_digest(name, digest)
    return rows


def verify(source, new_root=None, include_saves=False):
    """Verify all bytes; optionally unpack into a directory that must not exist."""
    target = Path(new_root).absolute() if new_root else None
    if target is not None and (target.exists() or target.is_symlink()):
        raise FileExistsError("解包必须使用不存在的新目录，不会写入现有存档或目录。")
    with zipfile.ZipFile(source) as archive:
        rows = read_index(archive)
        include_saves = include_saves or archive.read(archive.infolist()[0]).startswith((SAVE_HEADER + "\n").encode())
        stage = None
        try:
            if target:
                needed = sum(m.file_size for n, (m, _) in rows.items() if include_saves or not n.startswith("save/"))
                if shutil.disk_usage(target.parent).free < needed + 16 * BLOCK:
                    raise OSError("解包位置可用空间不足。")
                stage = Path(tempfile.mkdtemp(prefix=".openpal4-", dir=target.parent))
            layered = set()
            for name, (member, digest) in rows.items():
                write = stage and (include_saves or not name.startswith("save/"))
                with archive.open(member) as src:
                    if write:
                        path = stage.joinpath(*name.split("/"))
                        path.parent.mkdir(parents=True, exist_ok=True)
                        with path.open("xb") as dst:
                            _, actual = _scan(src, name, layered, dst)
                    else:
                        _, actual = _scan(src, name, layered)
                if actual != digest:
                    raise ValueError(f"SHA-256 校验失败：{name}")
            if target:
                if include_saves:
                    for name in rows:
                        if _external_cache(name, layered):
                            stage.joinpath(*name.split("/")).unlink()
                if target.exists() or target.is_symlink():
                    raise FileExistsError("目标目录已存在，未覆盖。")
                stage.rename(target)
                stage = None
        finally:
            if stage is not None:
                shutil.rmtree(stage)
    return len(rows), sum(n.startswith("save/") and n.endswith(".dat") for n in rows)


def cli():
    parser = argparse.ArgumentParser(description="OpenPAL4 跨平台游戏数据包工具")
    sub = parser.add_subparsers(dest="command", required=True)
    make = sub.add_parser("create", help=STOCK_NOTICE, description=STOCK_NOTICE + REPAIR_NOTICE)
    make.add_argument("game_root", type=Path)
    make.add_argument("output", type=Path)
    make.add_argument("--include-saves", action="store_true")
    make.add_argument("--save-dir", type=Path)
    save = sub.add_parser("create-save", help="无需游戏资源，单独打包存档")
    save.add_argument("save_directory", type=Path)
    save.add_argument("output", type=Path)
    ui = make.add_mutually_exclusive_group()
    ui.add_argument("--ui-exporter", type=Path, help="Generate portable runtime UI from local original UI.CPK")
    ui.add_argument("--prepared-ui", type=Path, help="Use an already locally converted and deployed UI directory")
    check = sub.add_parser("verify")
    check.add_argument("package", type=Path)
    extract = sub.add_parser("extract")
    extract.add_argument("package", type=Path)
    extract.add_argument("new_directory", type=Path)
    extract.add_argument("--include-saves", action="store_true")
    args = parser.parse_args()
    try:
        if args.command == "create":
            if args.prepared_ui:
                result = build_with_hd_ui(args.game_root, args.output, args.include_saves, args.save_dir, ui_dir=args.prepared_ui)
            else:
                result = build_full(args.game_root, args.output, args.include_saves, args.save_dir, exporter=args.ui_exporter)
        elif args.command == "create-save":
            result = build_saves(args.save_directory, args.output)
        else:
            result = verify(args.package, getattr(args, "new_directory", None), getattr(args, "include_saves", False))
        print(f"完成：{result[0]} 个文件，包内 {result[1]} 个存档。")
    except (OSError, ValueError, zipfile.BadZipFile) as error:
        parser.exit(1, f"失败：{error}\n")


if __name__ == "__main__":
    cli()
