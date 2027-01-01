#pragma once
#include "app/mods/dev_provider.h"
#include <nlohmann/json.hpp>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace p2services {
using Json=nlohmann::json;

inline void require(bool pass,const char* why) {
    if(!pass) throw std::runtime_error(why);
}
inline Json request(const Json& input,const char* error=nullptr) {
    auto reply=Json::parse(pal4::mods::DevRequest(input.dump()));
    if (error && reply.contains("error") && reply.at("error").at("code")==error) return reply;
    if (reply.contains("error")) throw std::runtime_error(reply.at("error").dump());
    require(!error,"expected rejected service request");
    return reply;
}
inline Json call(const char* api,const char* method,int n=2) {
    return {{"op","service.call"},{"api",api},{"handler",method},{"value",n}};
}
inline Json vector_request(const char* api,const char* method,const std::vector<int>& data) {
    return {{"op","service.batch"},{"api",api},{"handler",method},{"values",data}};
}

inline void benchmark(const char* provider) {
    std::vector<int> data,expected;
    for (int i=-2048;i<2048;++i) {
        data.push_back(i);
        expected.push_back(i*3+7);
    }
    auto job=vector_request("probe.batch","scale",data);
    job["owner"]=provider;
    // Warm the same guest and validate both call paths before timing.
    auto warm=job;
    warm["values"]={1,2};
    request(warm);
    warm["mode"]="scalar";
    request(warm);
    job["mode"]="scalar";
    auto one=request(job);
    job["mode"]="batch";
    auto many=request(job);
    require(one.at("result")==expected && many.at("result")==one.at("result"),"vector/scalar result mismatch");
    require(one.at("mode")=="scalar" && one.at("calls")==data.size() &&
            many.at("mode")=="batch" && many.at("calls")==1,"missing fast guest path");
    const auto scalar=one.at("elapsedNs").get<long long>(),batch=many.at("elapsedNs").get<long long>();
    require(scalar>0 && batch>0,"missing service timing");
    std::cout<<"P2.9 "<<provider<<" count="<<data.size()<<" scalarNs="<<scalar<<" batchNs="<<batch
             <<" ratio="<<static_cast<double>(scalar)/batch<<std::endl;
}

inline void run() {
    auto info=call("probe.chain","compute");
    info["op"]="service.describe";
    auto description=request(info);
    require(description.at("provider")=="probe.fastjs" && description.at("hooks").size()==4,
            "service chain metadata mismatch");
    auto reply=request(call("probe.chain","compute"));
    require(reply.at("result")==20 && reply.at("trace").size()==5,"expected (2 + 1) * 5 + 2 + 3");
    require(request(call("probe.client","exercise")).at("result")==20 &&
            request(call("probe.client","legacy")).at("result")==20 &&
            request(call("probe.client","vector")).at("result")==25 &&
            request(call("probe.wasmclient","query",42)).at("result")==42,"guest service bridge mismatch");
    auto fallback=request(vector_request("probe.chain","compute",{2,3}));
    require(fallback.at("mode")=="scalar" && fallback.at("result")==Json::array({20,25}),
            "batch must not bypass service decorators");
    request(call("probe.unbound","denied"),"service.unavailable");
    request(call("probe.batch","scale"),"service.unavailable");
    request(call("probe.chain","computeBatch"),"service.method");
    auto wrong=call("probe.chain","compute");
    wrong["version"]="^2.0.0";
    request(wrong,"service.unavailable");
    auto invalid=vector_request("probe.chain","compute",{});
    request(invalid,"request.invalid");
    invalid["values"]={0.5};
    request(invalid,"request.invalid");
    invalid["values"]=std::vector<int>(4097,0);
    request(invalid,"request.invalid");
    benchmark("probe.fastjs");
    benchmark("probe.fastwasm");
}

inline void disabled() {
    require(request(call("probe.chain","compute")).at("result")==4,"original service not restored");
    auto plain=request(vector_request("probe.chain","compute",{2,3}));
    require(plain.at("mode")=="batch" && plain.at("result")==Json::array({4,6}),
            "optimized provider not restored");
    auto job=call("probe.batch","scale");
    require(request(job).at("provider")=="probe.fastjs","unloaded provider still ambiguous");
    job["owner"]="probe.fastwasm";
    request(job,"service.unavailable");
    request(call("probe.client","exercise"),"service.unavailable");
}
} // namespace p2services
