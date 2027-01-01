#pragma once
#include <nlohmann/json.hpp>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace pal4::mods::room {
using J=nlohmann::json;
using Tick=std::uint64_t;
using Check=std::function<bool(const std::string&)>;
std::string normalize(std::string_view code);
std::string display(const std::string& id);
bool localAddress(std::string_view);
bool relayAddress(std::string_view);
bool validPose(const J&);
struct Options {
    std::string edition,address;
    bool lan{};
    unsigned short port=47461;
};
struct Message {std::string id,text;};
// Caller-owned nonblocking pump. No sockets before an explicit host/join.
// Peer data is a closed animation snapshot, never a game action or save delta.
class Wire {
    struct Impl;
    std::unique_ptr<Impl> impl;
public:
    Wire();
    ~Wire();
    void host(const Options&,int capacity,Tick);
    void join(const Options&,std::string code,Tick);
    // Native player choice only. Never infer a relay from Options.address,
    // the invitation, a signed package, or peer-supplied data.
    void hostVia(const Options&,int capacity,Tick,std::string_view relay);
    void joinVia(const Options&,std::string code,Tick,std::string_view relay);
    void stop();
    bool active()const;
    bool hosting()const;
    bool connected()const;
    int capacity()const;
    std::string code()const;
    std::string self()const;
    J peers()const;
    std::vector<Message> drain();
    void step(Tick,const J& pose,const Check& validChat);
    bool send(Tick,const std::string&,const Check& validChat);
};
}
