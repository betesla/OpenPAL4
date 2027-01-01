venue::Repertoire table;
bool inRoom{};
int prompt{-1};
void clearPanel(){
    if(inRoom){
        for(const auto& [key,s]:catalog.all())if(s.interaction.contains("roster"))
            ui::scenePanels.erase({s.owner,key});
        ui::scenePan={};inRoom=false;table={};prompt=-1;
    }
}
void tell(ChapterHost& h,const std::string& text){
    if(h.interaction_hints)h.interaction_hints->ShowMessage(text,.52f,.15f,4.f);
    h.trace<<"venue notice "<<text<<std::endl;
}
void menu(const SceneSpec& s){
    auto& labels=ui::scenePanels[{s.owner,s.key}];
    labels.clear();
    const auto& j=s.interaction;
    if(!table.invited){
        labels["0"]=table.nearNpc?"月桂":"花间宴";
        return;
    }
    labels["15"]="离席";
    if(!stage){
        labels["0"]=table.nearest<0?"找席位":"入座"+std::to_string(table.nearest+1);
        labels["1"]=table.guest<0?"邀客":j.at("guests").at(table.guest).at("name").get<std::string>();
        return;
    }
    if(selection.reserved){
        labels["0"]="付款";labels["1"]="撤回";labels["2"]="核对";
        return;
    }
    if(selection.playing){
        labels["0"]=stage->timeline.paused()?"继续":"暂停";
        labels["1"]="撒钱";labels["2"]=table.closing?"确认停":"停曲";labels["3"]="账单";
        if(table.closing)labels["4"]="取消停";
    }else if(table.song>=0){
        for(int i=0;i<6;++i)labels[std::to_string(i)]=
            std::string(table.picks&(1u<<i)?"+":"")+table.member(j,i).at("name").get<std::string>();
        labels["6"]="换批";labels["7"]="核价";labels["8"]="选曲";
    }else{
        for(unsigned i=0;i<j.at("songs").size();++i)labels[std::to_string(i)]=j.at("songs")[i].at("name").get<std::string>();
        labels["8"]="起身";
    }
    if(table.guest>=0 && !table.away(j,selection.playing)){
        labels["9"]="闲聊";labels["10"]="评曲";labels["11"]="对饮";
        if(table.song<0)labels["12"]=table.pledged?"留席":"邀舞";
    }
    labels["13"]=table.full?"饮酒":"斟酒";
    labels["14"]=table.audience?"舞台":"席间";
}
template<class Match> void nearby(ChapterHost& h,const Match& matches){
    if(stage)return;
    const auto& pos=h.players.Slots().at(h.players.Leader()).position;
    for(const auto& [key,s]:catalog.all()){
        const auto& j=s.interaction;
        if(!j.contains("roster"))continue;
        if(!matches(s)){
            ui::scenePanels.erase({s.owner,key});
            if(table.key==key){table={};prompt=-1;}
            continue;
        }
        if(!table.key.empty() && table.key!=key)continue;
        inRoom=true;table.key=key;
        const float radius=j.at("near").get<float>();
        table.nearNpc=false;
        const auto& npc=j.at("npc").get_ref<const std::string&>();
        if(h.scene_npcs)for(const auto& n:h.scene_npcs->States())if(n.name==npc && n.active){
            table.nearNpc=std::hypot(n.position[0]-pos[0],n.position[2]-pos[2])<=radius;
            break;
        }
        table.nearest=-1;
        float distance=radius;
        int i=0;
        for(const auto& mat:j.at("seats")){
            const auto d=std::hypot(mat[0].get<float>()-pos[0],mat[2].get<float>()-pos[2]);
            if(d<distance && std::abs(mat[1].get<float>()-pos[1])<=85){table.nearest=i;distance=d;}
            ++i;
        }
        const int next=table.nearNpc?100:table.nearest;
        if(prompt!=next || !ui::scenePanels.contains({s.owner,key})){
            prompt=next;menu(s);
            if(next>=0)tell(h,table.nearNpc?j.at("intro").get<std::string>():"中央席 · 点击花间宴入座");
        }
    }
}
#include "chapter_timeline_blocking.inc"
void seatView(ChapterHost& h,const SceneSpec& s,bool show=false){
    auto viewSpec=table.instantiate(s,show);
    auto center=s.interaction.at("stage").get<ScenePoint>();
    blocking(s,viewSpec,show,center);
    enter(h,viewSpec,!show,show);
    stage->table=true;
    stage->audience=table.audience;
    ui::scenePan={table.audience,0,0};
    stage->target=center;
    stage->target[1]+=40;
    if(!show)stage->chosen=table.picks;
    stage->sample();
}
void finishSong(ChapterHost& h,const SceneSpec& s){
    table.song=-1;table.picks=0;table.closing=false;
    selection.playing=false;
    seatView(h,s);menu(s);tell(h,"曲终 · 请再点一曲");
}
void tableAction(ChapterHost& h,const SceneSpec& s,const SceneCommand& cmd){
    auto* wallet=venue::live;
    if(table.key!=s.key || !wallet || wallet->host!=&h || wallet->revision!=contentRevision)return;
    const auto& j=s.interaction;
    const int button=cmd.value;
    const auto& labels=ui::scenePanels.at({s.owner,s.key});
    if(!labels.contains(std::to_string(button)))return;
    if(cmd.operation=="stop"){stop();return;}
    if(cmd.operation!="choice")return;
    const auto notice=[&](const std::string& text){tell(h,text);};
    const auto summary=[&](){
        std::string names;
        for(int i=0;i<6;++i)if(table.picks&(1u<<i))names+=table.member(j,i).at("name").get<std::string>()+" ";
        return names+"共"+std::to_string(table.price(j))+"金";
    };
    if(!table.invited){
        table.invited=true;
        notice(j.at("intro").get<std::string>()+" 请走近中央两桌。");
    }else if(!stage){
        if(button==1){
            const auto& guests=j.at("guests");
            if(++table.guest==int(guests.size()))table.guest=-1;
            table.pledged=false;
            notice(table.guest<0?"送客":guests.at(table.guest).at("name").get<std::string>()+" · 同席，点名字换人");
        }else if(table.nearest>=0){
            table.seat=table.nearest;
            seatView(h,s);
            notice("请选择曲目 · 随机抽取六人");
        }else notice("请走到中央楼梯正对的两桌席边。");
    }else if(selection.reserved){
        if(button==0){
            const int cost=wallet->held;
            seatView(h,s,true);
            selection.reserved=false;selection.playing=true;table.paid+=cost;
            notice("开舞 · 已付"+std::to_string(cost)+"金");
        }else if(button==1){wallet->release();selection.reserved=false;}
        else notice(summary());
    }else if(button==14){
        table.audience=!table.audience;stage->audience=table.audience;ui::scenePan={table.audience,0,0};stage->sample();
    }else if(button>=9){
        if(stage->timeline.paused()){notice("请先继续演出");return;}
        if(stage->gesture>=0)return;
        stage->together=false;
        if(button==12){
            table.pledged=!table.pledged;
            notice(table.pledged?"说好了，若抽到我，就上台为你舞一曲。":"那就不去抽签了，陪你看舞。");
        }else if(button==9 || button==10){
            const auto& guest=j.at("guests").at(table.guest);
            notice(guest.at("name").get<std::string>()+" · "+guest.at("lines").at(button-9).get<std::string>());
            stage->gesture=3;
        }else if(!table.full && button==11)notice("杯里空了，先斟一杯吧。");
        else{
            stage->together=button==11;
            stage->gesture=table.full?0:1;
            table.full=!table.full;
            notice(table.full?"酒已斟满":"请。");
        }
        stage->began=stage->timeline.seconds();
    }else if(selection.playing){
        if(button==0)stage->control({s.key,stage->timeline.paused()?"resume":"pause",0});
        else if(button==1){
            if(stage->timeline.paused() || stage->gesture>=0)return;
            const int amount=j.at("tip").get<int>();
            if(wallet->reserve(s.owner,"tip:"+std::to_string(table.tips),amount) && wallet->confirm()){
                table.tips+=amount;stage->gesture=2;stage->began=stage->timeline.seconds();
                notice("已赏"+std::to_string(table.tips)+"金");
            }else notice("余钱不足");
        }else if(button==2){
            if(table.closing){finishSong(h,s);return;}
            table.closing=true;
        }else if(button==4)table.closing=false;
        else notice("曲费"+std::to_string(table.paid)+" · 赏"+std::to_string(table.tips)+
                    " · 余"+std::to_string(wallet->balance?wallet->balance():0)+"金");
    }else if(button==8){
        if(table.song<0){
            stage->retire();stage.reset();view.reset();ui::scenePan={};table.seat=-1;prompt=-1;
        }else{table.song=-1;table.picks=0;seatView(h,s);}
    }else if(table.song<0 || button==6){
        if(table.song<0)table.song=button;
        table.draw(j);seatView(h,s);notice("点名字选一至五人 · 换批保留已选");
    }else if(button==7){
        if(!table.picks){notice("请先点选舞者");return;}
        selection.reserved=wallet->reserve(s.owner,"song:"+std::to_string(table.song)+":"+std::to_string(table.picks),table.price(j));
        notice(summary()+(selection.reserved?" · 确认付款？":" · 余钱不足"));
    }else if(button>=0 && button<6){
        const auto next=table.picks^(1u<<button);
        if(std::popcount(next)>5){notice("最多五人");return;}
        stage->chosen=table.picks=next;
        notice(table.member(j,button).at("name").get<std::string>()+" "+
               std::to_string(table.member(j,button).at("price").get<int>())+"金 · 共"+
               std::to_string(table.price(j))+"金");
    }
    menu(s);
}
