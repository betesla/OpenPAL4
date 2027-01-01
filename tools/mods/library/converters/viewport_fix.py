"""Make a corrected viewport conversion from an authenticated existing conversion."""
import argparse
import json
import os
import shutil
from pathlib import Path
from viewport import canonical, conversion_manifest, fix_docks, projects

def fix(source, registry, out):
    source, out = source.resolve(), out.absolute()
    if out.exists() or out.is_symlink() or out.resolve().is_relative_to(source):
        raise ValueError('output must be a new directory outside the source')
    entries = json.loads(registry.read_bytes())['entries']
    verified = list(projects(source, entries))
    if any('portEdition' in row[2] for row in verified):
        raise ValueError('source is already repaired')
    out.mkdir(parents=True)
    try:
        for name, root, _ in verified:
            dest = out / 'projects' / name
            for path in root.rglob('*'):
                if path.is_symlink(): raise ValueError('source symlink')
                target = dest / path.relative_to(root)
                if path.is_dir(): target.mkdir(parents=True, exist_ok=True)
                elif path.is_file():
                    target.parent.mkdir(parents=True, exist_ok=True)
                    if path.relative_to(root).as_posix() == 'content/viewport.json':
                        target.write_bytes(canonical(fix_docks(json.loads(path.read_bytes()))))
                    elif path == root / 'mod.json':
                        target.write_bytes(conversion_manifest(path.read_bytes(), name, entries[name]))
                    else: shutil.copyfile(path, target)
        store = source / 'store'
        if store.is_symlink() or not store.is_dir(): raise ValueError('missing or invalid store')
        if store.is_dir():
            target = out / 'store'; target.mkdir()
            for block in store.iterdir():
                if block.is_symlink() or not block.is_file() or len(block.name) != 64 or any(c not in '0123456789abcdef' for c in block.name):
                    raise ValueError('invalid store member')
                os.link(block, target / block.name)
        rows = list(projects(out, entries))
        if any('portEdition' not in row[2] for row in rows): raise ValueError('repair verification failed')
    except BaseException:
        shutil.rmtree(out)
        raise

if __name__ == '__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--source',type=Path,required=True)
    p.add_argument('--registry',type=Path,required=True)
    p.add_argument('--out',type=Path,required=True)
    a=p.parse_args(); fix(a.source,a.registry,a.out)
