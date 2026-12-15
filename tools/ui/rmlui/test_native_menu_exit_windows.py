"""Exercise the real title Exit action and ordinary shutdown in a private copy."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
from test_native_game_windows import desktop, digest
from native_exit_receipt import verify_normal_exit


def run(source_install, output):
    source_install, output = Path(source_install).resolve(), Path(output).resolve()
    if not (source_install/'ui/rmlui/deployment.json').is_file():
        raise ValueError('A validated private default RmlUi install is required')
    if output.exists():
        raise FileExistsError(output)
    sources = {str(source_install/name): digest(source_install/name)
               for name in ('OpenPAL4-RmlUi.exe', 'config.cfg', 'pal4.set')}
    output.mkdir(parents=True)
    install = output/'install'
    shutil.copytree(source_install, install, symlinks=True,
                    ignore=shutil.ignore_patterns('runtime', 'temp', 'save', 'snapshoot'))
    for name in ('runtime', 'temp', 'save', 'snapshoot'):
        (install/name).mkdir()
    environment = {k: v for k, v in os.environ.items()
                   if not k.startswith(('PAL4_COMPARE_', 'PAL4_RMLUI_', 'PAL4_NATIVE_')) and k != 'PAL4_UI_BACKEND'}
    environment.update(PAL4_COMPARE_NONACTIVATING='1', PAL4_COMPARE_SCRIPTED_INPUT='1',
                       PAL4_COMPARE_FRAME_STEP_MS='17', PAL4_RMLUI_SMOKE_DIR=str(install/'runtime'),
                       PAL4_RMLUI_SMOKE_EXIT_MENU='1', PAL4_NATIVE_CRASH_DUMP_DIR=str(output),
                       TEMP=str(install/'temp'), TMP=str(install/'temp'))
    before = desktop()
    with (output/'stdout.log').open('wb') as stdout, (output/'stderr.log').open('wb') as stderr:
        process = subprocess.Popen([str(install/'OpenPAL4-RmlUi.exe'), str(install/'config.cfg'), '--play'],
                                   cwd=install, env=environment, stdout=stdout, stderr=stderr,
                                   creationflags=subprocess.CREATE_NO_WINDOW)
        (output/'pid.txt').write_text(str(process.pid), encoding='utf-8')
        try:
            code = process.wait(timeout=60)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()
            raise
    assert code == 0, f'Title Exit failed; see {output}'
    receipt = verify_normal_exit(install, output)
    assert receipt['menu_exit_action'] and receipt['menu_exit_actions'] == 1
    request = json.loads((install/'runtime/menu-exit-request.json').read_text(encoding='utf-8'))
    assert request['status'] == 'input_requested' and request['down_inputs'] == 2 and request['enter_inputs'] == 1
    assert sources == {path: digest(Path(path)) for path in sources}
    after = desktop()
    uninterrupted = before['last_input'] == after['last_input']
    if uninterrupted:
        assert before == after
    receipt.update(application_sha256=digest(install/'OpenPAL4-RmlUi.exe'), exit_code=code,
                   ordinary_title_exit_action=True, source_files_unchanged=True,
                   desktop_observation=dict(status='preserved' if uninterrupted else 'inconclusive_concurrent_input',
                                            before=before, after=after))
    (output/'acceptance.json').write_text(json.dumps(receipt, indent=2), encoding='utf-8')
    print(json.dumps(receipt))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--install', required=True)
    parser.add_argument('--output', required=True)
    args = parser.parse_args()
    run(args.install, args.output)
