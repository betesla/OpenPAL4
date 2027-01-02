"""Real-distribution integration test; only work on private disposable copies."""
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import zipfile

def test(executable, previous, archive):
    with tempfile.TemporaryDirectory() as work:
        root = Path(work)
        old = root / "mods/openpal4/gamedatas/ui"
        shutil.copytree(previous, old)
        save = root / "save/1.dat"
        save.parent.mkdir()
        save.write_bytes(b"preserved")
        pin = json.loads((Path(__file__).resolve().parents[3] / "launcher/versions/hd-ui.json").read_bytes())
        new = old.with_name("ui-hd-" + pin['version'])
        target = root / ("OpenPAL4-HD-UI-" + pin['version'] + ".zip")
        def launch(expected):
            subprocess.run([executable, root, expected], check=True)
        launch("old")
        target.write_bytes(b"truncated")
        launch("old")
        shutil.copyfile(archive, target)
        custom = old / "mod.txt"
        custom.write_text("unmanaged")
        launch("old")
        assert not new.exists()
        custom.unlink()
        launch("new")
        target.unlink()
        launch("new")
        with zipfile.ZipFile(archive) as z:
            for name in z.namelist():
                assert (new/name).read_bytes() == z.read(name), name
        atlas = next((new / "skins/atlases").glob("*.tga"))
        atlas.write_bytes(b"partial")
        launch("old")
        assert save.read_bytes() == b"preserved"
        assert hashlib.sha256((old / "deployment.json").read_bytes()).hexdigest() == (
            "2abee513ea915afd55017db879b57e5335ea3c29a7675f3c673ec60ae4d75c34")

if __name__ == "__main__":
    test(*sys.argv[1:])
