#pragma once
#include "app/mods/dev_provider.h"
#include <nlohmann/json.hpp>
#include <iostream>
#include <stdexcept>

namespace object_probe_detail {
using Json=nlohmann::json;
inline void invoke(bool wasm,int input,int expected){
    Json request={{"op","service.call"},{"api",wasm?"probe.borrower":"probe.objects"},
                  {"owner",wasm?"probe.second":"probe.first"},{"handler",wasm?"borrowTest":"registryTest"},
                  {"value",input}};
    const auto result=Json::parse(pal4::mods::DevRequest(request.dump()));
    if(!result.contains("result") || result.at("result")!=expected)
        throw std::runtime_error("object probe "+request.dump()+" => "+result.dump().substr(0,384));
}
inline void counts(int count,int factories,int components,int borrows=0,int offers=0){
    const auto row=Json::parse(pal4::mods::DevRequest(R"({"op":"status"})")).at("objects");
    if(row!=Json{{"count",count},{"factories",factories},{"components",components},{"borrows",borrows},{"offers",offers}})
        throw std::runtime_error("object stats "+row.dump());
}
}
inline void probe_objects(){
    using namespace object_probe_detail;
    invoke(false,0,3);counts(3,2,3,1);
    invoke(true,0,100);invoke(true,1,101);
    invoke(false,1,1);counts(3,2,3,0,1);
    invoke(true,2,102);invoke(true,3,103);
    invoke(false,2,2);counts(3,2,3);
    std::cout<<"PASS signed TS/Wasm object factory, component isolation, stale release, lend/revoke and ownership transfer\n";
}
inline void probe_objects_detached(){
    object_probe_detail::counts(1,1,2);
    object_probe_detail::invoke(false,3,72);
    std::cout<<"PASS object generation expiry, detached owner cleanup and retained hp=72\n";
}
inline void probe_objects_returned(){
    object_probe_detail::invoke(false,4,72);
    object_probe_detail::counts(0,0,0);
    std::cout<<"PASS object reattach without resurrection; release and unregister\n";
}
