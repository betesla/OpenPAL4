#pragma once
#include <map>
#include <string>
namespace pal4::portable::text {
struct Face {
    std::string file;
    float scale{1.f};
};
using Faces=std::map<std::string,Face>;
inline thread_local const Faces* active{};
inline const Face* Lookup(const std::string& family){
    if(!active)return nullptr;
    const auto it=active->find(family);
    return it==active->end()?nullptr:&it->second;
}
class Binding {
    const Faces* old_=active;
public:
    explicit Binding(const Faces& faces){active=faces.empty()?nullptr:&faces;}
    ~Binding(){active=old_;}
    Binding(const Binding&)=delete;
};
}
