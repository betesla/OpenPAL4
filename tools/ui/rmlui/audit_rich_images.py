"""Audit database rich-image consumers separately from static layout sprites.

The TSV comes from NativeGameDatabase, not a search through binary strings.
This verifies declared coverage and reviewed pixels, not runtime or visual parity.
"""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import re
import xml.etree.ElementTree as ET
from PIL import Image


def audit(source, consumers, static_audit, reviews):
    report = json.loads(static_audit.read_text(encoding='utf-8'))
    definitions = {(row['table'], row['source']): row
                   for row in report['rich_image_definitions']}
    reviewed = {row['source']: row for row in json.loads(reviews.read_text(encoding='utf-8'))['entries']}
    sets = {}
    for path in (source/'imagesets').glob('*.imageset'):
        root = ET.parse(path).getroot()
        if root.get('Name') in sets:
            raise ValueError('duplicate original rich imageset')
        sets[root.get('Name')] = root
    results = []
    for row in csv.DictReader(consumers.read_text(encoding='utf-8').splitlines(), delimiter='\t'):
        attributes = dict(re.findall(r'\b(set|name)\s*=\s*["\']?([\w.-]+)', row['markup']))
        if set(attributes) != {'set', 'name'}:
            raise ValueError('unsupported source rich image markup')
        reference = 'set:'+attributes['set']+' image:'+attributes['name']
        root = sets[attributes['set']]
        matches = [node for node in root if node.get('Name') == attributes['name']]
        if len(matches) != 1:
            raise ValueError('ambiguous or absent original rich image')
        node = matches[0]
        member = root.get('Imagefile').replace('\\', '/')
        if not member.lower().startswith('gamedata/ui/'):
            raise ValueError('foreign original rich atlas')
        path = (source/member[12:]).resolve()
        if not path.is_relative_to(source.resolve()):
            raise ValueError('unsafe original rich atlas')
        x, y, width, height = (int(node.get(key)) for key in ('XPos', 'YPos', 'Width', 'Height'))
        with Image.open(path) as atlas:
            if min(x, y) < 0 or min(width, height) <= 0 or x+width > atlas.width or y+height > atlas.height:
                raise ValueError('invalid original rich crop')
            pixels = atlas.convert('RGBA').crop((x, y, x+width, y+height)).tobytes()
        digest = hashlib.sha256(pixels).hexdigest()
        review = reviewed.get(reference)
        definition = definitions.get((row['table'], reference))
        if not review or review['rgba_sha256'] != digest:
            status = 'unreviewed-or-changed-pixels'
        elif review['kind'] == 'text':
            status = 'authored-live-replacement' if definition and definition['text'] else 'unreplaced-text'
        elif review['kind'] == 'illustration':
            status = 'reviewed-illustration' if not definition else 'unexpected-illustration-replacement'
        else:
            raise ValueError('unknown rich image review kind')
        results.append(dict(row, source=reference, rgba_sha256=digest, status=status,
                            replacement_layout=definition['layout'] if definition else None))
    unresolved = [row for row in results if row['status'] not in ('authored-live-replacement', 'reviewed-illustration')]
    return dict(scope=__doc__.strip(), status='incomplete' if unresolved else 'passed',
                unique_source_images=len({row['source'] for row in results}), consumers=len(results),
                unique_text_images=len({row['source'] for row in results if row['status'] == 'authored-live-replacement'}),
                consumer_tsv_sha256=hashlib.sha256(consumers.read_bytes()).hexdigest(),
                static_audit_sha256=hashlib.sha256(static_audit.read_bytes()).hexdigest(),
                asset_manifest_sha256=report['asset_manifest_sha256'],
                unresolved=unresolved, entries=results, full_text_migration_verified=False)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('source', 'consumers', 'static-audit', 'reviews', 'output'):
        parser.add_argument('--'+name, type=Path, required=True)
    args = parser.parse_args()
    result = audit(args.source, args.consumers, args.static_audit, args.reviews)
    args.output.write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps({key: result[key] for key in ('status', 'unique_source_images', 'consumers', 'unique_text_images')}))
    if result['unresolved']:
        raise SystemExit(1)
