    // Keep the editable panel in the strip between the minimap and party
    // portraits. Projection, pointer conversion and layout share design units;
    // labels in world space are independent of the panel's anchor.
    static constexpr float panelLeft=260.f;
    static constexpr float panelWidth=426.f;
    std::vector<Button> controls()const{
        std::vector<Button> out{{12,10,238,spec.at("title").get<std::string>()+(expanded?"  [-]":"  [+]"),Cmd::toggle}};
        auto add=[&](float x,float y,float w,std::string t,Cmd cmd,int capacity=0){
            out.push_back({x,y,w,std::move(t),cmd,capacity});
        };
        if(!expanded)return out;
        if(edit()){
            add(12,134,88,portable::i18n::Tr("vkmod.room.paste"),Cmd::paste);add(104,134,88,portable::i18n::Tr("vkmod.room.clear"),Cmd::clear);
            add(196,134,135,page==Page::chat?portable::i18n::Tr("vkmod.room.send"):page==Page::relay?portable::i18n::Tr("vkmod.room.relay_pick"):portable::i18n::Tr("vkmod.room.confirm"),Cmd::confirm);
            add(335,134,88,portable::i18n::Tr("vkmod.room.cancel"),Cmd::cancel);
        }else if(page==Page::size){
            for(int n=2;n<=8;n++)add(12+80.f*((n-2)%4),94+46.f*((n-2)/4),79,portable::i18n::Trf("vkmod.room.players",{std::to_string(n)}),Cmd::choose,n);
            add(252,140,79,portable::i18n::Tr("vkmod.room.cancel"),Cmd::cancel);
        }else if(!wire.active()){
            add(12,84,130,portable::i18n::Tr("vkmod.room.create"),Cmd::create);
            add(145,84,130,portable::i18n::Tr("vkmod.room.join"),Cmd::join);
            if(options.lan)add(278,84,139,relayHost.empty()?portable::i18n::Tr("vkmod.room.relay_self"):portable::i18n::Tr("vkmod.room.direct"),Cmd::relay);
        }else if(!wire.connected())add(12,84,120,portable::i18n::Tr("vkmod.room.stop"),Cmd::leave);
        else{
            if(wire.hosting())add(12,84,152,portable::i18n::Tr("vkmod.room.copy"),Cmd::copy);
            add(wire.hosting()?166.f:12.f,84,87,portable::i18n::Tr("vkmod.room.chat"),Cmd::chat);
            add(wire.hosting()?255.f:102.f,84,125,wire.hosting()?portable::i18n::Tr("vkmod.room.close"):portable::i18n::Tr("vkmod.room.leave"),Cmd::leave);
        }
        return out;
    }
    void append(std::string_view part){
        if(page==Page::relay){
            if(part.size()+draft.size()>15 || part.find_first_not_of("0123456789.")!=part.npos){
                draft.clear();status(portable::i18n::Tr("vkmod.room.ip"));return;
            }
            draft.append(part);return;
        }
        if(part.size()>480 || draft.size()+part.size()>480)return;
        if(page==Page::join){
            for(char c:part){
                if(c==' '||c=='\t'||c=='\r'||c=='\n'||c=='-')continue;
                if(c>='a' && c<='z')c=char(c-'a'+'A');
                if(c<33 || c>126 || draft.size()>=21){status(portable::i18n::Tr("vkmod.room.check"));return;}
                draft+=c;
            }
        }else draft.append(part);
    }
    void click(Cmd cmd,int n=0){
        try{
            notice.clear();
            switch(cmd){
            case Cmd::toggle:expanded=!expanded;change(Page::home);break;
            case Cmd::relay:
                if(!wire.active() && options.lan){
                    if(relayHost.empty())change(Page::relay);
                    else relayHost.clear();
                }
                break;
            case Cmd::create:change(Page::size);break;
            case Cmd::choose:
                if(evaluate(n,"").at("capacity")!=true)throw std::runtime_error("room.capacity");
                if(relayHost.empty())wire.host(options,n,SDL_GetTicks64());
                else wire.hostVia(options,n,SDL_GetTicks64(),relayHost);
                change(Page::home);break;
            case Cmd::join:change(Page::join);break;
            case Cmd::paste:{
                char* s=SDL_GetClipboardText();
                if(s){if(page==Page::join || page==Page::relay)draft.clear();append(s);SDL_free(s);}
                break;
            }
            case Cmd::clear:draft.clear();break;
            case Cmd::copy:
                if(wire.hosting())status(SDL_SetClipboardText(wire.code().c_str())==0?portable::i18n::Tr("vkmod.room.copied"):portable::i18n::Tr("vkmod.room.copy_failed"));
                break;
            case Cmd::chat:if(wire.peers().empty())status(portable::i18n::Tr("vkmod.room.wait"));else change(Page::chat);break;
            case Cmd::confirm:
                if(page==Page::join){
                    auto code=normalize(draft);if(code.empty()){status(portable::i18n::Tr("vkmod.room.enter"));break;}
                    if(relayHost.empty())wire.join(options,code,SDL_GetTicks64());
                    else wire.joinVia(options,code,SDL_GetTicks64(),relayHost);
                }else if(page==Page::relay){
                    if(!options.lan || wire.active() || !relayAddress(draft)){
                        status(portable::i18n::Tr("vkmod.room.check_ip"));break;
                    }
                    relayHost=draft;
                }else if(page==Page::chat){
                    if(!wire.send(SDL_GetTicks64(),draft,[this](const auto& t){return valid(t);})){
                        status(portable::i18n::Tr("vkmod.room.check_msg"));break;
                    }
                }
                change(Page::home);break;
            case Cmd::cancel:change(Page::home);break;
            case Cmd::leave:stop();status(portable::i18n::Tr("vkmod.room.left"));break;
            default:break;
            }
        }catch(const std::exception&){stop();status(portable::i18n::Tr("vkmod.room.failed"));}
    }
    bool event(const SDL_Event& e,SDL_Window* window){
        if(e.type==SDL_APP_WILLENTERBACKGROUND || (e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_FOCUS_LOST)){
            focused=visible=false;held.clear();mouseHeld=false;change(Page::home);
            if(e.type==SDL_APP_WILLENTERBACKGROUND)stop();
            return false;
        }
        if(e.type==SDL_APP_DIDENTERFOREGROUND || (e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_FOCUS_GAINED))
            focused=true;
        if(e.type==SDL_FINGERUP && held.erase(e.tfinger.fingerId))return true;
        if(e.type==SDL_FINGERMOTION && held.contains(e.tfinger.fingerId))return true;
        if(e.type==SDL_MOUSEBUTTONUP && e.button.button==SDL_BUTTON_LEFT && mouseHeld){mouseHeld=false;return true;}
        if(!visible || !window || revision!=contentRevision)return false;
        const bool finger=e.type==SDL_FINGERDOWN;
        const bool mouse=e.type==SDL_MOUSEBUTTONDOWN && e.button.button==SDL_BUTTON_LEFT && e.button.which!=SDL_TOUCH_MOUSEID;
        if(finger || mouse){
            int width=0,height=0;SDL_GetWindowSize(window,&width,&height);
            if(width<=0 || height<=0)return false;
            auto dims=overlay->ViewportSize();float scale=std::min(dims[1]/600.f,dims[0]/800.f);
            if(scale<=0)return false;
            auto x=dims[0]*(finger?e.tfinger.x:float(e.button.x)/width)/scale-panelLeft;
            auto y=dims[1]*(finger?e.tfinger.y:float(e.button.y)/height)/scale;
            for(auto& b:controls())if(x>=b.x && x<b.x+b.w && y>=b.y && y<b.y+43){
                if(finger)held.insert(e.tfinger.fingerId);else mouseHeld=true;
                click(b.cmd,b.capacity);return true;
            }
        }
        if(!edit())return false;
        if(e.type==SDL_KEYDOWN){
            const auto key=e.key.keysym.sym;
            if(key==SDLK_BACKSPACE)backspace(draft);
            else if(!e.key.repeat){
                if(key==SDLK_ESCAPE || key==SDLK_AC_BACK)click(Cmd::cancel);
                else if(key==SDLK_RETURN || key==SDLK_KP_ENTER)click(Cmd::confirm);
                else if(key==SDLK_v && (e.key.keysym.mod&KMOD_CTRL))click(Cmd::paste);
            }
            return true;
        }
        if(e.type==SDL_TEXTINPUT){append(e.text.text);return true;}
        return e.type==SDL_TEXTEDITING || e.type==SDL_KEYUP ||
            (e.type>=SDL_MOUSEMOTION && e.type<=SDL_MOUSEWHEEL) ||
            (e.type>=SDL_FINGERDOWN && e.type<=SDL_FINGERMOTION) ||
            e.type==SDL_CONTROLLERBUTTONDOWN || e.type==SDL_CONTROLLERBUTTONUP;
    }
    void draw(){
        overlay->Clear();
        auto [w,h]=overlay->ViewportSize();float s=std::min(h/600.f,w/800.f);
        if(s<=0)return;
        auto screenText=[&](float x,float y,float width,const std::string& text,float alpha=1.f){
            OverlayRectangle r{x*s,y*s,(x+width)*s,(y+40)*s};
            overlay->Text("systemBold",text,r,r,alpha,s*1.05f);
        };
        auto label=[&](float x,float y,float width,const std::string& text){
            screenText(panelLeft+x,y,std::min(width,panelWidth-x),text);
        };
        for(const auto& b:controls())label(b.x,b.y+6,b.w,"["+b.text+"]");
        Tick now=SDL_GetTicks64();
        if(expanded){
            if(edit()){
                if(page==Page::relay){
                    label(12,54,410,portable::i18n::Tr("vkmod.room.privacy"));
                }else label(12,54,410,page==Page::join?
                    (relayHost.empty()?portable::i18n::Tr("vkmod.room.invite"):portable::i18n::Trf("vkmod.room.relay_invite",{relayHost})):portable::i18n::Tr("vkmod.room.chat_hint"));
                auto tail=draft;
                while(!tail.empty() && overlay->MeasureText("systemBold",tail+"|",s*1.05f)>(panelWidth-12)*s){
                    auto i=1u;while(i<tail.size() && (tail[i]&0xc0)==0x80)i++;tail.erase(0,i);
                }
                label(12,96,720,tail+"|");
            }else if(page==Page::size)label(12,55,410,relayHost.empty()?portable::i18n::Tr("vkmod.room.capacity"):portable::i18n::Trf("vkmod.room.relay_capacity",{relayHost}));
            else if(!wire.active() && !relayHost.empty())label(12,53,410,portable::i18n::Trf("vkmod.room.offline_relay",{relayHost}));
            else if(!wire.active())label(12,53,560,options.lan?portable::i18n::Tr("vkmod.room.private"):portable::i18n::Tr("vkmod.room.local"));
            else if(!wire.connected())label(12,53,290,portable::i18n::Tr("vkmod.room.connect"));
            else label(12,53,650,std::string(relayHost.empty()?"":portable::i18n::Tr("vkmod.room.relay"))+(wire.hosting()?portable::i18n::Tr("vkmod.room.host"):portable::i18n::Tr("vkmod.room.member"))+spec.at("prefix").get<std::string>()+
                display(wire.self())+"   "+std::to_string(wire.peers().size()+1)+"/"+std::to_string(wire.capacity()));
        }
        if(now<until)label(12,191,680,notice);
        if(lease.owner && lease.owner->game_camera){
            auto c=lease.owner->game_camera->RenderPose(float(w)/h,0,GameCameraFit::preserve_vertical_widescreen);
            for(auto& [id,a]:avatars){
                auto dot=[&](const V& d){return (a.pos[0]-c.eye[0])*d[0]+(a.pos[1]+75.f-c.eye[1])*d[1]+(a.pos[2]-c.eye[2])*d[2];};
                float z=dot(c.at);
                if(z<=c.nearPlane || z>=c.farPlane || c.viewWindow[0]<=0 || c.viewWindow[1]<=0)continue;
                float x=w*(.5f+.5f*dot(c.right)/(z*c.viewWindow[0]));
                float y=h*(.5f-.5f*dot(c.up)/(z*c.viewWindow[1]));
                if(x>0 && x<w && y>0 && y<h)screenText(x/s-56,y/s-20,155,a.tag,.92f);
            }
        }
        float y=465;
        for(auto i=lines.rbegin();i!=lines.rend() && now-i->first<10000 && y>=221;++i){
            std::vector<std::string> wrapped{""};std::size_t n=0;
            for(char ch:i->second){
                if((ch&0xc0)!=0x80 && ++n>25){wrapped.emplace_back();n=1;}
                wrapped.back()+=ch;
            }
            for(auto j=wrapped.rbegin();j!=wrapped.rend() && y>=221;++j){screenText(185,y,610,*j);y-=30;}
        }
        if(overlay->Pending())overlay->Render();
    }
