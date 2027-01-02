    std::vector<mounts::Vehicle> candidatesOwned;
    std::string service,title,accept;
    std::array<std::string,4> roles;
    unsigned rider{},pick{},page{},kind{};
    bool choosing{},opened{},confirmed{},listed{};
    float selectHoverX{-1},selectHoverY{-1};
    static constexpr Box selectPanel{260,116,340,352};
    static constexpr Box enterSelect{625,126,171,48},leftSelect{278,128,65,44},rightSelect{519,128,65,44},
        applySelect{445,411,146,46},prevSelect{272,411,83,46},nextSelect{359,411,82,46};
    void selectLoad(){
        service.clear();choosing=opened=confirmed=listed=false;candidatesOwned.clear();
        const auto source=GetContent("control/scene");if(!source)return;
        auto spec=ReadSceneControl(source->text);
        if(!spec.contains("carrier"))return;
        const auto& c=spec.at("carrier");service=source->package;kind=c.at("type").get<unsigned>();
        title=c.at("title").get<std::string>();accept=c.at("confirm").get<std::string>();
    }
    void selectSync(portable::ChapterHost& h,bool active,sdl_game::RmlChapterSystemPresentation* menu){
        if(service.empty())return;
        bool show=false;
        if(menu && active && focused && h.players.Prepared()){
            const auto p=menu->Observe();show=p.selected==1 && p.visibleRoleCards;
        }
        if(!show){choosing=opened=confirmed=listed=false;return;}
        if(!choosing){
            if(!overlay)overlay=rmlui::CreateDrawOverlayView(context,root,reader,[](const auto& fn){fn();},
                rmlui::BitmapSizing::explicit_scale);
            for(unsigned i=0;i<4;i++){
                const auto& member=h.players.Slots()[i];
                roles[i]=member.inventory_enabled?member.name:"";
            }
            rider=h.players.Leader();pick=page=0;
            candidatesOwned=mounts::available(h,kind);
            // Save snapshots can still carry CP936. Normalize the display copy
            // before adding UTF-8 selection markers, never the owned instance.
            for(auto& item:candidatesOwned)item.name=rmlui::EquipmentDisplayText(h.equipment_catalog,item.id,"EA_NAME",item.name);
            choosing=true;
        }
    }
    static Box selectionRow(unsigned i){return {272,174+45.f*i,316,44};}
    bool selectEvent(const SDL_Event& e,SDL_Window* window,const Token& token){
        if(!choosing || !focused || revision!=contentRevision || !overlay)return false;
        if(e.type==SDL_KEYDOWN && e.key.keysym.sym==SDLK_ESCAPE && !e.key.repeat && opened){
            opened=false;captured.insert(token);return true;
        }
        const bool touch=e.type==SDL_FINGERDOWN;
        if(!touch && e.type!=SDL_MOUSEBUTTONDOWN)return false;
        int w=1,h=1;if(!touch)SDL_GetWindowSize(window,&w,&h);
        const Surface s(overlay->ViewportSize());if(!(s.s>0) || w<=0 || h<=0)return false;
        const auto x=((touch?e.tfinger.x:float(e.button.x)/w)*s.w-s.x)/s.s;
        const auto y=((touch?e.tfinger.y:float(e.button.y)/h)*s.h-s.y)/s.s;
        if(enterSelect.has(x,y))opened=!opened;
        else if(!opened)return false;
        else if(leftSelect.has(x,y)||rightSelect.has(x,y)){
            for(unsigned n=0;n<4;++n){
                rider=(rider+(leftSelect.has(x,y)?3:1))%4;
                if(!roles[rider].empty())break;
            }
            confirmed=listed=false;page=0;
        }else if(prevSelect.has(x,y)||nextSelect.has(x,y)){
            unsigned count=unsigned(candidatesOwned.size()+4)/5;
            if(count)page=(page+(prevSelect.has(x,y)?count-1:1))%count;
            confirmed=listed=false;
        }else if(applySelect.has(x,y)){
            if(listed && pick<candidatesOwned.size()){
                mounts::choice[{service,rider}]=candidatesOwned[pick].id;confirmed=true;
                log<<"scene/control equipped carrier role="<<rider<<" id="<<candidatesOwned[pick].id<<std::endl;
            }
        }else{
            unsigned row=0;while(row<5 && !selectionRow(row).has(x,y))++row;
            if(row>=5){
                // Consume blank interior too: the original character controls
                // behind the modal must not receive either half of this click.
                if(!selectPanel.has(x,y))return false;
            }else {pick=5*page+row;listed=pick<candidatesOwned.size();confirmed=false;}
        }
        captured.insert(token);return true;
    }
    void drawSelect(){
        if(!choosing || !overlay || !focused || revision!=contentRevision)return;
        Surface s(overlay->ViewportSize());if(!(s.s>0))return;
        overlay->Clear();
        // Rml colours are premultiplied. Geometry and text use exactly the
        // same Surface transform as selectEvent, including letterboxing.
        auto& manager=context.GetRenderManager();
        manager.PrepareRender(context.GetDimensions());
        auto quad=[&](Box b,Rml::ColourbPremultiplied color){
            auto r=s.rect(b);Rml::Mesh mesh;
            Rml::MeshUtilities::GenerateQuad(mesh,{r[0],r[1]},{r[2]-r[0],r[3]-r[1]},color,{0,0},{1,1});
            auto geometry=manager.MakeGeometry(std::move(mesh));geometry.Render({});
        };
        const auto button=[&](Box b,bool selected=false){
            const bool hover=b.has(selectHoverX,selectHoverY);
            quad(b,selected?Rml::ColourbPremultiplied{36,105,107,230}:
                 hover?Rml::ColourbPremultiplied{35,82,93,225}:Rml::ColourbPremultiplied{18,51,64,215});
        };
        button(enterSelect,opened);
        if(opened){
            quad(selectPanel,{10,27,38,235});
            quad({267,122,326,2},{65,145,147,220});
            button(leftSelect);button(rightSelect);
            quad({350,128,163,45},{18,51,64,215});
            for(unsigned j=0;j<5;++j){
                const auto i=5*page+j;
                if(i<candidatesOwned.size())button(selectionRow(j),listed && pick==i);
            }
            button(prevSelect);button(nextSelect);button(applySelect,confirmed);
        }
        manager.ResetState();
        auto write=[&](Box b,const std::string& msg){
            // Keep logical hit rectangles intact while giving text an inset.
            b.x+=8;b.w-=16;
            auto r=s.rect(b);float factor=1.f;
            const float width=overlay->MeasureText("system",msg,s.s);
            if(width>0 && width>r[2]-r[0])factor=(r[2]-r[0])/width;
            overlay->Text("system",msg,r,r,1.f,s.s*factor);
        };
        write(enterSelect,opened?portable::i18n::Tr("vkmod.companion.close"):"[ "+title+" ]");
        if(opened){
            write(leftSelect,"[ < ]");write(rightSelect,"[ > ]");write({350,128,163,45},roles.at(rider));
            auto it=mounts::choice.find({service,rider});
            if(candidatesOwned.empty())write(selectionRow(0),portable::i18n::Tr("vkmod.companion.unowned"));
            for(unsigned j=0;j<5;++j){
                auto i=5*page+j;if(i>=candidatesOwned.size())break;
                const auto& v=candidatesOwned[i];
                write(selectionRow(j),std::string(listed && pick==i?"> ":"  ")+v.name+
                    (it!=mounts::choice.end() && it->second==v.id?portable::i18n::Tr("vkmod.companion.active"):""));
            }
            write(prevSelect,portable::i18n::Tr("vkmod.companion.prev"));write(nextSelect,portable::i18n::Tr("vkmod.companion.more"));write(applySelect,confirmed?portable::i18n::Tr("vkmod.companion.selected"):accept);
        }
        if(overlay->Pending())overlay->Render();
    }
