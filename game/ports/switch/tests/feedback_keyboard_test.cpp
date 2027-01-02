// Host-only fake of libnx's blocking applet. No display, console or SDK needed.
#include <algorithm>
#include <stdexcept>
#include <string>

namespace {
void Check(bool ok) { if (!ok) throw std::runtime_error("Feedback keyboard contract"); }
enum SwkbdType { SwkbdType_QWERTY, SwkbdType_All };
struct SwkbdConfig {
    SwkbdType type = SwkbdType_QWERTY;
    bool dictionary = false, multiline = false;
    unsigned limit = 0;
    std::string guide, initial;
};
SwkbdConfig shown;
int createResult = 0, showResult = 0, closes = 0;
std::string input;
bool R_FAILED(int result) { return result != 0; }
int swkbdCreate(SwkbdConfig*, int) { return createResult; }
void swkbdConfigMakePresetDefault(SwkbdConfig* k) { *k = {}; k->multiline = true; }
void swkbdConfigSetType(SwkbdConfig* k, SwkbdType type) { k->type = type; }
void swkbdConfigSetDicFlag(SwkbdConfig* k, bool on) { k->dictionary = on; }
void swkbdConfigSetReturnButtonFlag(SwkbdConfig* k, bool on) { k->multiline = on; }
void swkbdConfigSetStringLenMax(SwkbdConfig* k, unsigned limit) { k->limit = limit; }
void swkbdConfigSetGuideText(SwkbdConfig* k, const char* s) { k->guide = s; }
void swkbdConfigSetInitialText(SwkbdConfig* k, const char* s) { k->initial = s; }
int swkbdShow(SwkbdConfig* k, char* out, std::size_t size) {
    shown = *k;
    Check(size >= 4 * k->limit + 1 && input.size() < size);
    std::copy_n(input.c_str(), input.size() + 1, out);
    return showResult;
}
void swkbdClose(SwkbdConfig*) { ++closes; }
}

#include "../feedback_keyboard.h"

int main() {
    using pal4::switch_game::EditFeedbackText;
    for (int field : {1, 2, 3}) {
        input = field == 1 ? "云天河" : "第一行\n第二行";
        Check(EditFeedbackText(field, "旧内容") == input);
        Check(shown.type == SwkbdType_All && shown.dictionary && shown.initial == "旧内容");
        Check(shown.multiline == (field != 1));
        Check(shown.limit == (field == 1 ? 64u : field == 2 ? 400u : 256u));
        Check(shown.guide == (field == 1 ? "输入昵称" : field == 2 ? "输入反馈内容" : "输入标记说明"));
    }
    input.clear();
    for (int i = 0; i < 400; ++i) input += "𠀀";
    Check(EditFeedbackText(2, "旧内容") == input);
    input.clear();
    Check(EditFeedbackText(2, "原文") == "");
    showResult = 1;
    Check(!EditFeedbackText(2, "原文") && closes == 6);
    createResult = 1;
    Check(!EditFeedbackText(1, "原文") && closes == 6);
}
