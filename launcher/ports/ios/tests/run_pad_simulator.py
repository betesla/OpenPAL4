"""Run the real UIKit editor in a disposable iPad simulator, without game data."""
import argparse
import json
from pathlib import Path
import platform
import plistlib
import subprocess
import tempfile
import time


def sim(*args, **kwargs):
    return subprocess.check_output(["xcrun", "simctl", *args], text=True, **kwargs).strip()


def await_checks(documents, timeout=90):
    stage = documents / "pad-stage.txt"
    last = None
    deadline = time.monotonic() + timeout
    while True:
        value = stage.read_text() if stage.is_file() else "(app has not entered main)"
        if value != last:
            print(value, flush=True)
            last = value
        if value == "PAD_TRACKING_OK":
            return
        if time.monotonic() >= deadline:
            raise RuntimeError("Pad editor checks did not complete; last stage: " + value)
        time.sleep(.25)


def diagnostics(documents):
    if documents:
        stderr = documents / "pad-stderr.txt"
        if stderr.is_file():
            print(stderr.read_text(errors="replace")[-3500:], flush=True)
    # Simulator crashes before main cannot update the stage. Do not print
    # whole device logs, which include unrelated process and account details.
    reports = Path.home() / "Library/Logs/DiagnosticReports"
    for path in sorted(reports.glob("PadTest*.ips"), reverse=True)[:1]:
        try:
            report = json.loads(path.read_text().split("\n", 1)[1])
            thread = next((t for t in report.get("threads", []) if t.get("triggered")), {})
            frames = report.get("lastExceptionBacktrace") or thread.get("frames", [])
            print("PadTest:", report.get("exception"), report.get("termination"),
                  [f.get("symbol") for f in frames[:12]], flush=True)
        except (OSError, IndexError, ValueError):
            print("PadTest crash report present but not readable", flush=True)


def run(extra_check=None):
    # Pick an installed iPad/runtime combination without touching an existing tablet.
    devices = json.loads(sim("list", "devices", "available", "--json"))["devices"]
    runtime, model = next((runtime, device["deviceTypeIdentifier"])
                          for runtime, group in reversed(list(devices.items()))
                          if ".iOS-" in runtime for device in group
                          if ".iPad" in device.get("deviceTypeIdentifier", ""))
    print(runtime, model, flush=True)
    bundle = "org.openpal4.tests.pad"
    with tempfile.TemporaryDirectory() as tmp:
        app = Path(tmp) / "PadTest.app"
        app.mkdir()
        (app / "Info.plist").write_bytes(plistlib.dumps(dict(
            CFBundleIdentifier=bundle, CFBundleName="PadTest", CFBundleExecutable="PadTest",
            CFBundlePackageType="APPL", CFBundleVersion="1", CFBundleShortVersionString="1.0",
            CFBundleSupportedPlatforms=["iPhoneSimulator"], UIDeviceFamily=[2],
            MinimumOSVersion="15.0", UILaunchScreen={})))
        extra = ["-DPAL4_EXTRA_SIM_CHECK=1", str(extra_check)] if extra_check else []
        subprocess.run(["xcrun", "--sdk", "iphonesimulator", "clang++", "-std=c++20", "-fobjc-arc",
                        "-target", platform.machine()+"-apple-ios15.0-simulator", "-I.",
                        "-framework", "UIKit", "-framework", "Foundation", "-framework", "QuartzCore",
                        "-framework", "CoreGraphics",
                        str(Path(__file__).with_name("pad_tracking.mm")), *extra, "-o", str(app / "PadTest")],
                       check=True)
        udid = sim("create", "PadTracking", model, runtime)
        documents = None
        try:
            print("Booting new simulator", flush=True)
            sim("bootstatus", udid, "-b", timeout=540)
            print("Installing PadTest", flush=True)
            sim("install", udid, str(app), timeout=300)
            documents = Path(sim("get_app_container", udid, bundle, "data", timeout=120)) / "Documents"
            if not documents.is_absolute() or (documents / "pad-stage.txt").exists():
                raise RuntimeError("Expected an empty, fresh PadTest data container")
            print("Launching PadTest", flush=True)
            print(sim("launch", udid, bundle, timeout=300), flush=True)
            await_checks(documents)
            if extra_check:
                print("Passed simulator check:", extra_check, flush=True)
        except Exception as error:
            if isinstance(error, subprocess.TimeoutExpired) and error.stdout:
                output = error.stdout
                if isinstance(output, bytes):
                    output = output.decode(errors="replace")
                print("Last simulator output:", output[-1200:], flush=True)
            diagnostics(documents)
            raise
        finally:
            sim("delete", udid)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--extra-check", type=Path, help="Objective-C++ source defining void RunExtraChecks()")
    run(parser.parse_args().extra_check)
