"""Wire catalogue for Android VirtualPadLayout v1 and the iOS pad.

Keep Android's existing standalone Java source set. Only marked blocks are
generated there; native artwork and platform-specific event handling stay local.
"""
import argparse
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
JAVA = ROOT / "game/ports/android/app/src/main/java/org/pal4/port"
IOS = ROOT / "launcher/ports/ios/pad_catalog.h"

# IDs and order are part of the existing Android picker and persisted JSON.
ACTIONS = (
    "space jump enter esc tab r c v m f1 f2 f3 f4 f5 f6 f7 f8 f9".split(),
    "up down left right a b x space enter esc r battle1 battle2 battle3 battle4 battle5 battle6 swap1 swap2 swap3 f8".split(),
    "up down left right 1 2 3 4 5 6 esc enter tab f1 f2 f3 f4 f5 f6 f7 f8".split(),
)

# icon ID -> (picker title, iOS symbol). Android draws its existing vector art.
ICONS = {
    "interact": ("对话与拾取", "bubble.left.and.bubble.right"),
    "talk": ("对话", "text.bubble"),
    "hand": ("拾取", "hand.point.up"),
    "combo": ("连击", "bolt.fill"),
    "up": ("向上", "arrow.up"),
    "down": ("向下", "arrow.down"),
    "left": ("向左", "arrow.left"),
    "right": ("向右", "arrow.right"),
    "jump": ("跳跃", "chevron.up.2"),
    "enter": ("回车", "return"),
    "back": ("返回", "arrow.uturn.backward"),
    "leader": ("切换领队", "person.2"),
    "rush": ("变速与重复", "forward.end"),
    "speed": ("加速", "forward.fill"),
    "repeat": ("重复", "repeat"),
    "field": ("迷宫技能", "sparkles"),
    "sign": ("路标", "signpost.right"),
    "map": ("地图", "map"),
    "compass": ("罗盘", "location.north.circle"),
    "portrait": ("状态", "person.crop.circle"),
    "pouch": ("物品", "bag"),
    "armor": ("装备", "tshirt"),
    "lotus": ("仙术", "leaf"),
    "forge": ("铸造", "hammer"),
    "quest": ("任务", "list.bullet.rectangle"),
    "save": ("存读档", "tray.and.arrow.down"),
    "camera": ("截图", "camera"),
    "help": ("帮助", "questionmark.circle"),
    "yes": ("确认", "checkmark"),
    "no": ("取消", "xmark"),
    "sword": ("普攻", "scope"),
    "attack": ("剑与星芒", "wand.and.stars"),
    "potion": ("战斗物品", "cross.case"),
    "flame": ("特技", "flame"),
    "guard": ("防御", "shield"),
    "flee": ("逃跑", "rectangle.portrait.and.arrow.right"),
    **{f"page{i}": (f"数字 {i}", f"{i}.circle") for i in range(1, 7)},
    **{f"swap{i}": (f"换人 {i}", f"{i}.square") for i in range(1, 4)},
}

# action -> (button label, default icon ID). Some bindings change by mode.
BINDINGS = {
    "space": ("交互", "interact"), "jump": ("跳跃", "jump"), "enter": ("确认", "enter"),
    "esc": ("取消", "back"), "tab": ("切换", "leader"), "r": ("变速", "rush"),
    "c": ("迷宫技能", "field"), "v": ("路标", "sign"), "m": ("小地图", "map"),
    "up": ("上", "up"), "down": ("下", "down"), "left": ("左", "left"), "right": ("右", "right"),
    "a": ("确认", "yes"), "b": ("取消", "no"), "x": ("普攻", "sword"),
    "f1": ("状态", "portrait"), "f2": ("物品", "pouch"), "f3": ("装备", "armor"),
    "f4": ("仙术", "lotus"), "f5": ("锻冶", "forge"), "f6": ("任务", "quest"),
    "f7": ("存读", "save"), "f8": ("截图", "camera"), "f9": ("帮助", "help"),
    "battle1": ("攻击", "attack"), "battle2": ("物品", "potion"), "battle3": ("仙术", "lotus"),
    "battle4": ("特技", "flame"), "battle5": ("防御", "guard"), "battle6": ("逃跑", "flee"),
    **{str(i): (str(i), f"page{i}") for i in range(1, 7)},
    **{f"swap{i}": (f"换人{i}", f"swap{i}") for i in range(1, 4)},
}
OVERRIDES = {
    (1, "esc"): ("队伍", "back"), (1, "tab"): ("换队长", "leader"),
    (2, "space"): ("连击", "combo"), (2, "r"): ("重复", "rush"),
}

# InteractionHint 1..5 temporarily override the exploration Space contact.
HINTS = (("对话", "talk"), ("采集", "hand"), ("操作", "forge"), ("攀爬", "jump"), ("存档", "save"))


def binding(mode, action):
    return OVERRIDES.get((mode, action), BINDINGS[action])


def validate():
    if len(ACTIONS) != 3 or any(len(set(row)) != len(row) or len(row) > 64 for row in ACTIONS):
        raise ValueError("Expected three pages with unique actions")
    if set(BINDINGS) != set().union(*ACTIONS):
        raise ValueError("Missing or unused virtual pad bindings")
    for mode, action in OVERRIDES:
        if mode not in (1, 2, 3) or action not in ACTIONS[mode - 1]:
            raise ValueError(f"Invalid mode override: {mode}, {action}")
    for label, icon in (*BINDINGS.values(), *OVERRIDES.values(), *HINTS):
        if not label or icon not in ICONS or not all(ICONS[icon]):
            raise ValueError(f"Invalid virtual pad label or icon: {label}, {icon}")


def quote(text):
    return json.dumps(text, ensure_ascii=False)


def java_blocks():
    def table(key, groups):
        lines = [f"    private static final String[][] {key} = {{", "        {},"]
        lines.extend("        {" + ",".join(map(quote, row)) + "}," for row in groups)
        return lines + ["    };"]

    labels = [[binding(mode, a)[0] for a in row] for mode, row in enumerate(ACTIONS, 1)]
    actions = table("ACTIONS", ACTIONS) + table("LABELS", labels)
    actions += ["    private static String addedIcon(int mode, String action) {"]
    for (mode, action), (_, icon) in OVERRIDES.items():
        if BINDINGS[action][1] != icon:
            actions.append(f"        if (mode == {mode} && {quote(action)}.equals(action)) return {quote(icon)};")
    actions += ["        return VirtualPadIcons.defaultIcon(action);", "    }"]
    hints = []
    for key, index, fallback in (("interactionLabel(int hint)", 0, quote(binding(1, "space")[0])),
                                 ("interactionIcon(int hint, String idle)", 1, "idle")):
        hints += [f"    static String {key} {{", "        switch (hint) {"]
        hints += [f"            case {i}: return {quote(item[index])};" for i, item in enumerate(HINTS, 1)]
        hints += [f"            default: return {fallback};", "        }", "    }"]
    titles = [f"        TITLES.put({quote(key)}, {quote(title)});" for key, (title, _) in ICONS.items()]
    defaults = [f"            case {quote(key)}: return {quote(icon)};" for key, (_, icon) in BINDINGS.items()]
    return {"VirtualPadLayout.java": {"actions": actions, "hints": hints},
            "VirtualPadIcons.java": {"titles": titles, "defaults": defaults}}


def ios_catalog():
    def array(items):
        return "@[" + ", ".join("@" + quote(item) for item in items) + "]"

    lines = ["// Generated by launcher/ui/pad_spec.py. Do not edit.", "#pragma once",
             "#import <Foundation/Foundation.h>", "", "namespace pal4::ios::pad {",
             "inline NSArray<NSString *> *Actions(int mode) {", "    static NSArray *groups = @[@[],"]
    lines.extend("        " + array(row) + "," for row in ACTIONS)
    lines += ["    ];", "    return groups[mode];", "}", "", "inline NSDictionary *Icons() {",
              "    static NSDictionary *icons = @{"]
    lines.extend(f"        @{quote(key)}: {array(pair)}," for key, pair in ICONS.items())
    lines += ["    };", "    return icons;", "}", "",
              "inline NSArray<NSString *> *Binding(int mode, NSString *action, int hint = 0) {",
              "    static NSArray *hints = @["]
    lines.extend("        " + array(pair) + "," for pair in HINTS)
    lines += ["    ];", '    if (mode == 1 && [action isEqual:@"space"] && hint > 0 && hint <= (int)hints.count)',
              "        return hints[hint-1];", "    static NSArray *groups = @[@{},"]
    for mode, row in enumerate(ACTIONS, 1):
        lines.append("        @{")
        lines.extend(f"            @{quote(a)}: {array(binding(mode, a))}," for a in row)
        lines.append("        },")
    lines += ["    ];", "    return groups[mode][action];", "}", "} // namespace pal4::ios::pad"]
    return "\n".join(lines) + "\n"


def replace_blocks(source, blocks):
    for key, lines in blocks.items():
        begin = f"// BEGIN generated by launcher/ui/pad_spec.py: {key}\n"
        end = f"// END generated: {key}"
        if source.count(begin) != 1 or source.count(end) != 1 or source.index(begin) >= source.index(end):
            raise ValueError(f"Missing or duplicated pad markers: {key}")
        start = source.index(begin) + len(begin)
        stop = source.rindex("\n", start - 1, source.index(end)) + 1
        source = source[:start] + "\n".join(lines) + "\n" + source[stop:]
    return source


def generate(check: bool = False) -> bool:
    validate()
    outputs = {IOS: ios_catalog()}
    # Standalone launcher checkouts intentionally omit the game source tree.
    if (ROOT / "game").is_dir():
        for name, blocks in java_blocks().items():
            file = JAVA / name
            outputs[file] = replace_blocks(file.read_text(encoding="utf8"), blocks)
    clean = True
    for file, content in outputs.items():
        if file.is_file() and file.read_text(encoding="utf8") == content:
            continue
        if check:
            print(f"Outdated: {file}. Run python launcher/ui/pad_spec.py")
            clean = False
        else:
            file.write_bytes(content.encode("utf8"))
    return clean


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true")
    raise SystemExit(0 if generate(parser.parse_args().check) else 1)
