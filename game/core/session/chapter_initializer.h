#pragma once
#include <string>
#include <utility>

namespace pal4::portable {
class ScriptStack;
// Only the live chapter stack is initialized here. Editor previews, battle
// modules, reference replays and standalone worlds own their own policies.
// The host installs its choice before creating a session, not on the first
// rendered frame (which may already be inside the opening cutscene).
class ChapterInitializer {
public:
    using Install = void(*)(ScriptStack&, const std::string&);
    explicit ChapterInitializer(Install install) : previous_(std::exchange(active_,install)) {}
    ~ChapterInitializer(){active_=previous_;}
    ChapterInitializer(const ChapterInitializer&)=delete;
    ChapterInitializer& operator=(const ChapterInitializer&)=delete;
    static void Apply(ScriptStack& stack,const std::string& data){
        if(active_)active_(stack,data);
    }
private:
    inline static thread_local Install active_{};
    Install previous_;
};
}
