"""Verify failed player startup never silently falls back to a legacy UI host.

Uses an already validated private smoke install, restores its UI files, and
launches only hidden, muted processes owned by this test. Positive player and
legacy workflows are covered by test_native_game_windows.py.
"""
import argparse
import json
import os
from pathlib import Path
import subprocess
from test_native_game_windows import desktop, digest


def run(install, output):
    install, output = Path(install).resolve(), Path(output).resolve()
    executable = install/'OpenPAL4-RmlUi.exe'
    assets = install/'ui/rmlui'
    if not executable.is_file() or not (assets/'deployment.json').is_file():
        raise ValueError('An existing private deployed smoke install is required')
    if any((install/name).exists() for name in ('CEGUIBase.dll', 'OIRAMLOOK.dll')):
        raise ValueError('This probe requires the ordinary install without legacy UI DLLs')
    if output.exists():
        raise FileExistsError(output)
    css = assets/'pal4.rcss'
    backup = assets/'pal4.rcss.startup-probe'
    if backup.exists():
        raise FileExistsError(backup)
    before = {str(p): digest(p) for p in (install/'config.cfg', install/'pal4.set', css)}
    output.mkdir(parents=True)
    environment = {k: v for k, v in os.environ.items()
                   if not k.startswith(('PAL4_COMPARE_', 'PAL4_RMLUI_', 'PAL4_NATIVE_')) and k != 'PAL4_UI_BACKEND'}
    environment.update(PAL4_COMPARE_NONACTIVATING='1', PAL4_COMPARE_SCRIPTED_INPUT='1',
                       PAL4_COMPARE_FRAME_STEP_MS='17', TEMP=str(install/'temp'), TMP=str(install/'temp'))
    observations = []
    initial_desktop = desktop()
    for name, settings, expected in (
            ('missing-style', {}, 'RmlUi runtime asset is missing:'),
            ('invalid-backend', {'PAL4_UI_BACKEND': 'unknown'}, 'PAL4_UI_BACKEND must be rmlui or cegui'),
            ('conflicting-legacy', {'PAL4_UI_BACKEND': 'cegui', 'PAL4_RMLUI_DATA': str(assets)},
             'CEGUI selection conflicts with PAL4_RMLUI_DATA')):
        case = output/name
        case.mkdir()
        if name == 'missing-style':
            css.rename(backup)
        try:
            with (case/'stdout.log').open('wb') as stdout, (case/'stderr.log').open('wb') as stderr:
                process = subprocess.Popen([str(executable), str(install/'config.cfg'), '--play'],
                                           cwd=install, env=environment | settings,
                                           stdout=stdout, stderr=stderr, creationflags=subprocess.CREATE_NO_WINDOW)
                (case/'pid.txt').write_text(str(process.pid), encoding='utf-8')
                try:
                    code = process.wait(timeout=60)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait()
                    raise
            text = '\n'.join((case/file).read_text(encoding='utf-8', errors='replace')
                             for file in ('stdout.log', 'stderr.log'))
            assert code != 0 and expected in text, (name, code, text[-4000:])
            assert 'Native menu/loading backend:' not in text
            observations.append(dict(case=name, exit_code=code, expected_error=expected))
        finally:
            if name == 'missing-style':
                backup.rename(css)
    assert before == {path: digest(Path(path)) for path in before}
    final_desktop = desktop()
    uninterrupted = initial_desktop['last_input'] == final_desktop['last_input']
    if uninterrupted:
        assert initial_desktop == final_desktop
    receipt = dict(status='passed', cases=observations, source_files_restored=True,
                   application_sha256=digest(executable), legacy_ui_dlls_staged=[],
                   desktop_observation=dict(status='preserved' if uninterrupted else 'inconclusive_concurrent_input',
                                            before=initial_desktop, after=final_desktop),
                   all_ui_migrated=False, full_game_teardown=False)
    (output/'acceptance.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
    print(json.dumps(receipt))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--install', required=True)
    parser.add_argument('--output', required=True)
    args = parser.parse_args()
    run(args.install, args.output)
