"""Compare hidden native CommonDialog controllers with the original DLL backend."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess


def run(build, game_root, assets, output):
    from PIL import Image
    build, game_root, assets, output = (Path(p).resolve() for p in (build, game_root, assets, output))
    if output.exists():
        raise FileExistsError('Use a new evidence directory')
    output.mkdir(parents=True)
    executable = build/'Release/pal4_native_rmlui_prompt_tests.exe'
    receipts = {}
    for backend in ('rmlui', 'legacy'):
        with (output/(backend+'-stdout.log')).open('wb') as stdout, (output/(backend+'-stderr.log')).open('wb') as stderr:
            subprocess.run([str(executable), str(game_root), str(assets), str(output/backend), backend],
                           stdout=stdout, stderr=stderr, check=True, timeout=60,
                           creationflags=subprocess.CREATE_NO_WINDOW)
        receipt = json.loads((output/backend/'geometry.json').read_text(encoding='utf-8'))
        assert receipt['status'] == 'passed' and receipt['case_count'] == 80
        assert receipt['sdk_wait'] and receipt['copied_callback_reentry'] and not receipt['all_ui_migrated']
        receipts[backend] = receipt
        grammar = json.loads((output/backend/'break-label-grammar.json').read_text())
        assert grammar['status'] == 'passed' and grammar['original_br_label'] and grammar['case_sensitive']
        for raw in (output/backend).glob('*.rgba'):
            pixels = raw.read_bytes()
            assert len(pixels) == 800*600*4
            png = raw.with_suffix('.png')
            Image.frombytes('RGBA', (800, 600), pixels).save(png)
            assert Image.open(png).convert('RGBA').tobytes() == pixels
            raw.unlink()
    for actual, expected in zip(receipts['rmlui']['cases'], receipts['legacy']['cases'], strict=True):
        assert (actual['text'], actual['flags']) == (expected['text'], expected['flags'])
        for box, reference in zip(actual['boxes'], expected['boxes'], strict=True):
            assert len(box) == len(reference) == 4
            assert all(abs(a-b) < 0.02 for a, b in zip(box, reference)), (actual, expected)
    diagnostics = [line for line in (output/'rmlui/rmlui.log').read_text().splitlines()
                   if line.startswith(('0:', '1:', '2:', '3:'))]
    assert not diagnostics, diagnostics
    sources = [executable, game_root/'gamedata/ui.cpk', game_root/'OIRAMLOOK.dll', output/'legacy/geometry.json']
    receipt = dict(status='passed', geometry_cases=80, original_geometry_match=True,
                   original_break_label_grammar_verified=True,
                   sdk_wait=True, copied_callback_reentry=True, process_exit_codes=[0, 0],
                   rmlui_colour_pixels=True, legacy_rich_text_oracle_verified=False,
                   rmlui_diagnostics_clean=True, original_visual_parity=False, all_ui_migrated=False,
                   evidence_sha256={str(p): hashlib.sha256(p.read_bytes()).hexdigest() for p in sources})
    (output/'acceptance.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
    print(json.dumps(receipt))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'game-root', 'assets', 'output'):
        parser.add_argument('--'+name, required=True)
    args = parser.parse_args()
    run(args.build, args.game_root, args.assets, args.output)
