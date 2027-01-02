#include "ui/game/ui_i18n.h"
#include "feedback_view.h"
#include <RmlUi/Core.h>
#include <RmlUi/Core/ElementInstancer.h>
#include <RmlUi/Core/MeshUtilities.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace pal4::sdl_game {
namespace fbLang = portable::i18n;
namespace {
// Additional captions on the split feedback form; reuse the existing
// overlay translations for the original fields and actions below.
const char* Caption(const char* cn,const char* tw,const char* en,const char* ja,const char* it) {
    const char* const translations[]{cn,tw,en,ja,it};
    static_assert(sizeof(translations)/sizeof(*translations)==fbLang::kLocaleCount);
    return translations[fbLang::LocaleIndex(fbLang::ActiveLocale())];
}
}
namespace {
std::string Escape(const std::string &s) {
    std::string r;
    for (char c : s) {
        switch (c) {
        case '&':
            r += "&amp;";
            break;
        case '<':
            r += "&lt;";
            break;
        case '>':
            r += "&gt;";
            break;
        default:
            r += c;
        }
    }
    return r;
}
// Count Unicode scalar starts, as used by the server's character limits.
std::size_t Utf8Count(const std::string &s) {
    return std::count_if(s.begin(), s.end(),
                         [](char c) { return (static_cast<unsigned char>(c) & 0xc0) != 0x80; });
}
std::string LimitText(const std::string &value, std::size_t limit, bool single_line) {
    std::string out;
    std::size_t count = 0;
    for (std::size_t i = 0; i < value.size();) {
        const auto start = i++;
        while (i < value.size() && (static_cast<unsigned char>(value[i]) & 0xc0) == 0x80)
            ++i;
        if (single_line && (value[start] == '\n' || value[start] == '\r'))
            continue;
        if (count++ == limit)
            break;
        out.append(value, start, i - start);
    }
    return out;
}
void Backspace(std::string &s) {
    if (s.empty())
        return;
    auto i = s.size() - 1;
    while (i && (static_cast<unsigned char>(s[i]) & 0xc0) == 0x80)
        --i;
    s.erase(i);
}
class Preview final : public Rml::Element {
  public:
    explicit Preview(const Rml::String &tag) : Element(tag) {}
    std::shared_ptr<const std::vector<std::uint8_t>> pixels;
    int w{}, h{};
    Rml::CallbackTexture texture;
    Rml::Geometry geometry;
    Rml::Vector2f size{};
    void OnRender() override {
        auto *render = GetRenderManager();
        const auto area = GetBox().GetSize(Rml::BoxArea::Content);
        if (!render || !pixels || w <= 0 || h <= 0 || pixels->size() != std::size_t(w) * std::size_t(h) * 4 ||
            area.x <= 0 || area.y <= 0)
            return;
        if (!texture) {
            auto p = pixels;
            const Rml::Vector2i dim{w, h};
            texture = render->MakeCallbackTexture(
                [p, dim](const Rml::CallbackTextureInterface &t) { return t.GenerateTexture(*p, dim); });
        }
        if (!geometry || size != area) {
            Rml::Mesh mesh;
            Rml::MeshUtilities::GenerateQuad(mesh, {}, area, {255, 255, 255, 255}, {0, 0}, {1, 1});
            geometry = render->MakeGeometry(std::move(mesh));
            size = area;
        }
        geometry.Render(GetAbsoluteOffset(Rml::BoxArea::Content), texture);
    }
};
constexpr const char *markup = R"RML(<rml><head><style>
body { margin:0; font-family:pal4-system; color:#f3f1ee; }
.box { position:absolute; box-sizing:border-box; }
#shade { background-color:#0c0c10c9; }
#panel { background-color:#222226; border:1px #565358; border-radius:14px; }
.rule { background-color:#403e43; }
#accent { background-color:#e9ce9c; border-radius:2px; }
#title { color:#f1d7a9; }
.subtle { color:#bdbbc1; }
.right { text-align:right; }
.line { white-space:nowrap; overflow:hidden; text-overflow:ellipsis; }
.button { background-color:#353438; border:1px #535157; border-radius:8px; text-align:center; }
#launch { background-color:#29272dea; color:#e9ce9c; }
#submit { background-color:#e9ce9c; color:#29272d; border-color:#e9ce9c; }
#undo { color:#e9ce9c; }
.field { background-color:#18181b; border:1px #565459; border-radius:7px; overflow:hidden; }
#comment, #status { white-space:pre-wrap; word-break:break-all; overflow:hidden; }
#frame { background-color:#151518; border-radius:6px; }
.marker { background-color:#26242b; color:white; text-align:center; border-radius:50%; border:1px #fff1cd; }
</style></head><body>
<div id="launch" class="box button">问题反馈</div>
<div id="shade" class="box">
  <div id="panel" class="box"></div>
  <div id="accent" class="box"></div>
  <div id="title" class="box">问题反馈</div>
  <div id="summary" class="box right subtle line"></div>
  <div id="top-rule" class="box rule"></div>
  <div id="screenshot" class="box">游戏截图</div>
  <div id="undo" class="box button">撤销标记</div>
  <div id="frame" class="box"></div>
  <div id="preview" class="box"></div>
  <div id="markers" class="box"></div>
  <div id="hint" class="box subtle line"></div>
  <div id="marker-note" class="box field line"></div>
  <div id="nick-title" class="box">昵称</div>
  <div id="remember" class="box right subtle">选填，本机自动记住</div>
  <div id="nickname" class="box field line"></div>
  <div id="description" class="box">问题描述</div>
  <div id="counter" class="box right subtle"></div>
  <div id="comment" class="box field"></div>
  <div id="bottom-rule" class="box rule"></div>
  <div id="status" class="box"></div>
  <div id="cancel" class="box button">关闭</div>
  <div id="submit" class="box button">提交反馈</div>
</div></body></rml>)RML";
struct Rect {
    float x{}, y{}, w{}, h{};
    bool Has(float a, float b) const { return a >= x && a < x + w && b >= y && b < y + h; }
};
void Place(Rml::Element *e, Rect r, int font = 0) {
    auto px = [](float x) { return std::to_string(x) + "px"; };
    e->SetProperty("left", px(r.x));
    e->SetProperty("top", px(r.y));
    e->SetProperty("width", px(r.w));
    e->SetProperty("height", px(r.h));
    if (font)
        e->SetProperty("font-size", px(float(font)));
}
} // namespace
struct FeedbackView::Impl {
    Rml::Context *context{};
    Rml::ElementDocument *doc{};
    Preview *preview{};
    std::string context_name;
    bool open{}, capture{}, uploading{}, owns_text{}, down{}, controller_back{}, placing{}, dirty{true},
        finger_active{}, navigating{}, nickname_changed{};
    Uint32 nickname_edited_at{};
    void NicknameEdited() {
        nickname_changed = true;
        nickname_edited_at = SDL_GetTicks();
    }
    SDL_FingerID finger_id{};
    SDL_TouchID touch_id{};
    float down_x{}, down_y{};
    int controller_selection{}, selected_marker{-1};
    float cursor_x{.5f}, cursor_y{.5f};
    int width{800}, height{600}, field{}, edit_request{};
    Rect launch, picture, nick, comment, marker_note, undo, cancel, submit;
    std::string nickname, text, summary, status;
    std::vector<FeedbackMarker> markers;
    std::optional<FeedbackSubmission> pending;
    Impl() {
        static unsigned counter{};
        context_name = "pal4-feedback-" + std::to_string(++counter);
        context = Rml::CreateContext(context_name, {800, 600});
        if (!context)
            throw std::runtime_error("cannot create feedback context");
        try {
            doc = context->LoadDocumentFromMemory(markup);
            if (!doc)
                throw std::runtime_error("cannot create feedback document");
            for(const auto& [id,key] : {std::pair{"launch","feedback.title"}, {"title","feedback.title"},
                                         {"undo","feedback.undo"}, {"cancel","feedback.close"},
                                         {"nick-title","feedback.nickname"}, {"description","feedback.description"}})
                doc->GetElementById(id)->SetInnerRML(Escape(fbLang::Tr(key)));
            doc->GetElementById("remember")->SetInnerRML(Caption("选填，本机自动记住","選填，本機自動記住",
                "Optional, saved locally","任意・端末に保存","Facoltativo, salvato in locale"));
            auto *holder = doc->GetElementById("preview");
            static Rml::ElementInstancerGeneric<Preview> instancer;
            auto child = instancer.InstanceElement(holder, "feedback-preview", {});
            child->SetInstancer(&instancer);
            child->SetProperty("position", "absolute");
            child->SetProperty("width", "100%");
            child->SetProperty("height", "100%");
            preview = static_cast<Preview *>(holder->AppendChild(std::move(child)));
            doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
        } catch (...) {
            Rml::RemoveContext(context_name);
            throw;
        }
    }
    ~Impl() {
        StopText();
        if (context)
            Rml::RemoveContext(context_name);
    }
    void StopText() {
        if (owns_text) {
            SDL_StopTextInput();
            owns_text = false;
        }
    }
    void Focus(int f, SDL_Window *window = nullptr) {
        field = f;
        edit_request = f;
        if (!f) {
            StopText();
            return;
        }
#if defined(__ANDROID__) || defined(__SWITCH__)
        // A platform editor owns text input until confirmation or cancellation.
        (void)window;
        field = 0;
#elif defined(PAL4_IOS)
        // SDL enables the text events at video startup without opening the
        // soft keyboard. Input-active and keyboard-shown are independent.
        int ww = 0, wh = 0;
        if (window)
            SDL_GetWindowSize(window, &ww, &wh);
        if (ww > 0 && wh > 0) {
            const auto &rect = f == 1 ? nick : f == 2 ? comment : marker_note;
            const SDL_Rect ime{int(rect.x * ww / width), int(rect.y * wh / height),
                               std::max(1, int(rect.w * ww / width)),
                               std::max(1, int(rect.h * wh / height))};
            SDL_SetTextInputRect(&ime);
        }
        // Claim the editor even if physical keyboard input was already on.
        if (!SDL_IsTextInputActive() || !window || !SDL_IsScreenKeyboardShown(window))
            SDL_StartTextInput();
        owns_text = true;
#else
        (void)window;
        if (!SDL_IsTextInputActive()) {
            SDL_StartTextInput();
            owns_text = true;
        }
#endif
    }
    void Layout() {
        const float s = std::min(width / 900.f, height / 540.f);
        const float pw = std::min(width - 40 * s, 1150 * s), ph = 508 * s;
        const float x = (width - pw) / 2, y = (height - ph) / 2;
        const float left = x + 22 * s, right = x + pw - 22 * s;
        const float lw = (pw - 66 * s) * .57f, rx = left + lw + 22 * s, rw = right - rx;
        const int fs = std::max(1, int(18 * s)), small = std::max(1, int(15 * s));
        auto el = [&](const char *id) { return doc->GetElementById(id); };
        auto px = [](float v) { return std::to_string(v) + "px"; };
        auto line = [&](const char *id, Rect r, int font) {
            Place(el(id), r, font);
            el(id)->SetProperty("line-height", px(r.h - 2));
        };
#if defined(__ANDROID__) || defined(__APPLE__) || defined(PAL4_DESKTOP_PANEL) || defined(PAL4_OHOS)
        // Android/Apple use a native panel; HarmonyOS has a system gesture
        // strip at the top that swallows touches on the in-canvas launch button,
        // so the ArkTS control owns the only launch target.
        launch = {};
#else
        launch = {width / 2.f - 62 * s, 4 * s, 124 * s, 32 * s};
#endif
        el("launch")->SetProperty("display", !open && launch.w ? "block" : "none");
        el("shade")->SetProperty("display", open ? "block" : "none");
        if (!open) {
            line("launch", launch, fs);
            return;
        }
        Place(el("shade"), {0, 0, float(width), float(height)});
        Place(el("panel"), {x, y, pw, ph});
        Place(el("accent"), {left, y + 17*s, 4*s, 24*s});
        line("title", {left + 14*s, y, 130*s, 58*s}, int(24*s));
        line("summary", {left + 150*s, y, right - left - 150*s, 58*s}, small);
        el("summary")->SetInnerRML(Escape(summary));
        Place(el("top-rule"), {left, y + 58*s, right - left, 1});
        Place(el("bottom-rule"), {left, y + 438*s, right - left, 1});

        const bool has_marker = selected_marker >= 0 && std::size_t(selected_marker) < markers.size();
        line("screenshot", {left, y + 60*s, lw - 120*s, 46*s}, fs);
        const std::string screenshot=Caption("游戏截图","遊戲截圖","Screenshot","スクリーンショット","Schermata");
        el("screenshot")->SetInnerRML(has_marker ? screenshot+"   ·   "+std::to_string(markers.size()) : screenshot);
        undo = {left + lw - 108*s, y + 65*s, 108*s, 36*s};
        line("undo", undo, small);
        el("undo")->SetProperty("display", has_marker ? "block" : "none");
        if (!has_marker) undo = {};

        // Letterboxing is not an active part of the screenshot. Normalized
        // marker coordinates use exactly the same rectangle as the texture.
        const Rect frame{left, y + 106*s, lw, 264*s};
        const float aspect = preview->w > 0 && preview->h > 0 ? float(preview->w) / preview->h : 16.f / 9;
        const float iw = std::min(frame.w, frame.h * aspect), ih = iw / aspect;
        picture = {left + (lw - iw)/2, frame.y + (frame.h - ih)/2, iw, ih};
        Place(el("frame"), frame);
        Place(el("preview"), picture);
        Place(el("markers"), picture);
        const bool show_note = has_marker && !placing;
        marker_note = {left, y + 380*s, lw, 44*s};
        line("hint", marker_note, small);
        el("hint")->SetProperty("display", show_note ? "none" : "block");
        el("hint")->SetInnerRML(Escape(fbLang::Tr(placing ? "feedback.gamepad_hint" :
            navigating ? "feedback.pad" : "feedback.hint")));
        el("marker-note")->SetProperty("display", show_note ? "block" : "none");
        if (!show_note) marker_note = {};

        line("nick-title", {rx, y + 60*s, rw, 46*s}, fs);
        line("remember", {rx, y + 60*s, rw, 46*s}, small);
        nick = {rx, y + 106*s, rw, 47*s};
        line("description", {rx, y + 164*s, rw, 44*s}, fs);
        line("counter", {rx, y + 164*s, rw, 44*s}, small);
#ifdef __SWITCH__
        el("counter")->SetInnerRML(std::to_string(Utf8Count(text)) + " / 400");
#else
        el("counter")->SetInnerRML(std::to_string(Utf8Count(text)) + " / 4000");
#endif
        comment = {rx, y + 208*s, rw, 216*s};
        auto input = [&](const char *id, Rect r, int index, const std::string &value,
                         const std::string &placeholder, const std::string &prefix = {}) {
            Place(el(id), r, fs);
            el(id)->SetProperty("padding", (index == 2 ? px(10*s) : "0px") + " " + px(12*s));
            el(id)->SetProperty("line-height", px(index == 2 ? 26*s : r.h - 2));
            const bool hint = value.empty() && field != index;
            el(id)->SetProperty("color", hint ? "#aaa8ae" : "#f3f1ee");
            el(id)->SetInnerRML(prefix + (hint ? placeholder : Escape(value)) + (field == index ? "|" : ""));
        };
        input("nickname", nick, 1, nickname, Caption("输入昵称","輸入暱稱","Your nickname","ニックネームを入力","Inserisci il nickname"));
        input("comment", comment, 2, text, Caption("遇到了什么问题？请写下当时的操作和实际结果。",
            "遇到了什麼問題？請寫下當時的操作和實際結果。","What did you do, and what happened?",
            "操作内容と実際の結果を入力してください。","Cosa hai fatto e cosa è successo?"));
        if (show_note)
            input("marker-note", marker_note, 3, markers[selected_marker].label,
                  Caption("点击添加说明（选填）","點擊新增說明（選填）","Optional note","メモ（任意）","Nota facoltativa"),
                  Escape(fbLang::Trf("feedback.marker",{std::to_string(selected_marker + 1)})));

        cancel = {right - 258*s, y + 450*s, 106*s, 46*s};
        submit = {right - 140*s, y + 450*s, 140*s, 46*s};
        line("cancel", cancel, fs);
        line("submit", submit, fs);
#ifdef __APPLE__
        constexpr auto submitKey="feedback.submit_server";
#else
        constexpr auto submitKey="feedback.submit";
#endif
        el("submit")->SetInnerRML(Escape(fbLang::Tr(uploading ? "feedback.uploading" : submitKey)));
        el("cancel")->SetProperty("opacity", uploading ? "0.5" : "1");
        Place(el("status"), {left, y + (status.empty() ? 461 : 449)*s, cancel.x - left - 16*s, 48*s}, small);
        el("status")->SetProperty("line-height", px(23*s));
        el("status")->SetProperty("color", status.empty() ? "#bdbbc1" : "#f1d7a9");
        el("status")->SetInnerRML(Escape(status.empty() ? fbLang::Tr("feedback.privacy_notice") : status));

        const char *choices[]{"nickname", "comment", "undo", "cancel", "submit", "marker-note", "frame"};
        for (int i = 0; i < 7; ++i) {
            const bool active = navigating ? i == controller_selection :
                (field == 1 && i == 0) || (field == 2 && i == 1) || (field == 3 && i == 5);
            el(choices[i])->SetProperty("border", active ? "2px #ffe5ac" :
                i == 6 ? "0px #151518" : i == 4 ? "1px #e9ce9c" : "1px #565459");
        }
        std::string m;
        for (std::size_t i = 0; i < markers.size(); ++i) {
            const auto &p = markers[i];
            m += "<div class='box marker' style='left:" + std::to_string(p.x * picture.w - 10 * s) +
                 "px;top:" + std::to_string(p.y * picture.h - 10 * s) + "px;width:" + std::to_string(20 * s) +
                 "px;height:" + std::to_string(20 * s) + "px;font-size:" + std::to_string(fs) +
                 "px;line-height:" + std::to_string(20*s-2) +
                 (int(i) == selected_marker ? "px;background-color:#e9ce9c;color:#29272d'>" : "px'>") +
                 std::to_string(i + 1) + "</div>";
        }
        if (placing)
            m += "<div class='box marker' style='left:" + std::to_string(cursor_x * picture.w - 10 * s) +
                 "px;top:" + std::to_string(cursor_y * picture.h - 10 * s) +
                 "px;width:" + std::to_string(20 * s) + "px;height:" + std::to_string(20 * s) +
                 "px;background-color:#f0d060;color:#151515'>+</div>";
        doc->GetElementById("markers")->SetInnerRML(m);
    }
    void Click(float x, float y, SDL_Window *window) {
        if (!open) {
            if (launch.Has(x, y))
                capture = true;
            return;
        }
        if (cancel.Has(x, y) && !uploading) {
            open = false;
            Focus(0);
        } else if (submit.Has(x, y) && !uploading && preview->pixels && preview->w > 0 && preview->h > 0 &&
                   preview->pixels->size() == std::size_t(preview->w) * std::size_t(preview->h) * 4) {
            pending = FeedbackSubmission{nickname, text, markers};
            Focus(0);
        } else if (undo.Has(x, y) && !uploading) {
            if (!markers.empty()) {
                markers.pop_back();
                if (selected_marker >= int(markers.size()))
                    selected_marker = int(markers.size()) - 1;
                if (selected_marker < 0 && field == 3)
                    Focus(0);
            }
        } else if (nick.Has(x, y) && !uploading)
            Focus(1, window);
        else if (comment.Has(x, y) && !uploading)
            Focus(2, window);
        else if (marker_note.Has(x, y) && selected_marker >= 0 && !uploading)
            Focus(3, window);
        else if (picture.Has(x, y) && !uploading)
            SelectOrAddMarker(x, y);
    }
    void SelectOrAddMarker(float x, float y) {
        const float radius = std::max(12.f, std::min(width / 1000.f, height / 700.f) * 18.f);
        for (std::size_t i = markers.size(); i-- > 0;) {
            const float dx = x - (picture.x + markers[i].x * picture.w);
            const float dy = y - (picture.y + markers[i].y * picture.h);
            if (dx * dx + dy * dy <= radius * radius) {
                selected_marker = int(i);
                Focus(0);
                return;
            }
        }
        if (markers.size() < 32) {
            markers.push_back({std::clamp((x - picture.x) / picture.w, 0.f, 1.f),
                               std::clamp((y - picture.y) / picture.h, 0.f, 1.f),
                               {}});
            selected_marker = int(markers.size()) - 1;
            Focus(0);
        }
    }
};
FeedbackView::FeedbackView(Rml::Context &) : impl_(std::make_unique<Impl>()) {}
FeedbackView::~FeedbackView() = default;
bool FeedbackView::HandleEvent(const SDL_Event &e, SDL_Window *window) {
    auto &p = *impl_;
#if defined(__ANDROID__) || defined(PAL4_IOS)
    if (e.type == SDL_APP_WILLENTERBACKGROUND && p.open) {
        p.Focus(0);
        p.down = false;
        p.finger_active = false;
    }
#endif
    if (p.open && e.type != SDL_MOUSEMOTION && e.type != SDL_FINGERMOTION &&
        e.type != SDL_CONTROLLERAXISMOTION && e.type != SDL_JOYAXISMOTION && e.type != SDL_JOYBALLMOTION)
        p.dirty = true;
    int ww = 0, wh = 0;
    if (window)
        SDL_GetWindowSize(window, &ww, &wh);
    float x = 0, y = 0;
    bool pointer = false, pressed = false, released = false;
    if (e.type == SDL_FINGERDOWN || e.type == SDL_FINGERUP) {
        x = e.tfinger.x * p.width;
        y = e.tfinger.y * p.height;
        pointer = true;
        pressed = e.type == SDL_FINGERDOWN;
        released = !pressed;
    } else if ((e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP) &&
               e.button.which != SDL_TOUCH_MOUSEID && e.button.button == SDL_BUTTON_LEFT && ww > 0 &&
               wh > 0) {
        x = float(e.button.x) * p.width / ww;
        y = float(e.button.y) * p.height / wh;
        pointer = true;
        pressed = e.type == SDL_MOUSEBUTTONDOWN;
        released = !pressed;
    }
    if (pointer) {
        const bool finger = e.type == SDL_FINGERDOWN || e.type == SDL_FINGERUP;
        if (pressed) {
            p.navigating = p.placing = false;
            if (finger && p.finger_active)
                return p.open;
            p.down = p.open || p.launch.Has(x, y);
            if (p.down) {
                p.down_x = x;
                p.down_y = y;
                if (finger) {
                    p.finger_active = true;
                    p.finger_id = e.tfinger.fingerId;
                    p.touch_id = e.tfinger.touchId;
                }
            }
            return p.down;
        }
        if (released) {
            if (finger &&
                (!p.finger_active || p.finger_id != e.tfinger.fingerId || p.touch_id != e.tfinger.touchId))
                return p.open;
            const bool consume = p.down || p.open;
            if (p.down) {
                // Require press and release on the same control; a background touch cannot activate close.
                const Rect controls[]{p.launch,      p.picture, p.nick,   p.comment,
                                      p.marker_note, p.undo,    p.cancel, p.submit};
                for (const auto &r : controls)
                    if (r.Has(p.down_x, p.down_y) && r.Has(x, y)) {
                        p.Click(x, y, window);
                        break;
                    }
            }
            p.down = false;
            if (finger)
                p.finger_active = false;
            return consume;
        }
    }
    if (e.type == SDL_KEYDOWN && !e.key.repeat) {
        if (e.key.keysym.sym == SDLK_F11 && !p.open) {
            p.capture = true;
            return true;
        }
        if (p.open) {
            bool cancel = e.key.keysym.sym == SDLK_ESCAPE;
#if defined(__ANDROID__) || defined(PAL4_IOS)
            if (e.key.keysym.sym == SDLK_AC_BACK && window && SDL_IsScreenKeyboardShown(window)) {
                p.Focus(0);
                return true;
            }
            cancel = cancel || e.key.keysym.sym == SDLK_AC_BACK;
#endif
            if (cancel && !p.uploading) {
                p.open = false;
                p.Focus(0);
            } else if (e.key.keysym.sym == SDLK_TAB && !p.uploading)
                p.Focus(p.field == 1 ? 2 : 1, window);
            else if (e.key.keysym.sym == SDLK_BACKSPACE) {
                if (p.field == 1) {
                    Backspace(p.nickname);
                    p.NicknameEdited();
                } else if (p.field == 2)
                    Backspace(p.text);
                else if (p.field == 3 && p.selected_marker >= 0)
                    Backspace(p.markers[p.selected_marker].label);
            } else if (e.key.keysym.sym == SDLK_RETURN && p.field == 2 && Utf8Count(p.text) < 4000)
                p.text += '\n';
            else if (e.key.keysym.sym == SDLK_RETURN && p.field == 3 && p.selected_marker >= 0 &&
                     Utf8Count(p.markers[p.selected_marker].label) < 256)
                p.markers[p.selected_marker].label += '\n';
            return true;
        }
    }
    if (e.type == SDL_CONTROLLERBUTTONDOWN) {
        const auto b = e.cbutton.button;
        if (b == SDL_CONTROLLER_BUTTON_BACK)
            p.controller_back = true;
        if (!p.open && b == SDL_CONTROLLER_BUTTON_START && p.controller_back) {
            p.capture = true;
            return true;
        }
        if (p.open) {
            p.navigating = true;
            if (p.placing) {
                if (b == SDL_CONTROLLER_BUTTON_B) {
                    p.placing = false;
                    return true;
                }
                if (b == SDL_CONTROLLER_BUTTON_DPAD_LEFT)
                    p.cursor_x = std::max(0.f, p.cursor_x - .02f);
                if (b == SDL_CONTROLLER_BUTTON_DPAD_RIGHT)
                    p.cursor_x = std::min(1.f, p.cursor_x + .02f);
                if (b == SDL_CONTROLLER_BUTTON_DPAD_UP)
                    p.cursor_y = std::max(0.f, p.cursor_y - .02f);
                if (b == SDL_CONTROLLER_BUTTON_DPAD_DOWN)
                    p.cursor_y = std::min(1.f, p.cursor_y + .02f);
                if (b == SDL_CONTROLLER_BUTTON_A && !p.uploading)
                    p.SelectOrAddMarker(p.picture.x + p.cursor_x * p.picture.w,
                                        p.picture.y + p.cursor_y * p.picture.h);
                return true;
            }
            const bool next = b == SDL_CONTROLLER_BUTTON_DPAD_DOWN || b == SDL_CONTROLLER_BUTTON_DPAD_RIGHT;
            if (next || b == SDL_CONTROLLER_BUTTON_DPAD_UP || b == SDL_CONTROLLER_BUTTON_DPAD_LEFT) {
                do {
                    p.controller_selection = (p.controller_selection + (next ? 1 : 6)) % 7;
                } while (p.markers.empty() && (p.controller_selection == 2 || p.controller_selection == 5));
            }
            else if (b == SDL_CONTROLLER_BUTTON_A && p.controller_selection == 6) {
                p.placing = true;
                p.Focus(0);
            } else if (b == SDL_CONTROLLER_BUTTON_A) {
                const Rect choices[]{p.nick, p.comment, p.undo, p.cancel, p.submit, p.marker_note, p.picture};
                const auto r = choices[p.controller_selection];
                p.Click(r.x + r.w * .5f, r.y + r.h * .5f, window);
            } else if (b == SDL_CONTROLLER_BUTTON_B && !p.uploading) {
                p.open = false;
                p.Focus(0);
            }
            return true;
        }
    }
    if (e.type == SDL_CONTROLLERBUTTONUP && e.cbutton.button == SDL_CONTROLLER_BUTTON_BACK)
        p.controller_back = false;
    if (p.open && e.type == SDL_TEXTINPUT) {
        std::string *value = p.field == 1                             ? &p.nickname
                             : p.field == 2                           ? &p.text
                             : p.field == 3 && p.selected_marker >= 0 ? &p.markers[p.selected_marker].label
                                                                      : nullptr;
        const auto limit = p.field == 1 ? 64u : p.field == 2 ? 4000u : 256u;
        if (value)
            *value = LimitText(*value + e.text.text, limit, p.field == 1);
        if (p.field == 1)
            p.NicknameEdited();
        return true;
    }
    if (p.open && (e.type == SDL_KEYUP || e.type == SDL_TEXTEDITING || e.type == SDL_MOUSEBUTTONDOWN ||
                   e.type == SDL_MOUSEBUTTONUP || e.type == SDL_MOUSEMOTION || e.type == SDL_MOUSEWHEEL ||
                   e.type == SDL_FINGERMOTION || e.type == SDL_CONTROLLERBUTTONDOWN ||
                   e.type == SDL_CONTROLLERBUTTONUP || e.type == SDL_CONTROLLERAXISMOTION ||
                   e.type == SDL_JOYAXISMOTION || e.type == SDL_JOYBALLMOTION || e.type == SDL_JOYHATMOTION ||
                   e.type == SDL_JOYBUTTONDOWN || e.type == SDL_JOYBUTTONUP))
        return true;
    return false;
}
void FeedbackView::RequestCapture() { if (!impl_->open) impl_->capture = true; }
bool FeedbackView::TakeCaptureRequest() { return std::exchange(impl_->capture, false); }
void FeedbackView::Open(std::shared_ptr<const std::vector<std::uint8_t>> pixels, int w, int h,
                        std::string summary, std::string nickname) {
    auto &p = *impl_;
    p.preview->texture = {};
    p.preview->pixels = std::move(pixels);
    p.preview->w = w;
    p.preview->h = h;
    p.summary = std::move(summary);
    p.nickname = LimitText(nickname, 64, true);
    p.nickname_changed = p.navigating = p.down = p.finger_active = false;
    p.controller_selection = 0;
    p.dirty = true;
    p.text.clear();
    p.markers.clear();
    p.selected_marker = -1;
    p.placing = false;
    p.cursor_x = .5f;
    p.cursor_y = .5f;
    p.status.clear();
    p.uploading = false;
    p.open = true;
    p.pending.reset();
    p.Focus(0);
}
void FeedbackView::Draw(int w, int h) {
#if defined(__ANDROID__) || defined(__APPLE__) || defined(PAL4_OHOS)
    if (!impl_->open) return;
#endif
    if (w <= 0 || h <= 0)
        return;
    auto &p = *impl_;
    if (p.width != w || p.height != h) {
        p.width = w;
        p.height = h;
        p.context->SetDimensions({w, h});
        p.dirty = true;
    }
    if (p.dirty) {
        p.Layout();
        p.dirty = false;
    }
    p.context->Update();
    if (p.open && p.field) {
        auto *input = p.doc->GetElementById(p.field == 1 ? "nickname" : p.field == 2 ? "comment" : "marker-note");
        if (p.field == 2)
            input->SetScrollTop(input->GetScrollHeight());
        else
            input->SetScrollLeft(input->GetScrollWidth());
    }
    p.context->Render();
}
std::optional<FeedbackSubmission> FeedbackView::TakeSubmit() {
    return std::exchange(impl_->pending, std::nullopt);
}
int FeedbackView::TakeEditField() { return std::exchange(impl_->edit_request, 0); }
const std::string &FeedbackView::FieldText(int f) const {
    const auto &p = *impl_;
    if (f == 3 && p.selected_marker >= 0)
        return p.markers[p.selected_marker].label;
    return f == 1 ? p.nickname : p.text;
}
bool FeedbackView::TakeNicknameChange() {
    auto &p = *impl_;
    // Coalesce SDL text events, but commit on blur, close or native Done.
    if (!p.nickname_changed || (p.field == 1 && SDL_GetTicks() - p.nickname_edited_at < 500))
        return false;
    return std::exchange(p.nickname_changed, false);
}
void FeedbackView::SetFieldText(int f, std::string v) {
    if (f == 1) {
        impl_->nickname = LimitText(v, 64, true);
        impl_->NicknameEdited();
    } else if (f == 2)
        impl_->text = LimitText(v, 4000, false);
    else if (f == 3 && impl_->selected_marker >= 0)
        impl_->markers[impl_->selected_marker].label = LimitText(v, 256, false);
    impl_->dirty = true;
}
void FeedbackView::SetUploading(bool v) {
    impl_->uploading = v;
    impl_->dirty = true;
}
void FeedbackView::SetResult(std::string s) {
    impl_->status = std::move(s);
    impl_->dirty = true;
}
bool FeedbackView::IsOpen() const { return impl_->open; }
} // namespace pal4::sdl_game
