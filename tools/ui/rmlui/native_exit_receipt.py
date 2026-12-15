"""Post-process evidence only after the owned game process has returned normally."""
import json


def verify_normal_exit(install, output, modern=True):
    receipt = json.loads((install/'runtime/normal-exit.json').read_text(encoding='utf-8'))
    assert receipt['status'] == 'passed' and receipt['sdk_shutdowns'] == 1
    for key in ('ui_retired', 'game_owners_retired', 'packages_closed', 'globals_released',
                'window_destroyed', 'input_released'):
        assert receipt[key], key
    text = '\n'.join((output/name).read_text(encoding='utf-8', errors='replace')
                     for name in ('stdout.log', 'stderr.log'))
    if modern:
        assert text.count('RmlUi host retirement: context_removed=1 source_font_buffers=0 active_host=0') == 1
        assert text.count('RmlUi D3D9 retirement: geometries=0 textures=0') == 1
    assert 'PASS: native player normal exit' in text
    return receipt
