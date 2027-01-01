#pragma once
#include <memory>
#include <iosfwd>
namespace pal4::portable {struct ChapterHost;}
namespace pal4::mods::locomotion {
class Session {
    struct State;
    std::unique_ptr<State> state;
public:
    explicit Session(std::ostream&);
    ~Session();
    void sync(portable::ChapterHost&,bool running,float elapsed)noexcept;
};
}
