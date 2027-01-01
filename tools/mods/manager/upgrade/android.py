"""GUI-only private Android update then rollback. Run AFTER the operator's same-signer APK upgrade."""

import json
import re
import time
import xml.etree.ElementTree as ET
import zipfile
from pathlib import Path

from baseline import (
    BASE,
    PKG,
    Lab,
    arguments,
    attest,
    check,
    fresh,
    read,
    save,
    sealed_apk,
    versions,
)


def preserve(before, current):
    for k in ("signer", "profile", "others", "saves", "live"):
        check(before[k] == current[k], k + " changed")
    for k in ("serial", "avd", "package", "marker"):
        check(before["identity"][k] == current["identity"][k], k + " changed")


def bounds(n):
    match = re.fullmatch(r"\[(\d+),(\d+)\]\[(\d+),(\d+)\]", n.get("bounds", ""))
    check(match, "no bounds")
    left, top, right, bottom = map(int, match.groups())
    check(0 <= left < right <= 10000 and 0 <= top < bottom <= 10000, "clipped/empty node")
    return left, top, right, bottom


class UI:
    def __init__(self, lab, out):
        self.lab = lab
        self.out = out
        self.number = 0

    def active(self):
        active = self.lab.run("shell", "dumpsys", "activity", "activities")
        check(
            any(
                PKG in line and "AndroidLauncherActivity" in line
                for line in active.splitlines()
                if "mResumedActivity" in line or "topResumedActivity" in line
            ),
            "expected isolated launcher foreground",
        )

    def dump(self):
        self.active()
        text = self.lab.run("exec-out", "uiautomator", "dump", "/dev/tty")
        i = text.find("<?xml")
        j = text.rfind("</hierarchy>")
        if i < 0 or j < i:
            return None
        self.latest = text[i : j + 12]
        root = ET.fromstring(self.latest)
        nodes = [e for e in root.iter("node") if e.get("package") == PKG]
        check(not any(e.get("text") == "操作未完成" for e in nodes), "launcher reported operation failed")
        return nodes

    def shot(self, label):
        self.active()
        name = f"{self.number:03d}-{label}"
        self.number += 1
        (self.out / (name + ".xml")).write_text(self.latest, encoding="utf8")
        png = self.lab.run("exec-out", "screencap", "-p", raw=True)
        check(png.startswith(b"\x89PNG"), "screenshot failed")
        (self.out / (name + ".png")).write_bytes(png)

    def locate(
        self, text, *, scroll=None, click=False, contains=False, desc=False, label=None, timeout=130
    ):
        end = time.monotonic() + timeout
        seen = set()
        while time.monotonic() < end:
            nodes = self.dump()
            if not nodes:
                time.sleep(0.3)
                continue

            def match(n):
                v = n.get("content-desc" if desc else "text", "")
                if click and (
                    n.get("enabled") != "true" or (text != BASE and n.get("clickable") != "true")
                ):
                    return False
                return text in v if contains else text == v

            matches = [n for n in nodes if match(n)]
            check(not click or len(matches) <= 1, "ambiguous tap target " + text)
            if matches:
                n = matches[0]
                if label:
                    self.shot(label)
                if click:
                    left, top, right, bottom = bounds(n)
                    if bottom - top < 10 and scroll:
                        views = [
                            n
                            for n in nodes
                            if n.get("class") == "android.widget." + scroll
                            and n.get("scrollable") == "true"
                        ]
                        check(len(views) == 1, "cannot bring clipped control into view")
                        lx, ty, rx, by = bounds(views[0])
                        x = lx + (rx - lx) // 3
                        self.active()
                        y = (ty + by) // 2
                        self.lab.run(
                            "shell",
                            "input",
                            "swipe",
                            str(x),
                            str(y),
                            str(x),
                            str(y + ((by - ty) // 4 if top < y else -(by - ty) // 4)),
                            "480",
                        )
                        time.sleep(0.5)
                        continue
                    check(bottom - top >= 8, "target too small")
                    self.active()
                    self.lab.run(
                        "shell", "input", "tap", str((left + right) // 2), str((top + bottom) // 2)
                    )
                    time.sleep(0.55)
                return
            if scroll:
                views = [
                    n
                    for n in nodes
                    if n.get("class") == "android.widget." + scroll and n.get("scrollable") == "true"
                ]
                if len(views) == 1:
                    stamp = tuple((n.get("text"), n.get("bounds")) for n in nodes)
                    check(stamp not in seen and len(seen) < 60, "not reachable by scrolling: " + text)
                    seen.add(stamp)
                    left, top, right, bottom = bounds(views[0])
                    x = left + (right - left) // 3
                    self.active()
                    self.lab.run(
                        "shell",
                        "input",
                        "swipe",
                        str(x),
                        str(top + int((bottom - top) * 0.78)),
                        str(x),
                        str(top + int((bottom - top) * 0.26)),
                        "490",
                    )
                    time.sleep(0.45)
                    continue
            time.sleep(0.45)
        raise RuntimeError("missing UI control " + text)

    def tap(self, text, **kw):
        self.locate(text, click=True, **kw)

    def detail(self):
        self.locate("来源诊断")
        self.tap(BASE, scroll="ListView", label="installed-list")
        self.locate("包详情")

    def confirmation(self, accept, src, dst):
        self.tap("预览基础包升级", scroll="ScrollView", label="update-control")
        self.locate("当前 " + src["version"] + " → " + dst["version"], contains=True, label="versions")
        self.tap("确认" if accept else "取消")


def run(a, out):
    old = read(a.before)
    src, dst = versions(a)
    attest(old, src)
    check(
        read(a.new / "trust.json")[BASE] == old["signer"] == read(a.old / "trust.json")[BASE],
        "different pinned signer",
    )
    with zipfile.ZipFile(sealed_apk(a)) as z:
        catalog = json.loads(z.read("assets/mods/index.json"))
        candidates = [e for e in catalog["packages"] if e["id"] == BASE]
        check(
            len(candidates) == 1
            and candidates[0]["key"] == old["signer"]
            and candidates[0]["sha256"] == dst["digest"]
            and candidates[0]["version"] == dst["version"]
            and candidates[0]["system"],
            "wrong embedded target",
        )
    lab = Lab(a)
    check(lab.identity["apk"] != old["identity"]["apk"], "not upgraded")

    def snapshot(label, version, unchanged=False):
        row = lab.snapshot()
        save(out / (label + ".json"), row)
        preserve(old, row)
        attest(row, version)
        if unchanged:
            check(row["repoHash"] == old["repoHash"], "premature state change")
        return row

    snapshot("before-launch", src, True)
    ui = UI(lab, out)
    try:
        lab.run("shell", "am", "start", "-W", "-n", PKG + "/org.pal4.port.AndroidLauncherActivity")
        ui.tap("MOD 管理", label="launcher")
        ui.tap("来源诊断")
        ui.tap("选择、验证或回退引擎", label="engine-entry")
        ui.locate("引擎 · ", contains=True)
        ui.locate("使用内置引擎")
        ui.locate("从本地 APK 更新当前应用", label="engine-options")
        ui.tap("取消")
        ui.tap("已安装")
        ui.detail()
        ui.locate("发现新版内置基础包", scroll="ScrollView", label="notice")
        ui.confirmation(False, src, dst)
        ui.locate("包详情")
        snapshot("cancelled", src, True)
        ui.confirmation(True, src, dst)
        ui.locate("确认安装")
        ui.locate(dst["version"], contains=True, label="verified-candidate")
        ui.locate("个包已验签", contains=True, scroll="ScrollView", label="verified-review")
        snapshot("preview", src, True)
        ui.tap("确认安装", scroll="ScrollView", label="install-control")
        ui.locate("包详情")
        ui.locate("回退至 " + src["version"], scroll="ScrollView", label="new-version")
        current = snapshot("upgraded", dst)
        check(
            current["base"]["previous"]["sha256"] == src["digest"]
            and current["generation"] != old["generation"],
            "previous package was not retained",
        )
        providers = read(a.new / "profile.lock")["providers"]
        check(
            all(current["lock"]["providers"].get(k) == v for k, v in providers.items()),
            "unexpected official provider override",
        )
        ui.tap("回退至 " + src["version"])
        ui.locate("回退版本？", label="rollback-confirmation")
        ui.tap("确认")
        ui.locate("包详情")
        ui.locate("发现新版内置基础包", scroll="ScrollView", label="restored")
        restored = snapshot("restored", src)
        check(
            restored["lock"] == old["lock"] and restored["generation"] != current["generation"],
            "rollback lock/generation",
        )
        save(
            out / "PASS.json",
            dict(
                gui=True,
                engine="menu visible, cancelled only",
                restored=True,
                note="No preexisting numbered root save observed; save migration untested"
                if not old["saves"]
                else "Only preexisting file digests compared, not loadability",
                saves=len(restored["saves"]),
                saveData=any(k.lower().endswith(".dat") for k in restored["saves"]),
            ),
        )
    except Exception as err:
        save(out / "failure.json", dict(error=str(err)))
        if hasattr(ui, "latest"):
            (out / "last.xml").write_text(ui.latest, encoding="utf8")
        try:
            save(out / "last.json", lab.snapshot())
        except Exception:
            pass
        raise


if __name__ == "__main__":
    p = arguments(__doc__, android=True, dual=True)
    p.add_argument("--before", type=Path, required=True)
    a = p.parse_args()
    out = fresh(a.out)
    run(a, out)
    print("PASS", out)
