#pragma once
#include <memory>
#include <cstdint>
namespace pal4 {
namespace portable {class ControlPageView;}
// Original TemperatureWindow geometry rule with an ordinary replaceable view.
// Temperature, floor classification and player effects stay in the manager.
class NativeTemperatureWindow final {
public:
    explicit NativeTemperatureWindow(std::shared_ptr<portable::ControlPageView>);
    ~NativeTemperatureWindow();
    void SetVisible(bool);
    bool Visible()const;
    void SetPosition(float);
    std::uint32_t Address()const;
private:
    class Runtime;
    std::unique_ptr<Runtime> runtime_;
};
}
