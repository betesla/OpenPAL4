#pragma once
#include <memory>
#include <map>
#include <string>
#include <set>
namespace pal4::portable { struct ChapterHost; class LayerLedger; }
namespace pal4::mods {
class RewardSession {
public:
    RewardSession();
    ~RewardSession();
    void mount(portable::ChapterHost&,portable::LayerLedger&,std::set<std::string>&);
    std::string summary()const;
    void observe();
private:
    struct State;
    std::unique_ptr<State> state;
};
}
