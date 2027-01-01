"""Use the manager's real launch gate and select a private review slot."""
import argparse
from pathlib import Path
import sys
import subprocess
import tempfile
import shutil

HERE = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(HERE/"manager"), str(HERE), str(HERE/"combat")]
from handoff import EngineStore, local_entry_config, verified_game
from manager import Manager


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("manager", type=Path)
    cli.add_argument("slot", choices=("10","11"))
    cli.add_argument("--check", action="store_true")
    args = cli.parse_args()
    executable = args.manager.resolve(strict=True)
    paths = local_entry_config(executable.with_name("manager-launch.json"))
    manager = Manager(paths["managerRoot"], paths["host"])
    store = EngineStore(paths["engineRoot"])

    def run(argv, **options):
        slot = options["cwd"]/"user"/"save"/(args.slot+".dat")
        if not slot.is_file():
            raise FileNotFoundError(slot)
        argv.extend(["--load-slot",args.slot])
        if args.check:
            sys.path.insert(0,str(HERE/"combat"))
            from live import displays
            displays()
            options["env"].update(PAL4_TEST_DISPLAY="1", __COMPAT_LAYER="HIGHDPIAWARE")
            argv.extend(["--hidden","--test-seconds","18","--width","800","--height","600","--audio-backend","null"])
            options["timeout"]=180
            logs = Path(tempfile.mkdtemp(prefix="check-slot-"+args.slot+"-",dir=options["cwd"]))
            # The native launch gate requires the branch's own log directory.
            # Keep each check's evidence separately without changing that path.
            live_log=Path(argv[argv.index("--logs")+1])/"runtime.log"
            if live_log.exists():
                shutil.copyfile(live_log,logs/"previous.log")
            options["env"]["PAL4_MOD_LOG"]=str(logs/"assets.jsonl")
        options.update(stdout=None,stderr=None)
        result = subprocess.run(argv, **options)
        if args.check:
            shutil.copyfile(live_log,logs/"runtime.log")
            trace=(logs/"runtime.log").read_text("utf-8",errors="replace")
            model={"10":"106","11":"107"}[args.slot]
            if ("desktop=3840x2160" not in trace or "saved_display_restore=skipped" not in trace
                    or f"save loaded slot={args.slot} scene=M01/1 leader=2" not in trace
                    or f"actors/palactor/{model}/{model}.dff" not in (logs/"assets.jsonl").read_text("utf-8")):
                raise RuntimeError("Wrong scene, model or display")
        return result

    print(verified_game(manager,store,run=run,manager_exe=executable,data=paths["data"]))


if __name__ == "__main__":
    main()
