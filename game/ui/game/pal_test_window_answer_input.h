#pragma once
#include <cstdint>
namespace pal4 {
class IPalTestWindowAnswerInput {
public:
    virtual ~IPalTestWindowAnswerInput() = default;
    virtual void ResetQuestions() = 0;
    virtual void RemoveAnswerActivity() = 0;
    virtual std::int32_t SelectedAnswer() = 0;
    virtual void SelectAnswer(std::int32_t) = 0;
    virtual void ConfirmAnswer() = 0;
};
// Original tail activity44EC90. Rules and synchronous command timing are
// independent of any layout/input engine.
class PalTestWindowAnswerInput final {
public:
    static bool Handle(std::uint32_t source_scan, IPalTestWindowAnswerInput&);
};
}
