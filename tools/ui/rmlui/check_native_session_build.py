"""Reject existing native objects older than a selected public UI ABI header.

MSBuild tracking files can omit a local header after interrupted incremental
builds. This read-only check follows repository includes independently. It is a
freshness gate, not proof of binary equivalence or a substitute for a build.
Never delete sources to repair a failure; invalidate only audited generated
objects and rebuild their owning targets, then run the behavioral regressions.
"""
import argparse
from collections import defaultdict, deque
import json
from pathlib import Path
import re


def inspect(build, header=None):
    root = Path(__file__).resolve().parents[3]
    build = Path(build).resolve()
    header = Path(header).resolve() if header else root/'game/ports/windows_rw/ui/native_cegui_ui_session.h'
    if not header.is_file() or not header.is_relative_to(root):
        raise ValueError('Use an existing header inside the migration checkout')
    include_roots = [root/'game', root/'game', root/'game/ui/rmlui/include']
    sources = list((root/'src/reconstruction').rglob('*.cpp')) + list((root/'game/ports/windows_rw').rglob('*.cpp')) + list((root/'game/tests').rglob('*.cpp')) + list((root/'game/ports').rglob('*.cpp'))
    reverse = defaultdict(set)
    pending = deque(p.resolve() for p in sources)
    scanned = set()
    while pending:
        path = pending.popleft()
        if path in scanned:
            continue
        scanned.add(path)
        try:
            text = path.read_text(encoding='utf-8-sig')
        except (OSError, UnicodeError):
            continue
        for name in re.findall(r'^\s*#\s*include\s*"([^"]+)"', text, re.M):
            dependency = next((p.resolve() for p in [path.parent/name, *(d/name for d in include_roots)] if p.is_file()), None)
            if dependency is not None and dependency.is_relative_to(root):
                reverse[dependency].add(path)
                pending.append(dependency)
    affected = {header.resolve()}
    pending = deque(affected)
    while pending:
        for path in reverse[pending.popleft()]:
            if path not in affected:
                affected.add(path)
                pending.append(path)
    source_names = {p.stem.casefold() for p in sources if p.resolve() in affected}
    matching = [p for p in build.rglob('*.obj') if p.stem.casefold() in source_names]
    if not matching:
        raise RuntimeError('No matching compiled native objects; use the native build directory')
    stale = []
    for path in matching:
        if path.stat().st_mtime_ns < header.stat().st_mtime_ns:
            owner = next((p.name[:-4] for p in path.parents if p.name.endswith('.dir')), None)
            stale.append(dict(object=str(path), target=owner))
    return dict(status='failed' if stale else 'passed', header=str(header),
                dependent_sources=sum(p.suffix == '.cpp' for p in affected),
                matching_existing_objects=len(matching), stale_objects=stale,
                behavioral_equivalence_proven=False)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', required=True)
    parser.add_argument('--output', help='Optional JSON evidence file')
    parser.add_argument('--header', help='Public ABI header to audit; defaults to the native session header')
    args = parser.parse_args()
    receipt = inspect(args.build, args.header)
    if args.output:
        Path(args.output).write_text(json.dumps(receipt, indent=2), encoding='utf-8')
    print(json.dumps(receipt))
    raise SystemExit(bool(receipt['stale_objects']))
