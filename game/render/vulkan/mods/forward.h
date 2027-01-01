#pragma once
#include "compiler.h"

namespace pal4::vkmods {
// One signed, self-describing resource: attachment graph and complete fragment
// source travel together. An explicitly closed template accepts no modules.
struct ForwardTemplate {
    std::string owner,key,fragment;
    Graph graph;
    bool open{};
};
ForwardTemplate ReadForward(std::string_view owner,std::string_view key,std::string_view source);
Program CompileForward(const ForwardTemplate&,const std::vector<Module>& modules={},const Options& options={});
// Validated complete programs, including composed stages, may serve as the world default. An empty
// pointer deliberately returns an unmounted session to the legacy bootstrap.
void SetDefaultForward(std::shared_ptr<const Program> program);
struct ForwardStatus {
    std::uint64_t requests{},generation{},installs{};
    std::string origin,key,error;
};
ForwardStatus GetDefaultForwardStatus();
} // namespace pal4::vkmods
