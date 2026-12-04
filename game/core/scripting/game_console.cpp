#include "core/scripting/game_console.h"
#include "core/scripting/pal_console.h"
#include <exception>
#include <stdexcept>

namespace pal4::portable {
struct GameConsole::Impl final:pal4::IPalConsoleObjectRuntime {
    static constexpr std::uint32_t console=0x1000;
    pal4::PalConsoleState state;
    explicit Impl(std::uint8_t byte){(void)pal4::PalConsole::Construct(console,byte,*this);}
    ~Impl() override{try{(void)pal4::PalConsole::Cleanup(console,*this);}catch(...){std::terminate();}}
    [[noreturn]] static void Unbound(){throw std::logic_error("console dynamic history and commands are not bound");}
    std::uint32_t Allocate(std::uint32_t) override{Unbound();}
    std::uint32_t Free(std::uint32_t address) override{if(address)Unbound();return 0;}
    pal4::PalConsoleState& Access(std::uint32_t address) override{
        if(address!=console)throw std::invalid_argument("foreign game console owner");
        return state;
    }
    std::uint32_t ReadDword(std::uint32_t) override{Unbound();}
    std::uint8_t ReadByte(std::uint32_t) override{Unbound();}
    void WriteDword(std::uint32_t,std::uint32_t) override{Unbound();}
    void WriteByte(std::uint32_t,std::uint8_t) override{Unbound();}
    void CopyString(std::uint32_t,const char*,std::uint32_t) override{Unbound();}
};
GameConsole::GameConsole(std::uint8_t byte):impl_(std::make_unique<Impl>(byte)){}
GameConsole::~GameConsole()=default;
std::uint32_t GameConsole::VisibilityWord() const noexcept{return impl_->state.ReadDword(0);}
void GameConsole::SetVisibilityWord(std::uint32_t value){impl_->state.WriteDword(0,value);}
}
