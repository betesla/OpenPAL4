#pragma once
#include "ui/game/ui_i18n.h"
#include <RmlUi/Core.h>
#include <algorithm>
#include <string>
#include <string_view>

namespace pal4::rmlui::detail {

inline std::string TrimWs(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n'))
        s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n'))
        s.remove_suffix(1);
    return std::string(s);
}

inline std::string StripNewlines(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c != '\r' && c != '\n' && c != ' ' && c != '\t')
            out.push_back(c);
    }
    return out;
}

inline std::string EscapeRml(std::string_view value) {
    std::string result;
    result.reserve(value.size());
    for (char ch : value) {
        switch (ch) {
        case '&': result += "&amp;"; break;
        case '<': result += "&lt;"; break;
        case '>': result += "&gt;"; break;
        case '"': result += "&quot;"; break;
        default: result.push_back(ch); break;
        }
    }
    return result;
}

// Only remember static nodes matched at open. Never translate later player or save data.
// Works BOTH for layouts tagged with data-i18n AND legacy .pal4data packages
// without data-i18n (reverse-lookup by exact/collapsed zh-CN text).
inline void ApplyDocumentI18n(Rml::ElementDocument &doc, bool refresh = false) {
    namespace i18n = portable::i18n;
    const auto locale = i18n::ActiveLocale();
    doc.SetAttribute("data-pal4-localized", true);
    // This heading has a separate subtitle; replacing its inner RML would remove it.
    if (auto* title = doc.QuerySelector(".settings-heading"); title && title->GetNumChildren() &&
        title->GetChild(0)->GetTagName() == "#text") {
        static_cast<Rml::ElementText*>(title->GetChild(0))->SetText(i18n::Tr("rml.main.settings"));
    }

    const bool cjk = i18n::IsCjkLocale(locale);
    const auto url = doc.GetSourceURL();
    const bool isPoetry0 = url.find("PoetryWindow0.rml") != std::string::npos;
    const bool isPoetry1 = url.find("PoetryWindow1.rml") != std::string::npos;

    // Special case 1: PoetryWindow0/1 (28 single-char spans)
    if (isPoetry0 || isPoetry1) {
        const std::string_view prefix = isPoetry0 ? "rml.poetry0.line" : "rml.poetry1.line";
        Rml::ElementList previous;
        doc.QuerySelectorAll(previous, ".poetry-line-translated");
        for (auto *line : previous) line->GetParentNode()->RemoveChild(line);
        if (locale == i18n::Locale::ZhTw || locale == i18n::Locale::ZhCn) {
            // 1:1 Traditional Chinese character substitution preserves per-glyph fade.
            auto replaceUtf8Chars = [](Rml::Element &lineEl, std::string_view verse) {
                std::vector<std::string> chars;
                for (std::size_t i = 0; i < verse.size();) {
                    const unsigned char b = static_cast<unsigned char>(verse[i]);
                    const std::size_t len = (b < 0x80) ? 1 : ((b & 0xE0) == 0xC0) ? 2 : ((b & 0xF0) == 0xE0) ? 3 : 4;
                    chars.emplace_back(verse.substr(i, std::min(len, verse.size() - i)));
                    i += len;
                }
                Rml::ElementList spans;
                lineEl.QuerySelectorAll(spans, "span.poetry-glyph");
                const std::size_t n = std::min(spans.size(), chars.size());
                for (std::size_t i = 0; i < n; ++i) spans[i]->SetInnerRML(EscapeRml(chars[i]));
            };
            for (int line = 1; line <= 4; ++line) {
                const auto sel = "[data-source-control=\"Line" + std::to_string(line) + "\"]";
                if (auto *el = doc.QuerySelector(sel)) {
                    replaceUtf8Chars(*el, i18n::Tr(locale, std::string(prefix) + std::to_string(line)));
                }
            }
        } else {
            // Full-line rendering for en-US / ja-JP / it-IT while keeping No01..No28 in DOM.
            for (int line = 1; line <= 4; ++line) {
                const auto sel = "[data-source-control=\"Line" + std::to_string(line) + "\"]";
                if (auto *el = doc.QuerySelector(sel)) {
                    Rml::ElementList spans;
                    el->QuerySelectorAll(spans, "span.poetry-glyph");
                    for (auto *sp : spans) sp->SetInnerRML("");
                    const auto verse = i18n::Tr(locale, std::string(prefix) + std::to_string(line));
                    auto lineNode = doc.CreateElement("span");
                    lineNode->SetAttribute("data-i18n-poetry-line", std::to_string(line));
                    lineNode->SetClassNames("poetry-glyph poetry-line-translated");
                    lineNode->SetProperty("position", "absolute");
                    lineNode->SetProperty("left", "0dp");
                    lineNode->SetProperty("right", "0dp");
                    lineNode->SetProperty("text-align", "center");
                    lineNode->SetProperty("white-space", "nowrap");
                    lineNode->SetProperty("font-size", cjk ? "24dp" : "20dp");
                    lineNode->SetInnerRML(EscapeRml(verse));
                    el->AppendChild(std::move(lineNode));
                }
            }
        }
        return;
    }

    auto visit = [&](auto &&self, Rml::Element &node) -> void {
        if (node.HasAttribute("data-level-part"))
            return;

        const bool known = node.HasAttribute("data-pal4-source");
        if (known) {
            if (node.GetInnerRML() != node.GetAttribute<Rml::String>("data-pal4-rendered", "")) return;
            node.SetInnerRML(node.GetAttribute<Rml::String>("data-pal4-source", ""));
            for (const auto* name : {"white-space", "font-size"}) {
                const auto prior = node.GetAttribute<Rml::String>(std::string("data-pal4-") + name, "");
                if (prior.empty()) node.RemoveProperty(name);
                else node.SetProperty(name, prior);
            }
        } else if (refresh) {
            for (int i = 0; i < node.GetNumChildren(); ++i) self(self, *node.GetChild(i));
            return;
        }
        auto remember = [&](std::string_view key) {
            if (!known) {
                node.SetAttribute("data-pal4-source", node.GetInnerRML());
                for (const auto* name : {"white-space", "font-size"})
                    if (const auto* prior = node.GetLocalProperty(name))
                        node.SetAttribute(std::string("data-pal4-") + name, prior->ToString());
            }
            const bool original = locale == i18n::Locale::ZhCn && !node.HasAttribute("data-i18n")
                && i18n::Tr(locale, key) == i18n::LookupBuiltin(locale, key);
            if (original) node.SetAttribute("data-pal4-rendered", node.GetInnerRML());
            return original;
        };
        auto render = [&](const std::string& text) {
            node.SetInnerRML(EscapeRml(text));
            node.SetAttribute("data-pal4-rendered", node.GetInnerRML());
        };

        // Multi-line circular button: <span class="content"><span class="system-button-line">...</span>...</span>
        if (node.IsClassSet("content")) {
            Rml::ElementList subLines;
            node.QuerySelectorAll(subLines, "span.system-button-line");
            if (!subLines.empty()) {
                std::string joined;
                for (auto *sl : subLines) {
                    joined += TrimWs(sl->GetInnerRML());
                }
                const auto key = node.HasAttribute("data-i18n")
                    ? node.GetAttribute<Rml::String>("data-i18n", "")
                    : std::string(i18n::LookupZhKey(joined));
                if (!key.empty()) {
                    if (remember(key)) return;
                    const auto tr = i18n::Tr(locale, key);
                    if (!cjk) node.SetProperty("font-size", "12dp");
                    render(tr);
                    return;
                }
            }
        }

        // Priority 1: explicit data-i18n attribute
        if (const auto key = node.GetAttribute<Rml::String>("data-i18n", ""); !key.empty()) {
            const auto tr = i18n::Tr(locale, key);
            if (tr != key) {
                remember(key);
                if (!cjk && (node.IsClassSet("side-caption") || node.IsClassSet("ending-rank-caption"))) {
                    node.SetProperty("white-space", "nowrap");
                    node.SetProperty("font-size", "13dp");
                }
                render(tr);
                return;
            }
        }

        // Priority 2: leaf text node fallback for legacy .pal4data packages without data-i18n
        if (node.GetNumChildren() == 1 && node.GetChild(0)->GetTagName() == "#text") {
            const auto raw = TrimWs(node.GetInnerRML());
            if (!raw.empty()) {
                std::string_view key = i18n::LookupZhKey(raw);
                bool wasVertical = false;
                if (key.empty() && raw.find('\n') != std::string::npos) {
                    const auto collapsed = StripNewlines(raw);
                    key = i18n::LookupZhKey(collapsed);
                    wasVertical = !key.empty();
                    if (key.empty() && raw == "音乐\n音效") {
                        key = "rml.system.music_sfx";
                    }
                }
                if (!key.empty()) {
                    if (remember(key)) return;
                    const auto tr = i18n::Tr(locale, key);
                    if (wasVertical && cjk) {
                        std::string vert;
                        for (std::size_t i = 0; i < tr.size();) {
                            const unsigned char b = static_cast<unsigned char>(tr[i]);
                            const std::size_t len = (b < 0x80) ? 1 : ((b & 0xE0) == 0xC0) ? 2 : ((b & 0xF0) == 0xE0) ? 3 : 4;
                            if (!vert.empty()) vert.push_back('\n');
                            vert.append(tr.substr(i, std::min(len, tr.size() - i)));
                            i += len;
                        }
                        render(vert);
                    } else {
                        if (wasVertical && !cjk) {
                            node.SetProperty("white-space", "nowrap");
                            node.SetProperty("font-size", "13dp");
                        }
                        render(tr);
                    }
                    return;
                }
            }
        }

        for (int i = 0; i < node.GetNumChildren(); ++i) {
            self(self, *node.GetChild(i));
        }
    };
    visit(visit, doc);
}

inline void RefreshDocumentI18n(Rml::Context& context) {
    for (int i = 0; i < context.GetNumDocuments(); ++i)
        if (auto* doc = context.GetDocument(i); doc && doc->HasAttribute("data-pal4-localized"))
            ApplyDocumentI18n(*doc, true);
}

} // namespace pal4::rmlui::detail
