    std::string recruit;
    bool expanded{};
#include "app/mods/recruit_scene.inc"
#include "app/mods/recruit_wardrobe.inc"
#include "app/mods/recruit_atlas.inc"
#include "app/mods/recruit_sheet.inc"
    static constexpr Box fieldRecruit{603,121,192,46};
    static constexpr Box recruitMenu[3]{{602,174,192,46},{602,225,192,46},{602,276,192,46}};
    void syncRecruit(portable::ChapterHost& h,bool active){
        if(recruit.empty())sheetPage=0;
        recruit.clear();
        if(!active || !h.application_states || !h.players.Prepared() ||
           h.application_states->CurrentStateId().value_or(0)!=1 || !h.controller.State().enabled ||
           !h.scene_ui.hud_visible || !h.free_movement){expanded=false;cancelCast();resetGear();return;}
        const auto& guests=h.players.BattleLineup().guests;
        if(guests.size()!=1 || !ActiveParty().companion(guests.front())){cancelCast();resetGear();previousMap.clear();return;}
        for(const auto& actor:ActiveParty().scene())if(actor.id==guests.front())recruit=actor.id;
        if(recruit.empty()){cancelCast();resetGear();previousMap.clear();return;}
        const auto* profile=ActiveParty().companion(recruit);
        visitField(h,*profile);
        try{visitGear(h,*profile);}
        catch(const std::exception& e){message=portable::i18n::Tr("vkmod.companion.failed");previewGear.clear();log<<"companion equipment rejected "<<e.what()<<std::endl;}
        syncArmorNames(h.equipment_catalog);
        if(!recruit.empty() && !overlay)
            overlay=rmlui::CreateDrawOverlayView(context,root,reader,[](const auto& draw){draw();},
                rmlui::BitmapSizing::explicit_scale);
    }
    void changeRecruit(unsigned mode){
        if(!mode){expanded=!expanded;if(!expanded){sheetPage=0;resetGear();}return;}
        auto& live=ActiveParty();
        const auto* c=live.companion(recruit);if(!c)return;
        auto previous=live;
        try{
            const auto count=mode==1?(c->limit==5?3u:c->limit+1):c->limit;
            const auto seat=mode==2?(c->slot+1)%count:std::min(count-1,c->slot);
            const auto lead=mode==3?!c->leading:c->leading;
            live.configureCompanion(recruit,count,seat,lead);
            CommitPartyProgress();
            log<<"companion control "<<recruit<<" seats="<<count<<" slot="<<seat<<" leader="<<lead<<std::endl;
        }catch(const std::exception& e){
            live=std::move(previous);log<<"companion change rejected "<<e.what()<<std::endl;
        }
    }
    bool canCast()const{
        auto* c=ActiveParty().companion(recruit);
        return c && c->leading && !c->field.clip.empty() && ActiveParty().find(recruit)->hp>0;
    }
    bool recruitEvent(const SDL_Event& e,SDL_Window* window,const Token& token){
        if(recruit.empty() || !overlay || !focused || revision!=contentRevision)return false;
        if(e.type==SDL_KEYDOWN){
            if(e.key.keysym.sym==SDLK_F6 && !e.key.repeat && canCast()){requestCast=true;captured.insert(token);return true;}
            if(e.key.repeat || (e.key.keysym.mod & (KMOD_CTRL|KMOD_SHIFT|KMOD_ALT|KMOD_GUI)) ||
                e.key.keysym.sym<SDLK_F7 || e.key.keysym.sym>SDLK_F9)return false;
            changeRecruit(unsigned(e.key.keysym.sym-SDLK_F7+1));expanded=true;
        }else{
            const bool touch=e.type==SDL_FINGERDOWN;
            if(!touch && e.type!=SDL_MOUSEBUTTONDOWN)return false;
            int w=1,h=1;
            if(!touch)SDL_GetWindowSize(window,&w,&h);
            const Surface s(overlay->ViewportSize());
            if(!(s.s>0) || w<=0 || h<=0)return false;
            const float x=((touch?e.tfinger.x:float(e.button.x)/w)*s.w-s.x)/s.s;
            const float y=((touch?e.tfinger.y:float(e.button.y)/h)*s.h-s.y)/s.s;
            if(!wardrobe && skillIcon.has(x,y) && canCast())requestCast=true;
            else if(fieldRecruit.has(x,y))changeRecruit(0);
            else if(expanded && openSheet(x,y)){}
            else if(expanded && ActiveParty().companion(recruit) && ActiveParty().companion(recruit)->armory && gearHit(x,y)){}
            else{
                if(!expanded)return false;
                unsigned i=0;while(i<3 && !recruitMenu[i].has(x,y))++i;
                if(i==3)return false;
                changeRecruit(i+1);
            }
        }
        captured.insert(token);return true;
    }
    void drawRecruit(){
        if(recruit.empty() || !overlay || !focused || revision!=contentRevision)return;
        const auto* c=ActiveParty().companion(recruit);
        const auto actor=ActiveParty().find(recruit);
        if(!actor || !c)return;
        Surface s(overlay->ViewportSize());if(!(s.s>0))return;
        overlay->Clear();
        const auto label=[&](Box b,const std::string& t){
            const auto r=s.rect(b);overlay->Text("system",t,r,r,1.f,s.s);
        };
        const bool illustrated=drawAtlas(s,*c,*actor);
        if(!illustrated){
            label(fieldRecruit,"[ "+actor->name+" Lv."+std::to_string(c->level)+" ]");
            if(canCast() && !wardrobe)label(skillIcon,portable::i18n::Tr("vkmod.companion.spell"));
        }
        if(expanded){
            label(recruitMenu[0],portable::i18n::Trf("vkmod.companion.deploy",{std::to_string(c->limit)}));
            label(recruitMenu[1],portable::i18n::Trf("vkmod.companion.slot",{std::to_string(c->slot+1)}));
            label(recruitMenu[2],c->leading?portable::i18n::Tr("vkmod.companion.reset"):portable::i18n::Tr("vkmod.companion.lead"));
            drawGear(*c,label);
            if(illustrated)label({226,159,39,32},std::to_string(c->level));
            if(!drawSheet(*c,*actor,label) && !wardrobe){
            label({304,174,297,46},portable::i18n::Trf("vkmod.companion.hp",{std::to_string(actor->hp),std::to_string(actor->max_hp)}));
            label({304,225,297,46},portable::i18n::Trf("vkmod.companion.mp",{std::to_string(actor->mp),std::to_string(c->rage)}));
            label({304,276,297,46},portable::i18n::Trf("vkmod.companion.xp",{std::to_string(c->xp)}));
            label({304,327,297,46},c->armed?c->weaponName:portable::i18n::Tr("vkmod.companion.unarmed"));
            label({304,377,297,46},portable::i18n::Trf("vkmod.companion.stats",{std::to_string(actor->attack),std::to_string(actor->defense)}));
            }
        }
        if(overlay->Pending())overlay->Render();
    }
