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
            add(12,134,88,"粘贴",Cmd::paste);add(104,134,88,"清空",Cmd::clear);
            add(196,134,135,page==Page::chat?"发送消息":page==Page::relay?"选择中继":"确认加入",Cmd::confirm);
            add(335,134,88,"取消",Cmd::cancel);
        }else if(page==Page::size){
            for(int n=2;n<=8;n++)add(12+80.f*((n-2)%4),94+46.f*((n-2)/4),79,std::to_string(n)+"人",Cmd::choose,n);
            add(252,140,79,"取消",Cmd::cancel);
        }else if(!wire.active()){
            add(12,84,130,"创建房间",Cmd::create);
            add(145,84,130,"加入房间",Cmd::join);
            if(options.lan)add(278,84,139,relayHost.empty()?"自架中继":"改回直连",Cmd::relay);
        }else if(!wire.connected())add(12,84,120,"取消连接",Cmd::leave);
        else{
            if(wire.hosting())add(12,84,152,"复制邀请码",Cmd::copy);
            add(wire.hosting()?166.f:12.f,84,87,"聊天",Cmd::chat);
            add(wire.hosting()?255.f:102.f,84,125,wire.hosting()?"关闭房间":"离开房间",Cmd::leave);
        }
        return out;
    }
    void append(std::string_view part){
        if(page==Page::relay){
            if(part.size()+draft.size()>15 || part.find_first_not_of("0123456789.")!=part.npos){
                draft.clear();status("只接受完整 IPv4，不含端口");return;
            }
            draft.append(part);return;
        }
        if(part.size()>480 || draft.size()+part.size()>480)return;
        if(page==Page::join){
            for(char c:part){
                if(c==' '||c=='\t'||c=='\r'||c=='\n'||c=='-')continue;
                if(c>='a' && c<='z')c=char(c-'a'+'A');
                if(c<33 || c>126 || draft.size()>=21){status("请检查邀请码");return;}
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
                if(wire.hosting())status(SDL_SetClipboardText(wire.code().c_str())==0?"邀请码已复制，请勿公开":"复制失败");
                break;
            case Cmd::chat:if(wire.peers().empty())status("等待好友加入");else change(Page::chat);break;
            case Cmd::confirm:
                if(page==Page::join){
                    auto code=normalize(draft);if(code.empty()){status("请输入20位邀请码");break;}
                    if(relayHost.empty())wire.join(options,code,SDL_GetTicks64());
                    else wire.joinVia(options,code,SDL_GetTicks64(),relayHost);
                }else if(page==Page::relay){
                    if(!options.lan || wire.active() || !relayAddress(draft)){
                        status("请核对中继 IPv4");break;
                    }
                    relayHost=draft;
                }else if(page==Page::chat){
                    if(!wire.send(SDL_GetTicks64(),draft,[this](const auto& t){return valid(t);})){
                        status("检查内容、发送频率或房间人数");break;
                    }
                }
                change(Page::home);break;
            case Cmd::cancel:change(Page::home);break;
            case Cmd::leave:stop();status("已离开房间");break;
            default:break;
            }
        }catch(const std::exception&){stop();status("操作失败，请检查设置与网络");}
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
                    label(12,54,410,"中继 IPv4:47462 · 运营者可见 IP");
                }else label(12,54,410,page==Page::join?
                    (relayHost.empty()?"20位邀请码":"中继 "+relayHost+" · 邀请码"):"聊天（最多120字）");
                auto tail=draft;
                while(!tail.empty() && overlay->MeasureText("systemBold",tail+"|",s*1.05f)>(panelWidth-12)*s){
                    auto i=1u;while(i<tail.size() && (tail[i]&0xc0)==0x80)i++;tail.erase(0,i);
                }
                label(12,96,720,tail+"|");
            }else if(page==Page::size)label(12,55,410,relayHost.empty()?"房间人数（含房主），点选即创建":"中继 "+relayHost+" · 点人数创建");
            else if(!wire.active() && !relayHost.empty())label(12,53,410,"离线 · 中继 "+relayHost+":47462");
            else if(!wire.active())label(12,53,560,options.lan?"离线 · 私网（好友可见地址）":"离线 · 仅本机");
            else if(!wire.connected())label(12,53,290,"正在连接…");
            else label(12,53,650,std::string(relayHost.empty()?"":"中继 ")+(wire.hosting()?"房主 ":"成员 ")+spec.at("prefix").get<std::string>()+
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
