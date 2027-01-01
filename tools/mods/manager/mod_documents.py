"""Export only native-verified document members, never install paths or run files."""
from pathlib import Path
import hashlib
import os
import shutil
import tempfile
import unicodedata
import zipfile


def write(archive, files, destination):
    dest = Path(destination)
    if dest.suffix.lower() != ".zip" or os.path.lexists(dest):
        raise ValueError("请选择尚不存在的 ZIP 文件。")
    used = set()
    total = 0
    with tempfile.TemporaryFile() as staged:
        with archive.open("rb") as source, zipfile.ZipFile(staged, "w", zipfile.ZIP_DEFLATED) as output:
            for row in files:
                name = row["path"]
                canonical = unicodedata.normalize("NFC", name).upper()
                if canonical in used:
                    raise ValueError("资料包存在同名文档。")
                used.add(canonical)
                source.seek(row["offset"])
                remaining = row["size"]
                digest = hashlib.sha256()
                with output.open(name, "w") as entry:
                    while remaining:
                        block = source.read(min(65536, remaining))
                        if not block:
                            raise ValueError("导出中资料被截断。")
                        digest.update(block)
                        entry.write(block)
                        remaining -= len(block)
                        total += len(block)
                if digest.hexdigest() != row["sha256"]:
                    raise ValueError("导出中资料内容发生变化。")
        staged.seek(0)
        with dest.open("xb") as output:
            shutil.copyfileobj(staged, output)
    return {"zip": str(dest), "files": len(used), "bytes": total}
