"""Windows Tk integration of a real, isolated Manager and a disposable local native health fixture."""

import json
import os
import shutil
import sys
import tempfile
import time
import traceback
from pathlib import Path

from baseline import BASE, TREE, arguments, check, digest, fresh, read, save, versions


def source(a, out):
    old, new = versions(a)
    key = read(a.old / "trust.json")[BASE]
    check(read(a.new / "trust.json")[BASE] == key, "new signer differs from old pin")
    if a.catalog is None:
        folder = out / "offline"
        (folder / "packages").mkdir(parents=True)
        shutil.copyfile(a.new / "library/pal4.base.p4mod", folder / "packages/pal4.base.p4mod")
        save(
            folder / "index.json",
            dict(packages=[dict(id=BASE, key=key, sha256=new["digest"], version=new["version"])]),
        )
    else:
        folder = a.catalog.resolve(strict=True)
    rows = [r for r in read(folder / "index.json")["packages"] if r["id"] == BASE]
    check(
        len(rows) == 1
        and rows[0]["version"] == new["version"]
        and rows[0]["key"] == key
        and rows[0]["sha256"] == new["digest"] == digest(folder / "packages/pal4.base.p4mod"),
        "offline source mismatch",
    )
    return old, new, key, folder


def run(a, out):
    check(sys.platform == "win32", "Windows test only")
    seal = read(a.seal / "seal.json")
    host = a.seal / "windows/pal4_mod.exe"
    check(digest(host) == seal["files"]["windows/pal4_mod.exe"]["sha256"], "wrong host")
    old, new, key, catalog = source(a, out)
    mods = TREE / "tools/mods"
    # combat/live.py expects the sibling verify module. gui.py later prepends
    # dev/ which has an unrelated verify.py of its own.
    sys.path.insert(0, str(mods / "combat"))
    from live import displays

    sys.path[:0] = [str(mods / "manager"), str(mods), str(mods / "dev")]
    import ctypes
    from ctypes import wintypes

    from engines import EngineStore, test_engines
    from gui import App, Manager, filedialog, messagebox, simpledialog, tk, ttk
    from PIL import ImageGrab

    check(
        __import__("live").__file__
        and Path(__import__("live").__file__).resolve() == (mods / "combat/live.py").resolve(),
        "display helper mismatch",
    )
    os.environ["PAL4_TEST_DISPLAY"] = "1"
    tempfile.tempdir = str(out)
    manager = Manager(out / "manager", host)
    manager.trust_package("official", BASE, key)
    manager.install_batch(
        [
            dict(
                author="official",
                id=BASE,
                path=a.old / "library/pal4.base.p4mod",
                sha256=old["digest"],
                version=old["version"],
            )
        ]
    )
    manager.activate(manager.preview(dict(base=BASE, enabled=[])))
    engineRoot = out / "engines"
    engine = EngineStore(engineRoot)
    test = test_engines.NativeTest()
    test.setUp()
    try:
        manifest, signature = test.fixture()
        prompts = []
        events = []
        answers = []
        paths = []
        strings = []
        step = "start"

        def pop(queue, title):
            check(queue and queue[0][0] == title, "unexpected GUI prompt " + str(title))
            return queue.pop(0)[1]

        def consent(title, prompt, **kwargs):
            yes = pop(answers, title)
            prompts.append(dict(step=step, title=title, prompt=prompt, choice=yes))
            if title == "发现基础包新版":
                check(old["version"] + " → " + new["version"] in prompt, "wrong version prompt")
            return yes

        def info(title, prompt, **kwargs):
            check(title == "已安装" and "预演" in prompt, "unexpected notification")
            prompts.append(dict(step=step, title=title, prompt=prompt))

        messagebox.askyesno = consent
        messagebox.showinfo = info
        simpledialog.askstring = lambda title, prompt, **kw: pop(strings, title)
        filedialog.askopenfilename = lambda **kw: str(pop(paths, kw["title"]))
        filedialog.askdirectory = lambda **kw: str(pop(paths, kw["title"]))
        user = ctypes.windll.user32
        user.SetProcessDPIAware()
        screens = [d for d in displays() if (d["width"], d["height"]) == (3840, 2160)]
        check(screens, "no active 3840x2160 display")
        d = screens[0]
        save(out / "display.json", d)
        root = tk.Tk()
        root.withdraw()
        app = App(root, manager, engineRoot)
        errors = []
        root.report_callback_exception = lambda typ, val, tb: errors.append(
            "".join(traceback.format_exception(typ, val, tb))
        )

        def settle():
            deadline = time.monotonic() + 210
            idle = 0
            while time.monotonic() < deadline:
                root.update()
                check(not errors, str(errors))
                idle = 0 if app.busy else idle + 1
                if idle >= 8:
                    return
                time.sleep(0.04)
            raise RuntimeError("worker timeout: " + step)

        def buttons(w):
            for c in w.winfo_children():
                if isinstance(c, ttk.Button):
                    yield c
                yield from buttons(c)

        def click(title, label):
            nonlocal step
            step = label
            controls = [x for x in buttons(root) if x.cget("text") == title and x.winfo_ismapped()]
            check(len(controls) == 1 and not controls[0].instate(["disabled"]), "not reachable: " + title)
            controls[0].invoke()
            settle()
            check(not (paths or strings or answers), "prompt not shown " + title)
            state = manager._state()
            result = app.output.get("1.0", "end").strip()
            summary = json.loads(result)
            events.append(
                dict(
                    step=step,
                    button=title,
                    status=app.status.get(),
                    summary=summary,
                    binding=state.get("binding"),
                    active=state.get("active"),
                    version=state["installed"][BASE]["version"],
                )
            )
            save(out / "events.json", events)
            save(out / "prompts.json", prompts)
            x, y = root.winfo_rootx(), root.winfo_rooty()
            w, h = root.winfo_width(), root.winfo_height()
            check(
                d["x"] <= x < x + w <= d["x"] + 3840 and d["y"] <= y < y + h <= d["y"] + 2160,
                "window left designated display",
            )
            ImageGrab.grab(bbox=(x, y, x + w, y + h), all_screens=True, include_layered_windows=True).save(
                out / (label + ".png")
            )
            check(
                not app.status.get().endswith("失败")
                and summary.get("ok", True)
                and not summary.get("error"),
                label + " failed",
            )
            return summary

        def match(expectedRow, installed, repeat):
            state = manager._state()
            base = state["installed"][BASE]
            check(
                base["sha256"] == installed["digest"] and base["version"] == installed["version"],
                "installed version mismatch",
            )
            active = engine.status()["active"]
            bind = state["binding"]
            check(
                active
                and all(
                    active[k] == bind[k] for k in ["slot", "lock", "branch", "planned", "modRootSha256"]
                ),
                "torn pair",
            )
            check(bind["planned"] == state["active"] and bind["slot"] == slot, "wrong active engine")
            branch, lock = engine._branch(active)
            check(
                read(manager.root / "generations" / state["active"] / "lock.json") == lock
                and lock["packages"][BASE] == expectedRow,
                "wrong active lock",
            )
            expectedRoot = a.new if expectedRow == new else a.old
            check(
                lock["providers"] == read(expectedRoot / "profile.lock")["providers"],
                "official provider mismatch",
            )
            check(
                (branch / "user/save/1.dat").read_bytes() == b"test branch" * repeat,
                "private branch inheritance mismatch",
            )
            return bind

        try:
            # Negative offsets in Tk are relative to the virtual desktop edge;
            # use Win32 physical placement before deiconifying instead.
            root.attributes("-alpha", 0.0)
            root.geometry("3400x1350+0+0")
            root.deiconify()
            root.update()
            user.GetAncestor.argtypes = [wintypes.HWND, wintypes.UINT]
            user.GetAncestor.restype = wintypes.HWND
            hwnd = user.GetAncestor(root.winfo_id(), 2)
            user.SetWindowPos.argtypes = [
                wintypes.HWND,
                wintypes.HWND,
                ctypes.c_int,
                ctypes.c_int,
                ctypes.c_int,
                ctypes.c_int,
                wintypes.UINT,
            ]
            check(
                hwnd and user.SetWindowPos(hwnd, None, d["x"] + 50, d["y"] + 50, 0, 0, 1),
                "window placement failed",
            )
            root.update()
            check(
                d["x"] <= root.winfo_rootx() < d["x"] + 3840
                and d["y"] <= root.winfo_rooty() < d["y"] + 2160,
                "not on 4K test screen",
            )
            root.attributes("-alpha", 1.0)
            root.lift()
            settle()
            click("高级配置", "00-advanced")
            click("引擎状态", "01-empty")
            strings.extend([("原生引擎作者", test.publisher), ("原生引擎作者", test.key)])
            answers.append(("原生引擎风险", True))
            click("信任引擎", "02-consent")
            paths.extend([("选择签名引擎清单", manifest), ("选择清单签名", signature)])
            click("安装引擎", "03-install")
            slots = engine.status()["installed"]
            check(len(slots) == 1, "expected exactly one test engine")
            slot = next(iter(slots))
            strings.append(("试启引擎", slot))
            answers.append(("原生引擎风险", False))
            click("试启引擎", "04-engine-cancel")
            check(
                not manager.status().get("binding") and not engine.status()["active"],
                "unconfirmed engine bound",
            )
            strings.append(("试启引擎", slot))
            answers.append(("原生引擎风险", True))
            click("试启引擎", "05-engine-bound")
            before = match(old, old, 1)
            snapshot = manager._state()
            paths.append(("选择已下载的官方离线目录", catalog))
            answers.append(("发现基础包新版", False))
            click("检查基础更新", "06-cancel")
            check(manager._state() == snapshot and match(old, old, 1) == before, "cancel changed state")
            paths.append(("选择已下载的官方离线目录", catalog))
            answers.append(("发现基础包新版", True))
            click("检查基础更新", "07-accept")
            check(match(old, new, 1) == before, "installation changed live binding")
            click("预演", "08-preview")
            check(
                app.candidate["plan"]["lock"]["packages"][BASE] == new and match(old, new, 1) == before,
                "wrong candidate",
            )
            click("应用配置", "09-apply")
            after = match(new, new, 2)
            check(after["branch"] != before["branch"], "branch not isolated")
            click("引擎状态", "10-new")
            answers.append(("回退基础包", True))
            click("基础回退", "11-rollback")
            check(match(old, old, 1) == before, "old engine not restored")
            click("引擎状态", "12-old")
            save(
                out / "PASS.json",
                dict(
                    host=digest(host),
                    old=before,
                    new=after,
                    rollback=before,
                    engine="disposable local signed PE health fixture",
                    dialogs="answered by driver",
                ),
            )
        finally:
            root.destroy()
    finally:
        test.doCleanups()


if __name__ == "__main__":
    p = arguments(__doc__, dual=True)
    p.add_argument("--catalog", type=Path)
    a = p.parse_args()
    out = fresh(a.out)
    try:
        run(a, out)
    except Exception:
        (out / "failure.txt").write_text(traceback.format_exc(), encoding="utf8")
        raise
    print("PASS", out)
