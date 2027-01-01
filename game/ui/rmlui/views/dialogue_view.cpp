#include "ui/rmlui/views/dialogue_view.h"
#include "ui/rmlui/views/session.h"
#include "ui/rmlui/views/font_metrics.h"
#include "ui/rmlui/views/original_image.h"
#include "ui/game/dialog.h"
#include "ui/game/dialog_layout.h"
#include <RmlUi/Core.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <stdexcept>
namespace pal4::rmlui {
namespace {
class Dialogue final:public portable::DialogueView {
    Rml::Context& context_;
    std::string root_;
    Session session_;
    portable::DialogAssets assets_;
    portable::DialogFontMetrics metrics_;
    std::uint64_t revision_=std::numeric_limits<std::uint64_t>::max(),generation_{},id_{};
    bool opened_{},presented_{true};
    static std::string Colour(std::uint32_t argb){char value[10]{};std::snprintf(value,sizeof(value),"#%08x",(argb<<8)|(argb>>24));return value;}
    void Open(){
        const auto viewport=context_.GetDimensions();session_.Resize(viewport.x,viewport.y);
        session_.Open("dialogue",root_+"/layouts/ScenarioDialog.rml");opened_=true;
        auto& edit=session_.Element("dialogue","EditDialog");
        edit.SetInnerRML("");edit.SetProperty("overflow","hidden");edit.SetProperty("pointer-events","none");
        edit.SetProperty("font-kerning","none");
        const auto& style=assets_.Style();
        edit.SetProperty("font-size",std::to_string(style.font_size)+"dp");
        const auto family="pal4-"+edit.GetAttribute<Rml::String>("data-font","dialog_simsun");
        metrics_=FontMetrics(family,int(std::lround(style.font_size)));
        session_.SetPageVisible("dialogue",presented_);
    }
    void Rectangle(const char* control,const std::array<float,4>& rect){
        // ScenarioDialog::Layout returns coordinates local to each original
        // parent (edit/indicator in panel, portrait in root), not screen pixels.
        session_.SetRectangle("dialogue",control,{rect[0],rect[1],rect[2]-rect[0],rect[3]-rect[1]});
    }
    void Text(const portable::DialogView& view){
        const auto source=portable::DecodeDialogUtf8At(view.display_text,"dialogue");
        if(source.size()!=view.characters || view.page_start>view.shown || view.shown>view.page_end || view.page_end>source.size())throw std::invalid_argument("invalid dialogue view range");
        const std::u32string_view page(source.data()+view.page_start,view.page_end-view.page_start);
        std::vector<portable::DialogTextNode> nodes;
        for(const auto& node:view.text_nodes){const auto begin=std::max(node.begin,view.page_start),end=std::min(node.end,view.page_end);if(begin<end)nodes.push_back({begin-view.page_start,end-view.page_start});}
        const auto parts=portable::LayoutDialogNodes(metrics_,page,nodes,view.text_rect[2]-view.text_rect[0]-view.font_extent-5,true);
        std::string markup;
        for(const auto& part:parts){
            if(part.line_break || part.begin==part.end)continue;
            const auto begin=part.begin+view.page_start,end=part.end+view.page_start;
            for(const auto& run:view.text_runs){
                const auto start=std::max<std::size_t>(run.begin,begin),stop=std::min<std::size_t>({run.end,end,view.shown});
                if(start>=stop)continue;
                const auto x=part.x+metrics_.extent(std::u32string_view(source).substr(begin,start-begin));
                const auto y=1+part.line*(metrics_.line_spacing+assets_.Style().line_space);
                markup+="<span style=\"position:absolute;display:block;white-space:pre;margin:0;padding:0;left:"+std::to_string(x)+"dp;top:"+std::to_string(y)+"dp;line-height:"+std::to_string(metrics_.line_spacing)+"dp;color:"+Colour(run.color)+";\">"+
                    EscapeText(portable::EncodeDialogUtf8(std::u32string_view(source).substr(start,stop-start)))+"</span>";
            }
        }
        session_.Element("dialogue","EditDialog").SetInnerRML(markup);
    }
public:
    Dialogue(Rml::Context& context,std::string root,portable::UiReader reader)
        :context_(context),root_(std::move(root)),session_(context,root_),assets_(std::move(reader)){}
    void Prepare(portable::DialogServices& dialogue) override{
        const auto view=dialogue.View();if(!view.visible){Close();return;}
        if(!opened_)Open();
        if(!view.configured){
            const auto source=portable::DecodeDialogUtf8At(view.display_text,"dialogue");
            const auto parts=portable::LayoutDialogNodes(metrics_,source,view.text_nodes,view.text_rect[2]-view.text_rect[0]-view.font_extent-5,true);
            const auto pages=portable::PaginateDialogNodes(metrics_.line_spacing,parts,view.characters,view.text_rect[3]-view.text_rect[1]);
            if(!dialogue.ConfigureRich(view.generation,view.id,pages,metrics_.extent(U"AA")))throw std::runtime_error("RmlUi dialogue layout rejected");
        }else if(!view.typing)throw std::logic_error("RmlUi dialogue requires the shared rich layout");
    }
    bool Draw(portable::DialogServices& dialogue,float elapsed) override{
        if(!std::isfinite(elapsed)||elapsed<0)throw std::invalid_argument("invalid dialogue UI delta");
        Prepare(dialogue);const auto view=dialogue.View();if(!view.visible || !presented_)return false;
        const auto viewport=context_.GetDimensions();session_.Resize(viewport.x,viewport.y);
        if(revision_!=view.revision || generation_!=view.generation || id_!=view.id){
            Rectangle("EditDialog",view.text_rect);Rectangle("ImgClick",view.click_rect);
            const bool mirror=!view.portrait.member.empty()&&!view.portrait_left;
            session_.SetImage("dialogue","ScenarioDialog",DialogueBackgroundUri(assets_.Style().background,mirror));
            session_.SetVisible("dialogue","ImgPortrait",!view.portrait.member.empty());
            if(!view.portrait.member.empty()){
                Rectangle("ImgPortrait",view.portrait_rect);
                session_.SetImage("dialogue","ImgPortrait",OriginalImageUri(view.portrait,mirror));
            }
            Text(view);revision_=view.revision;generation_=view.generation;id_=view.id;
        }
        session_.AdvanceTime(elapsed);context_.Update();context_.Render();return true;
    }
    void Close() override{
        if(!opened_)return;
        session_.Close("dialogue");opened_=false;generation_=id_=0;revision_=std::numeric_limits<std::uint64_t>::max();
    }
    void SetPresented(bool value) override {
        presented_=value;if(opened_)session_.SetPageVisible("dialogue",value);
    }
};
}
std::unique_ptr<portable::DialogueView> CreateDialogueView(Rml::Context& context,std::string root,portable::UiReader reader){
    return std::make_unique<Dialogue>(context,std::move(root),std::move(reader));
}
}
