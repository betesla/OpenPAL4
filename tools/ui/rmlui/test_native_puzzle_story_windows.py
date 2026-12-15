"""Verify original NO006_key -> func7004 -> modern puzzle -> original result.

Uses source slot10 and disclosed bounded actor positioning. All interaction,
puzzle input, script waits and mechanism actions use the normal game loop.
"""
import argparse
import json
import os
from pathlib import Path
from PIL import Image
from test_native_game_windows import run


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'output'):
        parser.add_argument('--' + name, required=True)
    args = parser.parse_args()
    flag = 'PAL4_RMLUI_SMOKE_PUZZLE_STORY'
    previous = os.environ.get(flag)
    os.environ[flag] = '1'
    try:
        run(args.build, args.game_root, args.assets, args.output, load=True, archive_slot=10)
    finally:
        if previous is None:
            os.environ.pop(flag, None)
        else:
            os.environ[flag] = previous
    output = Path(args.output)
    host = json.loads((output / 'acceptance.json').read_text(encoding='utf-8'))
    for field in ('original_gob_interaction', 'actual_story_puzzle_entry', 'bounded_actor_positioning',
                  'cancel_preserves_mechanism', 'same_suspended_context', 'actual_success',
                  'original_wall_opened', 'original_machine_action', 'player_hud_restored',
                  'puzzle_document_released', 'ordinary_pointer_input', 'all48_globals_verified'):
        if not host[field]:
            raise RuntimeError('Missing original puzzle story evidence: ' + field)
    if host['SDK_entry_fixture'] or host['natural_navigation'] or host['all_ui_migrated']:
        raise RuntimeError('Puzzle story receipt overclaims scope')
    if host['source_layout'] != 3 or host['moves'] != 19 or host['tile_checks'] != 171:
        raise RuntimeError('Source layout3 walkthrough evidence differs')
    if (host['mechanism_variable'], host['mechanism_original_address'],
            host['mechanism_before'], host['mechanism_after']) != ('maze_var6', '0x90ded8', 0, 1):
        raise RuntimeError('Original registered mechanism variable differs')
    snapshot = json.loads((output / 'install/runtime/source-interactions-M07-6.json').read_text(encoding='utf-8'))
    if (snapshot['world'], snapshot['area'], snapshot['story']) != ('M07', '6', 41602):
        raise RuntimeError('Original puzzle story source differs')
    for name in ('cancel', 'cancel-return', 'success', 'opened'):
        if not (output / 'install/runtime' / f'puzzle-story-{name}.rgba').is_file():
            raise RuntimeError('Missing actual story capture: ' + name)
    for raw in (output / 'install/runtime').glob('puzzle-story-*.rgba'):
        pixels = raw.read_bytes()
        if len(pixels) != 800 * 600 * 4:
            raise RuntimeError('Unexpected story route frame dimensions')
        png = raw.with_suffix('.png')
        Image.frombytes('RGBA', (800, 600), pixels).save(png)
        if Image.open(png).convert('RGBA').tobytes() != pixels:
            raise RuntimeError('Story route PNG conversion changed pixels')
        raw.unlink()
    print(json.dumps(host))
