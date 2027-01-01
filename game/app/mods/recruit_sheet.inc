    // Page 0: original summary. Page 1: growth. Following pages: five arts each.
    static constexpr Box profileButton{602,378,192,46};
    unsigned sheetPage{};
    bool openSheet(float x,float y){
        const auto* c=ActiveParty().companion(recruit);
        if(!c || !c->sheet || !profileButton.has(x,y))return false;
        resetGear();
        sheetPage=(sheetPage+1)%unsigned(2+(c->sheet->arts.size()+4)/5);
        return true;
    }
    template<class Label> bool drawSheet(const Companion& c,const PartyCharacter& a,const Label& label){
        if(!c.sheet)return false;
        if(wardrobe || sheetPage>=2+(c.sheet->arts.size()+4)/5)sheetPage=0;
        label(profileButton,!sheetPage?"[ 属性成长 ]":sheetPage==1?"[ 特技档案 ]":
            5*(sheetPage-1)<c.sheet->arts.size()?"[ 更多特技 ]":"[ 返回概况 ]");
        if(!sheetPage)return false;
        using std::to_string;
        auto line=[&](int n,const std::string& s){label({278,170.f+32.f*n,321,32},s);};
        if(sheetPage==1){
            auto t=c.traits();
            const int luck=std::max(1,c.luck+c.bonus(5)+c.clothing(6)+(c.armed?c.weaponLuck:0));
            const int spirit=std::max(1,c.spirit+c.bonus(6)+c.clothing(7)+(c.armed?c.weaponSpirit:0));
            auto pct=[](float v){return std::to_string(int(std::round(v*100.f)))+"%";};
            line(0,a.name+"  等级 "+to_string(c.level));
            line(1,c.level<99 && c.levels.contains(c.level)?"升级还需 "+to_string(c.levels.at(c.level).xp-c.xp):"已满级");
            line(2,"速 "+to_string(a.speed)+"  运 "+to_string(luck)+"  灵 "+to_string(spirit));
            line(3,"集气 "+to_string(t.gain)+"  暴击 "+pct(t.rates[0])+"  格挡 "+pct(t.rates[1]));
            line(4,"五灵  /  吸收");
            constexpr const char* names[]{"水","火","雷","风","土"};
            for(int i=0;i<5;++i)line(i+5,std::string(names[i])+" "+to_string(std::bit_cast<int>(t.elements[i]))+"  /  "+pct(t.extract[i+1]));
        }else{
            auto start=5*(sheetPage-2);
            for(unsigned i=0;i<5 && start+i<c.sheet->arts.size();++i){
                const auto& art=c.sheet->arts[start+i];
                auto power=c.scaling.contains(art.skill)?" "+to_string(int(std::round(c.scale(art.skill)*100.f)))+"%":"";
                line(2*i,art.name+"  气"+to_string(art.cost)+(c.rage<art.cost?" 不足":"")+power);
                line(2*i+1,"  "+art.target);
            }
        }
        return true;
    }
