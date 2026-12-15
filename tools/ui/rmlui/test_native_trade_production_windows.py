"""Verify the production Trade composition and formal Win32 RmlUi input/render path."""
import argparse
import json
import subprocess
from pathlib import Path
from test_native_game_windows import digest, desktop


def run(build, game_root, assets, output):
    from PIL import Image
    build, game_root, assets, output = (Path(p).resolve() for p in (build, game_root, assets, output))
    if output.exists():
        raise FileExistsError('Use a new evidence directory')
    paths = [game_root/'gamedata/ui.cpk', game_root/'config.cfg', game_root/'pal4.set']
    hashes = {str(p): digest(p) for p in paths}
    before = desktop()
    output.mkdir(parents=True)
    exe = build/'Release/pal4_native_rmlui_trade_production_view_tests.exe'
    with (output/'stdout.log').open('wb') as stdout, (output/'stderr.log').open('wb') as stderr:
        subprocess.run([str(exe), str(game_root), str(assets), str(output/'native')],
                       stdout=stdout, stderr=stderr, check=True, timeout=180,
                       creationflags=subprocess.CREATE_NO_WINDOW)
    after = desktop()
    assert hashes == {str(p): digest(p) for p in paths}
    receipt = json.loads((output/'native/receipt.json').read_text(encoding='utf-8'))
    stages = json.loads((output/'native/stages.json').read_text(encoding='utf-8'))
    assert receipt['status'] == 'passed'
    for key in ('legacy_layout_absent', 'production_trade_view', 'actual_transactions', 'actual_models_details_comparison',
                'original_flower_lh_lifecycle', 'source_ui_camera_setup', 'source_world_prerender',
                'formal_win32_pointer', 'focus_cancel', 'modal_gate', 'close_reopen_retirement',
                'snapshot_does_not_reopen'):
        assert receipt[key], key
    assert not receipt['natural_npc_flow'] and not receipt['game_state_return']
    assert receipt['pointer_events'] > 20 and receipt['world_changed_pixels'] > 0
    assert receipt['prompt_stages'] >= 4
    assert {'property-open', 'property-confirmation', 'property-bought', 'property-sold',
            'equipment-open', 'equipment-bought', 'equipment-sold', 'closed',
            'recipe-open', 'recipe-bought'} <= set(stages)
    assert not [line for line in (output/'native/rmlui.log').read_text(encoding='utf-8').splitlines()
                if line.startswith(('0:', '1:', '2:', '3:'))]
    captures = list(output.rglob('*.rgba'))
    assert len(captures) == receipt['framebuffer_captures'] >= 10
    for raw in captures:
        pixels = raw.read_bytes()
        assert len(pixels) == 800*600*4
        png = raw.with_suffix('.png')
        Image.frombytes('RGBA', (800, 600), pixels).save(png)
        assert Image.open(png).convert('RGBA').tobytes() == pixels
        raw.unlink()
    uninterrupted = before['last_input'] == after['last_input']
    if uninterrupted:
        assert before == after
    receipt.update(source_files_unchanged=True, source_hashes=hashes, normal_ui_stop=True,
                   executable_sha256=digest(exe), asset_manifest_sha256=digest(assets/'manifest.json'),
                   desktop_observation=dict(status='preserved' if uninterrupted else 'inconclusive_concurrent_input', before=before, after=after))
    (output/'acceptance.json').write_text(json.dumps(receipt, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(receipt, ensure_ascii=False))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'output'):
        parser.add_argument('--'+name, required=True)
    args = parser.parse_args()
    run(args.build, args.game_root, args.assets, args.output)
