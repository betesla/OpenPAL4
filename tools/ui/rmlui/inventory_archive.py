"""Resolve CPK index ancestry using the existing PackageReader exporter.

This inventory proves index coverage, not text-free artwork or visual parity.
It does not parse or decrypt archives independently and never exports payloads.
"""
import argparse
import csv
import hashlib
import io
import json
import subprocess
from pathlib import Path


def resolve_entries(rows):
    entries = {}
    for row in rows:
        if len(row) != 4 or row[2] not in ('file', 'directory'):
            raise ValueError('invalid archive entry row')
        key, parent = int(row[0]), int(row[1])
        if not 0 < key <= 0xffffffff or not 0 <= parent <= 0xffffffff:
            raise ValueError('invalid archive entry hash')
        if key in entries:
            raise ValueError('ambiguous archive entry hash')
        name = row[3]
        if not name or name in ('.', '..') or any(c in name for c in '/\\:\x00\r\n\t'):
            raise ValueError('unsafe or absent archive entry name')
        entries[key] = dict(hash=key, parent_hash=parent, name=name,
                            directory=row[2] == 'directory')
    paths = {}
    def path(key, ancestors=()):
        if key in paths:
            return paths[key]
        if key in ancestors:
            raise ValueError('cycle in archive entry ancestry')
        entry = entries[key]
        parent = entry['parent_hash']
        if parent:
            if parent not in entries or not entries[parent]['directory']:
                raise ValueError('missing or non-directory archive parent')
            prefix = path(parent, (*ancestors, key))
            value = prefix+'/'+entry['name']
        else:
            value = entry['name']
        paths[key] = value
        return value
    result = [dict(entry, path=path(key)) for key, entry in entries.items()]
    if len({e['path'].casefold() for e in result}) != len(result):
        raise ValueError('ambiguous archive member path')
    return sorted(result, key=lambda e: e['path'].casefold())


def inventory(exporter, archive, encoding='gb18030'):
    result = subprocess.run([str(exporter), str(archive), '--list-entries'],
                            capture_output=True, check=True)
    rows = csv.reader(io.StringIO(result.stdout.decode(encoding)), delimiter='\t',
                      escapechar='\\', doublequote=False, strict=True)
    entries = resolve_entries(rows)
    with archive.open('rb') as stream:
        digest = hashlib.file_digest(stream, 'sha256').hexdigest()
    return dict(scope=__doc__.strip(), archive_sha256=digest,
                archive_bytes=archive.stat().st_size, name_encoding=encoding,
                file_entries=sum(not e['directory'] for e in entries),
                directory_entries=sum(e['directory'] for e in entries), entries=entries,
                full_text_migration_verified=False)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--exporter', type=Path, required=True)
    parser.add_argument('--archive', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--name-encoding', default='gb18030')
    args = parser.parse_args()
    result = inventory(args.exporter.resolve(), args.archive.resolve(), args.name_encoding)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps({k: result[k] for k in ('file_entries', 'directory_entries')}))
