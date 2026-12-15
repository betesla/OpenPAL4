"""Validate generated RML and RCSS bytes without confusing source XML hashes."""
import hashlib


def verify_layout_integrity(assets, manifest):
    version = manifest.get('layout_style_hashes_version')
    if version not in (None, 1):
        raise ValueError('Unsupported layout/style hash version')
    expected = {}
    for row in manifest.get('layouts', []):
        if version == 1 and 'rml_sha256' not in row:
            raise ValueError('Missing generated RML hash')
        if 'rml_sha256' in row:
            expected[row['rml']] = row['rml_sha256']
    styles = manifest.get('stylesheet_sha256', {})
    if version == 1 and set(styles) != set(manifest.get('stylesheets', [])):
        raise ValueError('Incomplete stylesheet hashes')
    expected.update(styles)
    for member, digest in expected.items():
        path = (assets/member).resolve()
        if not path.is_relative_to(assets.resolve()) or not path.is_file():
            raise ValueError('Missing or foreign layout/style member: '+member)
        if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
            raise ValueError('Generated layout/style hash mismatch: '+member)
    return version == 1
