"""Compare converted font metrics with an explicit native DLL font oracle."""
import argparse
import hashlib
import json
from pathlib import Path
import xml.etree.ElementTree as ET


def extent(glyphs, text):
    advance = right = 0
    for code in map(ord, text):
        if code in glyphs:
            glyph = glyphs[code]
            right = max(right, advance + int(glyph['Right']))
            advance += int(glyph['Advance'])
    return max(right, advance)


def verify(assets, oracle_path, output):
    if output.exists():
        raise FileExistsError('Use a new font metrics verification output')
    oracle = json.loads(oracle_path.read_text(encoding='utf-8'))
    manifest = json.loads((assets/'manifest.json').read_text(encoding='utf-8'))
    font = next(f for f in manifest['fonts'] if f['name'] == oracle['font'])
    metrics_file = assets/font['metrics_file']
    digest = lambda p: hashlib.sha256(p.read_bytes()).hexdigest()
    assert digest(metrics_file) == font['metrics_sha256']
    root = ET.parse(metrics_file).getroot()
    assert root.tag == 'SourceFontMetrics' and root.attrib['Version'] == '1'
    assert root.attrib['FreeType'] == '2.3.1'
    assert int(root.attrib['Size']) == oracle['source_size']
    assert root.attrib['SourceSha256'] == digest(assets/font['file'])
    glyphs = {int(g.attrib['Codepoint']): g.attrib for g in root.findall('Glyph')}
    cases = []
    for expected in oracle['glyphs']:
        code = expected['codepoint']
        # Require explicit glyph presence; missing mappings cannot pass by
        # returning the same zero extent as a missing glyph in the oracle.
        assert code in glyphs
        single, pair = extent(glyphs, chr(code)), extent(glyphs, chr(code)*2)
        assert single == expected['original_single'], (code, single, expected)
        assert pair == expected['original_pair'], (code, pair, expected)
        cases.append(dict(codepoint=code, single=single, pair=pair))
    report = dict(status='passed', font=font['name'], size=oracle['source_size'],
                  glyph_cases=cases, oracle_sha256=digest(oracle_path),
                  metrics_sha256=digest(metrics_file), source_font_sha256=root.attrib['SourceSha256'],
                  unavailable_glyph_count=len(root.findall('UnavailableGlyph')),
                  full_font_equivalence=False, runtime_integration=False,
                  all_ui_migrated=False)
    output.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(dict(status='passed', glyph_cases=len(cases), runtime_integration=False)))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('assets', 'oracle', 'output'):
        parser.add_argument('--'+name, required=True, type=Path)
    args = parser.parse_args()
    verify(args.assets, args.oracle, args.output)
