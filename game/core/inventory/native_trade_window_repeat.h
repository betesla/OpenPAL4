#pragma once
#include <cstdint>
#include <memory>
#include <functional>
namespace pal4 {
class NativeTradeWindowLayout;
class NativeNumericSpinnerPool;
class NativeGameTimerQueue;
// Page-owned value access. Tokens need not be DLL list items; timing and
// arithmetic remain in the original TradeWindow repeat/quantity algorithms.
struct NativeTradeQuantityAccess {
    std::function<std::uint32_t(std::int32_t row)> item;
    std::function<std::int32_t(std::uint32_t)> value;
    std::function<void(std::uint32_t,std::int32_t)> set_value;
    std::function<void(std::int32_t)> hover;
};
// Borrows the frame, real quantity rows and existing UIFrameManager timer queue.
// Route frame CC20/CC80/CCE0 and queue CD20/CD80 callbacks to this owner.
class NativeTradeWindowRepeat final {
public:
    NativeTradeWindowRepeat(NativeTradeWindowLayout&,NativeNumericSpinnerPool&,NativeGameTimerQueue&,std::uint32_t manager);
    NativeTradeWindowRepeat(NativeTradeWindowLayout&,NativeTradeQuantityAccess,NativeGameTimerQueue&,std::uint32_t manager);
    ~NativeTradeWindowRepeat();
    NativeTradeWindowRepeat(const NativeTradeWindowRepeat&)=delete;
    NativeTradeWindowRepeat& operator=(const NativeTradeWindowRepeat&)=delete;
    bool Event(std::uint32_t method,std::uint32_t event);
    void Callback(std::uint32_t owner,std::uint32_t method,std::int32_t row,std::uint8_t decrement);
    // Cancel before a page replaces its borrowed rows or closes its layout.
    void Cancel();
    void Close();
private:
    class Runtime;std::unique_ptr<Runtime> runtime_;
};
}
