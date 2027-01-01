#pragma once
#include "story_patch.h"
#include <optional>
namespace pal4::story {
struct Condition {
    int global{-1},local{-1},value{};
    std::string cmp;
    template<class Globals,class Read> bool matches(const Globals& globals,const Read& read)const{
        const int n=global>=0?globals.at(global):read(local);
        if(cmp=="eq")return n==value;
        if(cmp=="ne")return n!=value;
        if(cmp=="lt")return n<value;
        return n>=value;
    }
};
struct Node {
    std::string key,owner,module,entry;
    bool chain{};
    bool skipAnchor{};
    std::string afterNode;
    Edit anchor;
    std::optional<Edit> resume;
    std::vector<Condition> conditions;
    std::vector<Json> program;
    std::map<std::string,std::size_t> labels;
    enum class Phase { before,around,after } phase{Phase::around};
    unsigned checkpointSchema{1};
    Json migrations=Json::array();
    std::string fingerprint;
};
inline bool SameAnchor(const Node& a,const Node& b){
    return a.module==b.module && a.entry==b.entry && a.anchor.name==b.anchor.name &&
        a.anchor.expected==b.anchor.expected &&
        (a.anchor.occurrence<0 || b.anchor.occurrence<0 || a.anchor.occurrence==b.anchor.occurrence);
}
inline constexpr std::uint64_t postMarker=0x8000;
struct NodeProgram {std::vector<Node> entries;};
}
