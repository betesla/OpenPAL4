"""Build the offline UI and CPK allowlist used by the Android Steam importer."""
import hashlib
from pathlib import Path
import sys
import zipfile
import zlib

from pal4_data_package import ORIGINAL_CPK_SHA256, UI_PREFIX, tree, validate_prepared_hd_ui


def stage(prepared, assets):
    ui = validate_prepared_hd_ui(prepared)
    assets.mkdir(parents=True, exist_ok=True)
    rows = []
    with zipfile.ZipFile(assets / "ui.zip", "w", zipfile.ZIP_DEFLATED) as archive:
        for full, path in sorted(tree(ui, UI_PREFIX.rstrip("/"))):
            name = full.removeprefix(UI_PREFIX)
            data = path.read_bytes()
            info = zipfile.ZipInfo(name)
            info.compress_type = zipfile.ZIP_DEFLATED
            archive.writestr(info, data)
            rows.append(f"{len(data)}\t{hashlib.sha256(data).hexdigest()}\t{zlib.crc32(data)}\t{name}\n")
    (assets / "ui.tsv").write_text("".join(rows), encoding="utf-8", newline="\n")
    (assets / "cpks.txt").write_text("".join(f"{sha}  {name}\n" for name, sha in sorted(
        ORIGINAL_CPK_SHA256.items())), encoding="utf-8", newline="\n")


if __name__ == "__main__":
    stage(Path(sys.argv[1]), Path(sys.argv[2]))
