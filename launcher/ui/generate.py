"""Compile the single launcher screen specification for native hosts (no runtime JSON or assets)."""
from pathlib import Path
import argparse
import json
import math
import re

ROOT = Path(__file__).resolve().parents[1]
SPEC = ROOT / "ui/home.json"
I18N_DIR = ROOT / "i18n"
LOCALES = ("zh-CN", "zh-TW", "en-US", "ja-JP", "it-IT")
LOCALE_ENUMS = ("ZhCn", "ZhTw", "EnUs", "JaJp", "ItIt")
LOCALE_NAMES = ("简体中文", "繁體中文", "English", "日本語", "Italiano")
NATIVE = ROOT / "ui/home.h"
NATIVE_I18N = ROOT / "ui/i18n_generated.h"
ANDROID = ROOT / "ports/android/java/org/pal4/port/LauncherUi.java"
ANDROID_I18N = ROOT / "ports/android/java/org/pal4/port/LauncherI18n.java"
LINUX = ROOT / "ports/linux/home_ui.py"
LINUX_I18N = ROOT / "ports/linux/launcher_i18n.py"
PLACEHOLDER_RE = re.compile(r"\{[0-9]+\}|%[sdif]")


def quote(value):
    return json.dumps(value, ensure_ascii=False)


def upper(key):
    return re.sub("([A-Z])", r"_\1", key).upper()


def credits():
    readme = (ROOT.parent / "README.md").read_text(encoding="utf8")
    block = readme.split("## 鸣谢\n", 1)[1].split("\n## ", 1)[0]
    special = re.findall(r"^- \*\*(.+?)\*\*.*?：([^：]+?)。$", block, re.M)
    testers = re.findall(r"^\| ([^|]+?) \| [0-9]+ \|$", block, re.M)
    if not special or not testers:
        raise ValueError("Expected special thanks and tester names in README.md")
    return "\n".join(name + "：" + role for name, role in special) + "\n测试与反馈：" + "、".join(testers)


def about_text(spec, contributors):
    people = "\n".join(
        f'{person["role"]}：{person["name"]}  {person["url"]}'
        for person in contributors
    )
    return (f'{spec["title"]} · OpenPAL4\n非官方开源项目 · GPL-3.0-or-later\n'
            '程序免费，不含原版游戏资源，请勿购买倒卖版本。\n'
            f'GitHub  {spec["github"]}\nGitee  {spec["gitee"]}\n'
            f'支持 QQ 群：{spec["qq"]}\n{spec["portInvite"]}\n\n'
            f'主要贡献者\n{people}\n\n特别鸣谢\n{spec["thanks"]}\n'
            f'{spec["licenseNote"]}\n完整清单见项目仓库 docs/THIRD_PARTY_NOTICES.md。')


def emit_contributors(java, contributors):
    java.append("    private static final String[][] CONTRIBUTORS = {")
    java.extend("        {" + ", ".join(quote(person[key]) for key in ("role", "name", "url")) + "},"
                for person in contributors)
    java.append("    };")
    java.append("""    static int contributorCount() { return CONTRIBUTORS.length; }
    static String contributorRole(int i) { return i >= 0 && i < CONTRIBUTORS.length ? CONTRIBUTORS[i][0] : ""; }
    static String contributorName(int i) { return i >= 0 && i < CONTRIBUTORS.length ? CONTRIBUTORS[i][1] : ""; }
    static String contributorUrl(int i) { return i >= 0 && i < CONTRIBUTORS.length ? CONTRIBUTORS[i][2] : ""; }""")


def emit_themes(cpp, java, py, colors, labels):
    """Keep the preference (0=system, 1=light, 2=dark) separate from the resolved colors."""
    fields = list(colors["dark"])
    if set(colors) != {"dark", "light"} or set(fields) != set(colors["light"]) or len(labels) != 3:
        raise ValueError("Expected matching dark and light palettes and three theme labels")
    names = ", ".join(map(quote, labels))
    cpp.append("struct Palette { unsigned " + ", ".join(fields) + "; };")
    java.append("    static final class Palette {")
    py += ["from typing import NamedTuple", "", "class Palette(NamedTuple):"]
    for key in fields:
        java.append(f"        final int {upper(key)};")
        py.append(f"    {upper(key)}: str")
    java.append("        private Palette(" + ", ".join("int " + k for k in fields) + ") {")
    java.extend(f"            {upper(k)} = {k};" for k in fields)
    java += ["        }", "    }"]
    for theme in ("dark", "light"):
        values = [colors[theme][k] for k in fields]
        if not all(re.fullmatch("[0-9a-fA-F]{6}", rgb) for rgb in values):
            raise ValueError(f"Invalid RGB triplet in {theme} palette")
        cpp.append(f"inline constexpr Palette {theme}Palette{{" + ", ".join("0x" + v for v in values) + "};")
        java.append(f"    private static final Palette {theme.upper()} = new Palette(" +
                    ", ".join("0xff" + v for v in values) + ");")
        py.append(f"_{theme.upper()} = Palette(" + ", ".join(quote("#" + v) for v in values) + ")")
    cpp += ["inline constexpr const char *themeLabels[] = {" + names + "};", """
inline constexpr int themeMode(int mode) { return mode == 1 || mode == 2 ? mode : 0; }
inline constexpr int nextTheme(int mode) { return (themeMode(mode) + 1) % 3; }
inline constexpr const char *themeLabel(int mode) { return themeLabels[themeMode(mode)]; }
inline constexpr const Palette &palette(int mode, bool systemLight) {
    return (themeMode(mode) == 0 ? systemLight : mode == 1) ? lightPalette : darkPalette;
}"""]
    java += ["    private static final String[] THEME_LABELS = {" + names + "};", """
    static int themeMode(int mode) { return mode == 1 || mode == 2 ? mode : 0; }
    static int nextTheme(int mode) { return (themeMode(mode) + 1) % 3; }
    static String themeLabel(int mode) { return THEME_LABELS[themeMode(mode)]; }
    static Palette palette(int mode, boolean systemLight) {
        return (themeMode(mode) == 0 ? systemLight : mode == 1) ? LIGHT : DARK;
    }"""]
    py += ["_THEME_LABELS = (" + names + ")", """
def theme_mode(mode):
    return mode if type(mode) is int and mode in (1, 2) else 0

def next_theme(mode):
    return (theme_mode(mode) + 1) % 3

def theme_label(mode):
    return _THEME_LABELS[theme_mode(mode)]

def palette(mode, system_light):
    light = system_light if theme_mode(mode) == 0 else mode == 1
    return _LIGHT if light else _DARK
"""]


def theme_icons():
    """Closed contours in a 24-unit square, not dependent on a symbol font."""
    def arc(cx, cy, r, start, sweep, steps):
        angles = (start + sweep * i / steps for i in range(steps + 1))
        return [(cx + r * math.cos(a), cy + r * math.sin(a)) for a in angles]

    # Eight short rays with round ends.
    sun = [arc(12, 12, 5.65, 0, math.tau, 40)[:-1]]
    for i in range(8):
        a = math.tau * i / 8
        ray = []
        for distance, direction in [(10.3, -1), (8.35, 1)]:
            ray += arc(12 + distance * math.cos(a), 12 + distance * math.sin(a),
                       1, a + direction * math.pi / 2, math.pi, 6)
        sun.append(ray)

    # Join the two arcs at the circle intersections so the crescent has a
    # transparent cutout, even over pressed or highlighted backgrounds.
    r, inset, offset = 9.9, 9.55, 6.8
    a = -math.pi / 4
    outer = math.acos((r*r + offset*offset - inset*inset) / (2*r*offset))
    inner = math.acos((inset*inset + offset*offset - r*r) / (2*inset*offset))
    x, y = 12.5, 11.5
    moon = arc(x, y, r, a + outer, math.tau - 2 * outer, 36)
    moon += arc(x + offset*math.cos(a), y + offset*math.sin(a),
                inset, a + math.pi + inner, -2 * inner, 24)[1:-1]
    return {"sun": sun, "moon": [moon]}


def emit_icons(cpp, java, py):
    # Flat xy pairs with a (-1, -1) pen lift between contours.
    for name, contours in theme_icons().items():
        points = []
        for contour in contours:
            if points:
                points.extend(("-1.0", "-1.0"))
            points.extend(f"{v:.3f}" for point in contour for v in point)
        for lines, prefix, suffix, unit in [
            (cpp, f"inline constexpr float {name}Icon[] = {{", "};", "f"),
            (java, f"    private static final float[] {name.upper()} = {{", "    };", "f"),
            (py, f"_{name.upper()} = (", ")", ""),
        ]:
            lines.append(prefix)
            for i in range(0, len(points), 10):
                lines.append("        " + ", ".join(v + unit for v in points[i:i+10]) + ",")
            lines.append(suffix)
    cpp.append("""inline constexpr std::span<const float> themeIcon(int mode) {
    if (mode == 1) return sunIcon;
    if (mode == 2) return moonIcon;
    return {};
}""")
    java.append("""    private static final float[] NO_ICON = {};
    static float[] themeIcon(int mode) {
        return mode == 1 ? SUN : mode == 2 ? MOON : NO_ICON;
    }""")
    py.append("""def theme_icon(mode):
    return ((), _SUN, _MOON)[theme_mode(mode)]
""")


def generate():
    spec = json.loads(SPEC.read_text(encoding="utf8"))
    colors, layout = spec.pop("colors"), spec.pop("layout")
    themes = spec.pop("themeLabels")
    cards, desktop, footer = spec.pop("cards"), spec.pop("desktopData"), spec.pop("footer")
    period = spec.pop("pulseMs")
    contributors = spec.pop("contributors")
    if not contributors or any(set(person) != {"role", "name", "url"} for person in contributors):
        raise ValueError("Each contributor must define role, name, and url")
    if any(not re.fullmatch(r"https://space\.bilibili\.com/[0-9]+", person["url"]) for person in contributors):
        raise ValueError("Invalid Bilibili profile")
    spec["thanks"] = credits() + "\n感谢开源社区及所有参与测试的玩家。"
    spec["about"] = about_text(spec, contributors)
    header = "Generated by launcher/ui/generate.py from home.json + README.md. Do not edit."
    cpp = ["// " + header, "#pragma once", "#include <span>", "namespace pal4::launcher::ui {"]
    java = ["// " + header, "package org.pal4.port;", "final class LauncherUi {", "    private LauncherUi() {}"]
    py = ["# " + header]
    emit_themes(cpp, java, py, colors, themes)
    emit_icons(cpp, java, py)
    for key, value in spec.items():
        cpp.append(f"inline constexpr char {key}[] = {quote(value)};")
        java.append(f"    static final String {upper(key)} = {quote(value)};")
        py.append(f"{upper(key)} = {quote(value)}")
    emit_contributors(java, contributors)
    py.append(f"PULSE_MS = {period}")
    java.append(f"    static final int PULSE_MS = {period};")
    cpp.append(f"inline constexpr unsigned pulseMs = {period};")
    for kind, i in [("Title", 0), ("Hint", 1)]:
        values = [row[0] if i == 0 else quote(row[1]) for row in cards]
        alt = desktop[0] if i == 0 else quote(desktop[1])
        cpp += [f"inline constexpr const char *card{kind}Values[] = {{" + ", ".join(values) + "};",
                f"inline constexpr const char *card{kind}(int i, bool desktop = false) {{",
                f'    return i == 2 && desktop ? {alt} : i >= 0 && i < 4 ? card{kind}Values[i] : "";', "}"]
        java += [f"    private static final String[] CARD_{kind.upper()}S = {{" +
                 ", ".join([upper(x) if i == 0 else x for x in values]) + "};",
                 f"    static String card{kind}(int i) {{ return CARD_{kind.upper()}S[i]; }}"]
        values[2] = alt
        py.append(f'CARD_{kind.upper()}S = (' + ", ".join(upper(x) if i == 0 else x for x in values) + ")")
    labels = ", ".join(map(upper, footer))
    java += ["    private static final String[] FOOTER = {" + labels + "};",
             "    static String footer(int i) { return FOOTER[i]; }"]
    py.append("FOOTER = (" + labels + ")")
    cpp += ["inline constexpr const char *footerLabels[] = {" + ", ".join(footer) + "};",
            "struct Rect { int x, y, w, h; };"]
    for key, val in layout.items():
        name = key + "Base" if key in ("card", "footer") else key
        if type(val) is int:
            cpp.append(f"inline constexpr int {name} = {val};")
            java.append(f"    static final int {upper(name)} = {val};")
        else:
            cpp.append(f"inline constexpr Rect {name}{{" + ", ".join(map(str, val)) + "};")
            java.append(f"    static final int[] {upper(name)} = {{" + ", ".join(map(str, val)) + "};")
        py.append(f"{upper(name)} = {val}")
    cpp += ["""inline constexpr Rect card(int i) {
    Rect r = cardBase;
    r.x += (i % 2) * (r.w + columnGap);
    r.y += (i / 2) * (r.h + rowGap);
    return r;
}
inline constexpr Rect footer(int i) {
    Rect r = footerBase;
    r.x += i * (r.w + footerGap);
    return r;
}
inline constexpr unsigned pulse(unsigned long long elapsedMs) {
    const unsigned t = elapsedMs % pulseMs;
    const unsigned x = (t < pulseMs / 2 ? t : pulseMs - t) * 255 / (pulseMs / 2);
    return x * x * (765 - 2 * x) / (255 * 255);
}
inline constexpr unsigned warningFill(const Palette &p, unsigned long long elapsedMs) {
    const unsigned t = pulse(elapsedMs);
    unsigned rgb = 0;
    for (unsigned shift = 0; shift < 24; shift += 8) {
        const unsigned from = (p.warningPanel >> shift) & 255;
        const unsigned to = (p.warningPulse >> shift) & 255;
        rgb |= ((from * (255 - t) + to * t) / 255) << shift;
    }
    return rgb;
}
} // namespace pal4::launcher::ui"""]
    java.append("}")
    return {file: "\n".join(lines) + "\n" for file, lines in [(NATIVE, cpp), (ANDROID, java), (LINUX, py)]}


def load_i18n_catalog():
    """Load and validate all 5 locale JSONs under launcher/i18n/."""
    tables = {}
    for loc in LOCALES:
        path = I18N_DIR / f"{loc}.json"
        if not path.is_file():
            raise ValueError(f"Missing launcher locale file: {path}")
        data = json.loads(path.read_text(encoding="utf8"))
        if not isinstance(data, dict) or not all(isinstance(k, str) and isinstance(v, str) for k, v in data.items()):
            raise ValueError(f"Invalid flat key-value JSON: {path}")
        tables[loc] = data
    base_keys = sorted(tables[LOCALES[0]].keys())
    base_set = set(base_keys)
    for loc in LOCALES[1:]:
        cur_set = set(tables[loc].keys())
        if cur_set != base_set:
            missing = sorted(base_set - cur_set)[:5]
            extra = sorted(cur_set - base_set)[:5]
            raise ValueError(f"Locale {loc} key mismatch: missing={missing}, extra={extra}")
    for key in base_keys:
        base_val = tables[LOCALES[0]][key]
        if not base_val:
            raise ValueError(f"Empty source value for key: {key}")
        base_ph = sorted(PLACEHOLDER_RE.findall(base_val))
        for loc in LOCALES[1:]:
            val = tables[loc][key]
            if not val:
                raise ValueError(f"Empty {loc} value for key: {key}")
            cur_ph = sorted(PLACEHOLDER_RE.findall(val))
            if cur_ph != base_ph:
                raise ValueError(f"Placeholder mismatch for {key} ({loc}): {base_ph} vs {cur_ph}")
    return base_keys, tables


def generate_i18n():
    keys, tables = load_i18n_catalog()
    spec = json.loads(SPEC.read_text(encoding="utf8"))
    thanks = credits().splitlines()
    # Names, profile links and tester attribution stay with the original credits.
    special = dict(line.split("：", 1) for line in thanks[:-1])
    about = []
    localized_thanks = []
    for loc in LOCALES:
        t = tables[loc]
        lines = [t["home.title"] + " · OpenPAL4", t["home.about_line_project"],
                 t["home.about_line_free"], "GitHub  " + spec["github"], "Gitee  " + spec["gitee"],
                 t["home.about_qq"].replace("{0}", spec["qq"]), t["home.port_invite"], "",
                 t["home.about_contributors"]]
        for person in spec["contributors"]:
            role = next(k for k in keys if k.startswith("home.contributor_role.")
                        and tables["zh-CN"][k] == person["role"])
            lines.append(f'{t[role]}: {person["name"]}  {person["url"]}')
        lines.extend(["", t["home.about_special_thanks"]])
        for name, detail in special.items():
            key = next((k for k in keys if k.startswith("home.thanks_") and tables["zh-CN"][k] == detail), None)
            lines.append(f'{name}: {t[key] if key else detail}')
        lines.extend([t["home.about_testers"] + thanks[-1].split("：", 1)[1],
                      t["home.about_community_thanks"], t["home.license_note"], t["home.about_notices"]])
        about.append("\n".join(lines))
        localized_thanks.append("\n".join(lines[lines.index(t["home.about_special_thanks"]) + 1:-2]))
    header = "Generated by launcher/ui/generate.py from launcher/i18n/*.json. Do not edit."
    zh_table = tables["zh-CN"]
    # Build sorted reverse index from unique zh-CN values to keys (first match wins deterministically)
    zh_to_key = {}
    for k in keys:
        zv = zh_table[k]
        if zv not in zh_to_key:
            zh_to_key[zv] = k
    rev_items = sorted(zh_to_key.items(), key=lambda kv: kv[0])

    # C++ header (standard library only, game-independent)
    cpp = [
        "// " + header,
        "#pragma once",
        "#include <array>",
        "#include <atomic>",
        "#include <cstddef>",
        "#include <initializer_list>",
        "#include <string>",
        "#include <string_view>",
        "",
        "namespace pal4::launcher::i18n {",
        "",
        "enum class Locale : int { ZhCn = 0, ZhTw = 1, EnUs = 2, JaJp = 3, ItIt = 4 };",
        "inline constexpr int kLocaleCount = 5;",
        "inline constexpr std::array<std::string_view, kLocaleCount> kLocaleCodes{"
        + ", ".join(quote(loc) for loc in LOCALES) + "};",
        "inline constexpr std::array<std::string_view, kLocaleCount> kLocaleNames{"
        + ", ".join(quote(name) for name in LOCALE_NAMES) + "};",
        "",
        "struct Entry { std::string_view key; std::array<std::string_view, kLocaleCount> text; };",
        "struct ReverseEntry { std::string_view zh; std::string_view key; };",
        "",
        "inline constexpr std::array<Entry, " + str(len(keys)) + "> kEntries{{",
    ]
    for k in keys:
        vals = ", ".join(quote(tables[loc][k]) for loc in LOCALES)
        cpp.append(f"    {{{quote(k)}, {{{vals}}}}},")
    cpp.append("}};")
    cpp.append("")
    cpp.append("inline constexpr std::array<ReverseEntry, " + str(len(rev_items)) + "> kZhToKey{{")
    for zv, k in rev_items:
        cpp.append(f"    {{{quote(zv)}, {quote(k)}}},")
    cpp.append("}};")
    cpp.append("""
inline std::atomic<int> &ActiveSlot() noexcept {
    static std::atomic<int> slot{0};
    return slot;
}
inline Locale ActiveLocale() noexcept {
    const int v = ActiveSlot().load(std::memory_order_relaxed);
    return (v >= 0 && v < kLocaleCount) ? static_cast<Locale>(v) : Locale::ZhCn;
}
inline void SetActiveLocale(Locale locale) noexcept {
    const int v = static_cast<int>(locale);
    ActiveSlot().store((v >= 0 && v < kLocaleCount) ? v : 0, std::memory_order_relaxed);
}
inline constexpr int LocaleIndex(Locale locale) noexcept {
    const int v = static_cast<int>(locale);
    return (v >= 0 && v < kLocaleCount) ? v : 0;
}
inline constexpr std::string_view LocaleCode(Locale locale) noexcept { return kLocaleCodes[LocaleIndex(locale)]; }
inline constexpr std::string_view LocaleName(Locale locale) noexcept { return kLocaleNames[LocaleIndex(locale)]; }
inline constexpr Locale NextLocale(Locale locale) noexcept {
    return static_cast<Locale>((LocaleIndex(locale) + 1) % kLocaleCount);
}
inline constexpr Locale ParseLocale(std::string_view code) noexcept {
    if (code.empty()) return Locale::ZhCn;
    auto starts = [&](std::string_view prefix) {
        if (code.size() < prefix.size()) return false;
        for (std::size_t i = 0; i < prefix.size(); ++i) {
            char a = code[i], b = prefix[i];
            if (a == '_') a = '-';
            if (b == '_') b = '-';
            if (a >= 'A' && a <= 'Z') a = char(a + 32);
            if (b >= 'A' && b <= 'Z') b = char(b + 32);
            if (a != b) return false;
        }
        return true;
    };
    if (starts("zh-tw") || starts("zh-hant") || starts("zh-hk") || starts("zh-mo")) return Locale::ZhTw;
    if (starts("en")) return Locale::EnUs;
    if (starts("ja")) return Locale::JaJp;
    if (starts("it")) return Locale::ItIt;
    return Locale::ZhCn;
}
inline constexpr std::string_view Tr(Locale locale, std::string_view key) noexcept {
    std::size_t lo = 0, hi = kEntries.size();
    while (lo < hi) {
        const std::size_t mid = lo + (hi - lo) / 2;
        const int cmp = kEntries[mid].key.compare(key);
        if (cmp == 0) {
            const auto value = kEntries[mid].text[LocaleIndex(locale)];
            return value.empty() ? kEntries[mid].text[0] : value;
        }
        if (cmp < 0) lo = mid + 1; else hi = mid;
    }
    return key;
}
inline std::string_view Tr(std::string_view key) noexcept { return Tr(ActiveLocale(), key); }

inline std::string Format(std::string_view pattern, std::initializer_list<std::string_view> args) {
    std::string out;
    out.reserve(pattern.size() + 32);
    for (std::size_t i = 0; i < pattern.size();) {
        if (pattern[i] == '{' && i + 2 < pattern.size() && pattern[i + 1] >= '0' && pattern[i + 1] <= '9' && pattern[i + 2] == '}') {
            const std::size_t idx = static_cast<std::size_t>(pattern[i + 1] - '0');
            if (idx < args.size()) {
                out.append(*(args.begin() + idx));
                i += 3;
                continue;
            }
        }
        out.push_back(pattern[i++]);
    }
    return out;
}
inline std::string Trf(Locale locale, std::string_view key, std::initializer_list<std::string_view> args) {
    return Format(Tr(locale, key), args);
}
inline std::string Trf(std::string_view key, std::initializer_list<std::string_view> args) {
    return Trf(ActiveLocale(), key, args);
}
inline constexpr std::string_view LookupZhKey(std::string_view zh) noexcept {
    std::size_t lo = 0, hi = kZhToKey.size();
    while (lo < hi) {
        const std::size_t mid = lo + (hi - lo) / 2;
        const int cmp = kZhToKey[mid].zh.compare(zh);
        if (cmp == 0) return kZhToKey[mid].key;
        if (cmp < 0) lo = mid + 1; else hi = mid;
    }
    return {};
}
inline constexpr std::string_view TrZh(Locale locale, std::string_view zh) noexcept {
    if (locale == Locale::ZhCn) return zh;
    const auto key = LookupZhKey(zh);
    return key.empty() ? zh : Tr(locale, key);
}
inline std::string_view TrZh(std::string_view zh) noexcept { return TrZh(ActiveLocale(), zh); }

} // namespace pal4::launcher::i18n
""")

    cpp.extend(["namespace pal4::launcher::i18n {",
                "inline std::string AboutText() {",
                "    static constexpr const char* text[] = {",
                *("        " + quote(value) + "," for value in about),
                "    };", "    return text[LocaleIndex(ActiveLocale())];", "}", "}"])
    # Java class (zero Android dependencies — safe for host javac contract tests)
    java = [
        "// " + header,
        "package org.pal4.port;",
        "import java.util.HashMap;",
        "import java.util.Locale;",
        "import java.util.Map;",
        "final class LauncherI18n {",
        "    private LauncherI18n() {}",
        "    static final String[] LOCALE_CODES = {" + ", ".join(quote(loc) for loc in LOCALES) + "};",
        "    static final String[] LOCALE_NAMES = {" + ", ".join(quote(name) for name in LOCALE_NAMES) + "};",
        "    private static final String[] THANKS = {" + ", ".join(map(quote, localized_thanks)) + "};",
        "    static String thanks() { return THANKS[active]; }",
        "    private static volatile int active = 0;",
        "    private static final Map<String, String[]> TABLE = new HashMap<>();",
        "    private static final Map<String, String> ZH_TO_KEY = new HashMap<>();",
        "    static {",
    ]
    for k in keys:
        vals = ", ".join(quote(tables[loc][k]) for loc in LOCALES)
        java.append(f"        TABLE.put({quote(k)}, new String[]{{{vals}}});")
    for zv, k in rev_items:
        java.append(f"        ZH_TO_KEY.put({quote(zv)}, {quote(k)});")
    java.append("""    }
    static int parseLocale(String code) {
        if (code == null || code.isEmpty()) return 0;
        String c = code.replace('_', '-').toLowerCase(Locale.ROOT);
        if (c.startsWith("zh-tw") || c.startsWith("zh-hant") || c.startsWith("zh-hk") || c.startsWith("zh-mo")) return 1;
        if (c.startsWith("en")) return 2;
        if (c.startsWith("ja")) return 3;
        if (c.startsWith("it")) return 4;
        return 0;
    }
    static int activeLocale() { return active; }
    static String activeCode() { return LOCALE_CODES[active]; }
    static String activeName() { return LOCALE_NAMES[active]; }
    static void setActiveLocale(int index) { active = (index >= 0 && index < LOCALE_CODES.length) ? index : 0; }
    static void setActiveLocale(String code) { setActiveLocale(parseLocale(code)); }
    static int nextLocale(int index) { return (Math.max(0, index) + 1) % LOCALE_CODES.length; }
    static String tr(String key) { return tr(active, key); }
    static String tr(int index, String key) {
        String[] row = TABLE.get(key);
        if (row == null) return key;
        int i = (index >= 0 && index < row.length) ? index : 0;
        return (row[i] == null || row[i].isEmpty()) ? row[0] : row[i];
    }
    static String trf(String key, Object... args) {
        String s = tr(key);
        if (args == null) return s;
        // Interpolate only the template, never a package name or error passed as data.
        StringBuilder out = new StringBuilder(s.length());
        for (int pos = 0; pos < s.length(); pos++) {
            if (s.charAt(pos) == '{' && pos + 2 < s.length() && s.charAt(pos + 2) == '}') {
                int index = s.charAt(pos + 1) - '0';
                if (index >= 0 && index < args.length) {
                    if (args[index] != null) out.append(args[index]);
                    pos += 2;
                    continue;
                }
            }
            out.append(s.charAt(pos));
        }
        return out.toString();
    }
    static String trZh(String zh) {
        if (active == 0 || zh == null) return zh;
        String key = ZH_TO_KEY.get(zh);
        if (key != null) return tr(key);
        return zh;
    }
}
""")

    # Python module (Linux launcher)
    py = [
        "# " + header,
        "LOCALE_CODES = (" + ", ".join(quote(loc) for loc in LOCALES) + ")",
        "LOCALE_NAMES = (" + ", ".join(quote(name) for name in LOCALE_NAMES) + ")",
        "ABOUT = (" + ", ".join(map(quote, about)) + ")",
        "_active = 0",
        "_TABLE = {",
    ]
    for k in keys:
        vals = ", ".join(quote(tables[loc][k]) for loc in LOCALES)
        py.append(f"    {quote(k)}: ({vals}),")
    py.append("}")
    py.append("_ZH_TO_KEY = {")
    for zv, k in rev_items:
        py.append(f"    {quote(zv)}: {quote(k)},")
    py.append("}")
    py.append("""
def parse_locale(code):
    if not code:
        return 0
    c = str(code).replace("_", "-").lower()
    if c.startswith(("zh-tw", "zh-hant", "zh-hk", "zh-mo")):
        return 1
    if c.startswith("en"):
        return 2
    if c.startswith("ja"):
        return 3
    if c.startswith("it"):
        return 4
    return 0

def active_locale():
    return _active

def active_code():
    return LOCALE_CODES[_active]

def active_name():
    return LOCALE_NAMES[_active]

def set_active_locale(value):
    global _active
    if isinstance(value, int):
        _active = value if 0 <= value < len(LOCALE_CODES) else 0
    else:
        _active = parse_locale(value)

def next_locale(index=None):
    cur = _active if index is None else index
    return (max(0, int(cur)) + 1) % len(LOCALE_CODES)

def tr(key, index=None):
    row = _TABLE.get(key)
    if row is None:
        return key
    i = _active if index is None else index
    i = i if 0 <= i < len(row) else 0
    return row[i] or row[0]

def trf(key, *args, index=None):
    text = tr(key, index=index)
    for i, arg in enumerate(args):
        text = text.replace("{" + str(i) + "}", "" if arg is None else str(arg))
    return text

def tr_zh(zh, index=None):
    i = _active if index is None else index
    if i == 0 or not zh:
        return zh
    key = _ZH_TO_KEY.get(zh)
    if key is not None:
        return tr(key, index=i)
    return zh
""")

    return {
        NATIVE_I18N: "\n".join(cpp),
        ANDROID_I18N: "\n".join(java),
        LINUX_I18N: "\n".join(py),
    }


if __name__ == "__main__":
    cli = argparse.ArgumentParser()
    cli.add_argument("--check", action="store_true")
    check = cli.parse_args().check
    outputs = generate()
    if I18N_DIR.is_dir():
        outputs.update(generate_i18n())
    for path, content in outputs.items():
        if path.exists() and path.read_text(encoding="utf8") == content:
            continue
        if check:
            raise SystemExit(f"Outdated: {path}. Run python launcher/ui/generate.py")
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(content.encode("utf8"))
