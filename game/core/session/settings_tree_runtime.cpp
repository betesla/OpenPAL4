#include "core/session/settings_tree_runtime.h"
#include <stdexcept>

namespace pal4::portable {
std::uint32_t ChapterSettingsTreeRuntime::Head(std::size_t offset){return 0x80000000u+static_cast<std::uint32_t>(offset);}
std::size_t ChapterSettingsTreeRuntime::Offset(std::uint32_t head)const{
    if(head<0x80000000u || !trees_.contains(head-0x80000000u))throw std::invalid_argument("foreign settings tree head");
    return head-0x80000000u;
}
void ChapterSettingsTreeRuntime::ConstructTree(DialogManagerState& state,std::size_t offset,DialogTreeKind kind){
    if((state_ && state_!=&state) || (offset!=116u && offset!=132u && offset!=148u && offset!=164u) ||
       ((offset==116u)!=(kind==DialogTreeKind::Extended)) || !trees_.insert(offset).second)
        throw std::invalid_argument("settings tree construction identity");
    state_=&state;state.SetWord(offset+4u,Head(offset));state.SetWord(offset+12u,0u);
    auto& globals=offset==116u?primary_:collections_;
    if(!globals.references)globals.nil_node=offset==116u?0x90000001u:0x90000002u;
    ++globals.references;
}
void ChapterSettingsTreeRuntime::DestroyTree(DialogManagerState& state,std::size_t offset){
    if(&state!=state_ || !trees_.contains(offset))throw std::invalid_argument("foreign settings tree destruction");
    if(&snapshot_.State()==&state)snapshot_.ClearTree(state,offset);
    trees_.erase(offset);state.SetWord(offset+4u,0u);state.SetWord(offset+12u,0u);
    auto& globals=offset==116u?primary_:collections_;
    if(!--globals.references)globals.nil_node=0u;
}
void ChapterSettingsTreeRuntime::CleanupArray(DialogManagerState& state,std::size_t offset){
    if(&state!=state_ || offset!=180u)throw std::invalid_argument("foreign settings story array");
    state.SetWord(184u,0u);state.SetWord(188u,0u);state.SetWord(192u,0u);
}
void ChapterSettingsTreeRuntime::Reset(DialogManagerState& state){
    if(&state!=state_ || trees_.size()!=4u)throw std::logic_error("settings trees not constructed");
    snapshot_.Reset(state);
}
std::uint32_t ChapterSettingsTreeRuntime::NodeWord(std::uint32_t node,std::size_t offset){
    const auto tree=Offset(node);if(offset!=0u)throw std::invalid_argument("unsupported settings tree node field");
    return snapshot_.FirstNode(*state_,tree);
}
void ChapterSettingsTreeRuntime::SetNodeWord(std::uint32_t,std::size_t,std::uint32_t){throw std::logic_error("unsupported primary settings tree mutation");}
void ChapterSettingsTreeRuntime::FreeSubtree(DialogManagerState&,std::uint32_t){throw std::logic_error("unsupported primary settings tree subtree");}
void ChapterSettingsTreeRuntime::FirstElement(DialogManagerState&){throw std::logic_error("unsupported primary settings tree iteration");}
std::uint32_t ChapterSettingsTreeRuntime::NextNode(std::uint32_t node){return snapshot_.NextNode(node,false);}
void ChapterSettingsTreeRuntime::DeleteNode(DialogManagerState&,std::uint32_t){throw std::logic_error("unsupported primary settings tree deletion");}
std::uint32_t ChapterSettingsTreeRuntime::FreeMemory(std::uint32_t token){
    if(!token)return 0u;
    if(token==0x90000001u || token==0x90000002u)return 0u;
    if(state_ && token==state_->Word(184u))return 0u;
    const auto offset=Offset(token);trees_.erase(offset);return 0u;
}
std::uint32_t ChapterSettingsTreeRuntime::FirstElementAt(DialogManagerState& state,std::size_t offset){
    if(&state!=state_ || !trees_.contains(offset))throw std::invalid_argument("foreign settings tree");
    return snapshot_.FirstNode(state,offset);
}
void ChapterSettingsTreeRuntime::DeleteRange(DialogManagerState& state,std::size_t offset,std::uint32_t first,std::uint32_t last){
    if(&state!=state_ || !trees_.contains(offset) || last!=Head(offset) || first!=snapshot_.FirstNode(state,offset))
        throw std::invalid_argument("foreign settings tree range");
    snapshot_.ClearTree(state,offset);
}
void ChapterSettingsTreeRuntime::ClearRange(DialogManagerState& state,std::size_t offset,std::uint32_t first,std::uint32_t last){DeleteRange(state,offset,first,last);}
void ChapterSettingsTreeRuntime::DestroyTreeOnException(DialogManagerState& state,std::size_t offset){if(trees_.contains(offset))DestroyTree(state,offset);}
}
