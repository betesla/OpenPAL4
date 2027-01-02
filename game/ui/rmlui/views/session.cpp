#include "original_font_source.h"
#include "ui/rmlui/views/session.h"
#include "rmlui_i18n.h"
#include "ui/rmlui/views/viewport.h"
#include "layout_ownership.h"
#include "ui/rmlui/views/viewport_layers.h"
#include "sequence_layers.h"
#include "ui/game/ui_sequence.h"
#include "core/resources/game_path.h"
#include <RmlUi/Core.h>
#include <RmlUi/Core/Elements/ElementFormControl.h>
#include <RmlUi/Core/Elements/ElementFormControlSelect.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <sstream>
#include <utility>
#include <cctype>

namespace pal4::rmlui {
std::string EscapeText(std::string_view value) {
    std::string result;
    for (char ch : value) {
        switch(ch) {
        case '&': result += "&amp;"; break;
        case '<': result += "&lt;"; break;
        case '>': result += "&gt;"; break;
        case '"': result += "&quot;"; break;
        default: result += ch;
        }
    }
    return result;
}
Session::Session(Rml::Context& context,std::string asset_root) : context_(context),asset_root_(std::move(asset_root)) {
    if(asset_root_.empty())return;
    if(asset_root_.back()!='/')asset_root_+='/';
    auto read=[&](const std::string& name) {
        std::string data;
        if(!Rml::GetFileInterface()->LoadFile(asset_root_+name,data))throw std::runtime_error("missing generated UI resource: "+name);
        return data;
    };
    auto catalog=[&](const std::string& name,auto callback) {
        std::istringstream input(read(name));std::string line;
        while(std::getline(input,line)) {
            if(!line.empty() && line.back()=='\r')line.pop_back();
            auto tab=line.find('\t');
            if(tab==line.npos)throw std::runtime_error("invalid generated UI catalog: "+name);
            callback(line.substr(0,tab),line.substr(tab+1));
        }
    };
    catalog("sprites.txt",[&](const auto& name,const auto& path){sprites_[name]=asset_root_+path;});
    catalog("sequences.txt",[&](const auto& name,const auto& path){
        auto definition=portable::ParseUiSequence(read(path));
        if(definition.name!=name)throw std::runtime_error("UI sequence catalog name mismatch");
        sequences_[name]=std::make_shared<portable::UiSequencePlayback>(std::move(definition));
    });
}
Session::~Session() { CloseAll(); }
std::shared_ptr<const portable::SourceFontMetrics> Session::SourceMetrics(std::string_view name,int size)const{
    if(asset_root_.empty())return {};
    std::string catalog;if(!Rml::GetFileInterface()->LoadFile(asset_root_+"font-metrics.txt",catalog))return {};
    const auto lower=[](std::string value){std::transform(value.begin(),value.end(),value.begin(),[](unsigned char c){return char(std::tolower(c));});return value;};
    std::istringstream input(catalog);std::string line;const auto key=lower(std::string(name))+":"+std::to_string(size);
    while(std::getline(input,line)){
        if(!line.empty()&&line.back()=='\r')line.pop_back();const auto tab=line.find('\t');
        if(tab==line.npos)throw std::runtime_error("invalid source font metrics catalog");
        if(lower(line.substr(0,tab))!=key)continue;
        const auto path=line.substr(tab+1);if(!path.starts_with("fonts/")||path.find("..")!=path.npos||path.find(':')!=path.npos)throw std::runtime_error("invalid source font metrics member");
        return OriginalFontSources::LoadMetrics(asset_root_+path);
    }
    return {};
}
void Session::Open(std::string key, const std::string& path) {
    LoadPage(std::move(key),path,true);
}
void Session::OpenHidden(std::string key, const std::string& path) {
    LoadPage(std::move(key),path,false);
}
void Session::LoadPage(std::string key, const std::string& path, bool show) {
    if (key.empty() || pages_.contains(key)) throw std::invalid_argument("duplicate/empty UI page key");
    // Converted layouts retain their original Windows filename casing.
    const auto resolved = portable::ResolveOriginalPath(path).generic_string();
    auto* document = context_.LoadDocument(resolved);
    if (!document) throw std::runtime_error("cannot load RML page: " + path);
    Page page{document,{}};
    auto visit = [&](auto&& self, Rml::Element& node) -> void {
        auto name = node.GetAttribute<Rml::String>("data-name", "");
        if (!name.empty() && !page.controls.emplace(name, &node).second)
            throw std::runtime_error("ambiguous original control name: " + name);
        for (int i=0;i<node.GetNumChildren();++i) self(self, *node.GetChild(i));
    };
    try {
        visit(visit, *document);
        detail::ApplyDocumentI18n(*document);
        if(auto* p=portable::quality::active;p&&!p->viewport.pages.empty()){
            auto name=resolved.substr(resolved.find_last_of("/\\")+1);
            if(const auto dot=name.rfind('.');dot!=name.npos)name.resize(dot);
            for(char& c:name)if(c>='A'&&c<='Z')c=char(c+32);
            if(auto* canvas=document->GetElementById("canvas"))canvas->SetAttribute("data-viewport-page",name);
        }
        Layout(page);
        for (auto id : {Rml::EventId::Click, Rml::EventId::Change, Rml::EventId::Keydown})
            document->AddEventListener(id, this);
        if(show)document->Show();
        pages_.emplace(std::move(key),std::move(page));
    } catch (...) { document->Close(); throw; }
}
void Session::Close(std::string_view key) {
    const std::string owned_key(key);
    const auto found = pages_.find(owned_key);
    if (found==pages_.end()) return;
    auto* document=found->second.document;
    for (auto id : {Rml::EventId::Click, Rml::EventId::Change, Rml::EventId::Keydown})
        document->RemoveEventListener(id,this);
    document->Close();
    pages_.erase(found);
    std::erase_if(events_,[&owned_key](const UiEvent& e){ return e.layout==owned_key; });
}
void Session::CloseAll() { while(!pages_.empty()) Close(pages_.begin()->first); }
void Session::Layout(Page& page) {
    context_.SetDensityIndependentPixelRatio(UiViewport(width_,height_).Scale());
    auto* canvas=page.document->GetElementById("canvas");
    if(!canvas) throw std::runtime_error("RML document missing design canvas");
    // Canvas geometry, anchoring and page composition are authored in RML/RCSS.
    // Signed placement is optional, independent of a particular page or mod.
    detail::ApplyView(*page.document,*canvas,page.controls,width_,height_);
}
void Session::Resize(int width,int height) {
    if(width<=0 || height<=0) throw std::invalid_argument("invalid UI viewport");
    width_=width;height_=height;
    context_.SetDimensions({width,height});
    for(auto& [key,page]:pages_) Layout(page);
}
Rml::ElementDocument& Session::Document(std::string_view page) {
    return *pages_.at(std::string(page)).document;
}
Rml::Element& Session::Element(std::string_view page,std::string_view control) {
    return *pages_.at(std::string(page)).controls.at(std::string(control));
}
Rml::Element& Session::UseManualControl(std::string_view page,std::string_view control) {
    auto& old=Element(page,control);auto replacement=Document(page).CreateElement("div");
    for(const auto& [name,value]:old.GetAttributes())replacement->SetAttribute(name,value);
    replacement->RemoveAttribute("type");replacement->SetClass("input",false);
    auto* result=old.GetParentNode()->InsertBefore(std::move(replacement),&old);
    auto retired=old.GetParentNode()->RemoveChild(&old);
    pages_.at(std::string(page)).controls.at(std::string(control))=result;
    return *result;
}
std::size_t Session::ControlCount(std::string_view page) const {
    return pages_.at(std::string(page)).controls.size();
}
Rml::Element& Session::CopyControl(std::string_view key,std::string_view source,std::string_view name,std::string_view parent) {
    auto& page=pages_.at(std::string(key));
    if(name.empty()||page.controls.contains(std::string(name)))throw std::invalid_argument("duplicate/empty dynamic control name");
    auto& target=Element(key,parent);
    auto& prototype=Element(key,source);
    auto copy=prototype.Clone();
    // A clone keeps inline styles but loses selectors keyed by its old
    // data-name/id. Preserve the authored box (including percentages) and
    // local typography before assigning its new identity. Do not freeze
    // computed pixels, inherited styles or visibility/interaction states.
    using Property=Rml::PropertyId;
    for(auto id:{Property::Position,Property::Left,Property::Top,Property::Right,Property::Bottom,
                 Property::Width,Property::Height,Property::ZIndex,
                 Property::FontFamily,Property::FontSize}){
        if(const auto* value=prototype.GetLocalProperty(id))copy->SetProperty(id,*value);
    }
    // Original widget children are separate logical controls. Keep sprite and
    // content descendants, but do not duplicate their source identities.
    const auto prune=[&](auto&& self,Rml::Element& node)->void{
        node.RemoveAttribute("id");
        for(int i=node.GetNumChildren()-1;i>=0;--i){auto* child=node.GetChild(i);
            if(!child->GetAttribute<Rml::String>("data-name","").empty())node.RemoveChild(child);else self(self,*child);
        }
    };prune(prune,*copy);copy->SetAttribute("data-name",std::string(name));
    // A prototype's authored position must not pin its runtime-created rows.
    if(copy->HasAttribute("data-viewport-old-left"))
        detail::ViewBox(*copy,portable::quality::Placement{},0.f,false);
    copy->SetClass("chosen",false);
    for(const char* state:{"hover","focus","active","disabled"})copy->SetPseudoClass(state,false);
    auto* result=target.AppendChild(std::move(copy));
    page.controls.emplace(std::string(name),result);return *result;
}
void Session::ReparentControl(std::string_view key,std::string_view name,std::string_view parent) {
    auto& child=Element(key,name);auto& target=Element(key,parent);
    for(auto* node=&target;node;node=node->GetParentNode())if(node==&child)throw std::invalid_argument("cyclic dynamic control parent");
    auto* previous=child.GetParentNode();if(!previous)throw std::invalid_argument("dynamic control has no parent");
    if(previous!=&target)target.AppendChild(previous->RemoveChild(&child));
}
void Session::SetPageVisible(std::string_view page,bool visible) {
    if(visible) Document(page).Show(); else Document(page).Hide();
}
void Session::SetVisible(std::string_view page,std::string_view control,bool visible) {
    Element(page,control).SetProperty("display",visible?"block":"none");
}
void Session::SetEnabled(std::string_view page,std::string_view control,bool enabled) {
    auto& element=Element(page,control);
    element.SetPseudoClass("disabled",!enabled);
    if(auto* entry=dynamic_cast<Rml::ElementFormControl*>(element.QuerySelector(".entry")))entry->SetDisabled(!enabled);
}
void Session::SetText(std::string_view page,std::string_view control,std::string_view value) {
    auto& element=Element(page,control);
    if(element.IsClassSet("input")){SetValue(page,control,value);return;}
    auto* target=element.QuerySelector(".content");
    if(!target) throw std::invalid_argument("control has no text presentation");
    target->SetInnerRML(EscapeText(value));
}
void Session::SetValue(std::string_view page,std::string_view control,std::string_view value) {
    auto* entry=dynamic_cast<Rml::ElementFormControl*>(Element(page,control).QuerySelector(".entry"));
    if(!entry)throw std::invalid_argument("not an editable UI control");
    entry->SetValue(std::string(value));
}
std::string Session::GetValue(std::string_view page,std::string_view control) {
    auto* entry=dynamic_cast<Rml::ElementFormControl*>(Element(page,control).QuerySelector(".entry"));
    if(!entry)throw std::invalid_argument("not an editable UI control");
    return entry->GetValue();
}
void Session::SetOptions(std::string_view page,std::string_view control,const std::vector<ListRow>& options) {
    auto& element=Element(page,control);
    if(!element.IsClassSet("select"))throw std::invalid_argument("not a select UI control");
    auto* select=dynamic_cast<Rml::ElementFormControlSelect*>(element.QuerySelector(".entry"));
    if(!select)throw std::invalid_argument("missing select entry");
    select->RemoveAll();
    for(const auto& option:options) {
        std::string markup;for(const auto& cell:option.cells)markup+=EscapeText(cell)+" ";
        select->Add(markup,option.key,-1,option.enabled);
    }
}
void Session::SetVariant(std::string_view page,std::string_view control,unsigned value) {
    Rml::ElementList variants;Element(page,control).QuerySelectorAll(variants,"[data-variant]");
    const auto key=std::to_string(value);unsigned matches{};
    for(auto* variant:variants)matches+=variant->GetAttribute<Rml::String>("data-variant","")==key;
    if(matches!=1)throw std::invalid_argument("authored variant must identify exactly one value: page="+std::string(page)+
        " control="+std::string(control)+" value="+key+" matches="+std::to_string(matches)+" variants="+std::to_string(variants.size()));
    for(auto* variant:variants)variant->SetClass("variant-active",variant->GetAttribute<Rml::String>("data-variant","")==key);
}
void Session::SetImage(std::string_view page,std::string_view control,std::string_view path) {
    auto& element=Element(page,control);
    if(detail::LayoutOwns(element,"image"))return;
    auto* image=element.QuerySelector(".normal");
    if(!image) {
        auto created=Document(page).CreateElement("img");
        created->SetClassNames("sprite normal");
        image=element.AppendChild(std::move(created));
    }
    image->SetAttribute("src",std::string(path));
}
void Session::SetProgress(std::string_view page,std::string_view control,float progress) {
    if(!std::isfinite(progress)) throw std::invalid_argument("invalid UI progress");
    auto* fill=Element(page,control).QuerySelector(".progress-fill");
    if(!fill) throw std::invalid_argument("not a progress control");
    fill->SetProperty("width",std::to_string(std::clamp(progress,0.f,1.f)*100)+"%");
}
void Session::SetOpacity(std::string_view page,std::string_view control,float value) {
    if(!std::isfinite(value)) throw std::invalid_argument("invalid UI opacity");
    Element(page,control).SetProperty("opacity",std::to_string(std::clamp(value,0.f,1.f)));
}
void Session::SetRectangle(std::string_view page,std::string_view control,std::array<float,4> box) {
    for(float value:box) if(!std::isfinite(value)) throw std::invalid_argument("invalid UI rectangle");
    if(box[2]<0 || box[3]<0) throw std::invalid_argument("negative UI dimensions");
    auto& element=Element(page,control);
    const char* names[]{"left","top","width","height"};
    for(unsigned i=0;i<4;++i) detail::SetGeometryProperty(element,names[i],box[i]);
}
void Session::SetRows(std::string_view page,std::string_view control,const std::vector<ListRow>& rows) {
    auto& element=Element(page,control);
    if(!element.IsClassSet("list")) throw std::invalid_argument("not a list control");
    std::string content;
    for(std::size_t i=0;i<rows.size();++i) {
        const auto& row=rows[i];
        content+="<button class=\"row\" data-row=\""+std::to_string(i)+"\" data-key=\""+EscapeText(row.key)+"\""+(row.enabled?"":" disabled=\"disabled\"")+">";
        for(const auto& cell:row.cells) content+="<span>"+EscapeText(cell)+"</span> ";
        content+="</button>";
    }
    // Keep frame/skin layers; replace only dynamic list content.
    auto* target=element.QuerySelector(".list-content");
    if(!target) {
        auto created=Document(page).CreateElement("div");
        created->SetClassNames("list-content");
        target=element.AppendChild(std::move(created));
    }
    target->SetInnerRML(content);
}
void Session::SelectRow(std::string_view page,std::string_view control,int row) {
    Rml::ElementList elements;
    Element(page,control).QuerySelectorAll(elements,".row");
    if(row < -1 || row>=static_cast<int>(elements.size())) throw std::out_of_range("UI row selection");
    for(std::size_t i=0;i<elements.size();++i) elements[i]->SetClass("chosen",static_cast<int>(i)==row);
}
void Session::Focus(std::string_view page,std::string_view control) { Element(page,control).Focus(true); }
void Session::AdvanceTime(float seconds) {
    if(!std::isfinite(seconds)||seconds<0)throw std::invalid_argument("invalid UI elapsed time");
    // Reuse the tested original shared playback policy, including large-step
    // and finite-loop behavior. Gameplay/dialogue clocks remain game-owned.
    const auto paint=[&](const std::string& key,const std::string& name,Rml::Element& element,
                         const char* layer_name,portable::UiSequencePlayback& playback,std::size_t frame){
        auto* layer=detail::OwnedSequenceLayer(element,layer_name);
        if(layer&&detail::SelectSequenceFrame(*layer,frame))return;
        if(detail::LayoutOwns(element,"image"))return;
        const auto& source=playback.Definition().frames.at(frame);
        const auto& image=sprites_.at("set:"+source.imageset+" image:"+source.image);
        if(std::string_view(layer_name)=="normal"){SetImage(key,name,image);return;}
        if(!layer){auto created=Document(key).CreateElement("img");created->SetClassNames("sprite hover");
            layer=element.InsertBefore(std::move(created),detail::OwnedContent(element));element.SetClass("has-hover",true);}
        if(layer->GetTagName()!="img")throw std::invalid_argument("sequence layer needs authored frames or an image");
        layer->SetAttribute("src",image);
    };
    const auto sequence=[&](Rml::Element& element,const char* attribute)->portable::UiSequencePlayback*{
        const auto name=element.GetAttribute<Rml::String>(attribute,"");if(name.empty())return nullptr;
        const auto found=sequences_.find(name);
        if(found==sequences_.end())throw std::runtime_error("missing UI sequence: "+name);
        return found->second.get();
    };
    struct Hover {std::string key,name;Rml::Element* element;portable::UiSequencePlayback* playback;};
    std::vector<Hover> hover;
    for(auto& [key,page]:pages_)for(auto& [name,element]:page.controls){
        if(auto* playback=sequence(*element,"data-sequence")){
            const auto frame=playback->Advance(seconds);paint(key,name,*element,"normal",*playback,frame);}
        if(auto* playback=sequence(*element,"data-hover-sequence")){
            playback->Advance(seconds);hover.push_back({key,name,element,playback});}
    }
    // Button drawHover reads the final shared state after all updateSelf calls;
    // StaticSequence instead caches its image during its own update above.
    for(const auto& binding:hover)paint(binding.key,binding.name,*binding.element,"hover",*binding.playback,binding.playback->FrameIndex());
}
const portable::UiSequenceFrame* Session::HoverSequenceFrame(std::string_view page,std::string_view control)const{
    const auto* element=pages_.at(std::string(page)).controls.at(std::string(control));
    const auto name=element->GetAttribute<Rml::String>("data-hover-sequence","");
    if(name.empty())return nullptr;
    const auto& sequence=*sequences_.at(name);
    return &sequence.Definition().frames.at(sequence.FrameIndex());
}
std::vector<UiEvent> Session::DrainEvents() { return std::exchange(events_,{}); }
void Session::ProcessEvent(Rml::Event& event) {
    UiEvent value;
    auto* target=event.GetTargetElement();
    for(auto* p=target;p;p=p->GetParentNode()) {
        if(p->IsPseudoClassSet("disabled")) return;
        if(value.row<0) {
            value.row=p->GetAttribute<int>("data-row",-1);
            if(value.row>=0) value.value=p->GetAttribute<Rml::String>("data-key","");
        }
        const auto name=p->GetAttribute<Rml::String>("data-name","");
        if(!name.empty() && value.control.empty())value.control=name;
    }
    if(value.control.empty()) return;
    for(const auto& [key,page]:pages_) if(target->GetOwnerDocument()==page.document) { value.layout=key;break; }
    if(value.layout.empty()) return;
    value.type=event.GetType();
    if(event.GetId()==Rml::EventId::Change) {
        value.value=event.GetParameter<Rml::String>("value","");
    } else if(event.GetId()==Rml::EventId::Keydown) {
        value.value=std::to_string(event.GetParameter<int>("key_identifier",0));
    }
    events_.push_back(std::move(value));
}
} // namespace pal4::rmlui
