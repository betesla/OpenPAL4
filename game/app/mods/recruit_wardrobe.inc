    static constexpr Box gearButton{602,327,192,46};
    static constexpr Box candidates[6]{{285,118,300,44},{285,164,300,44},{285,210,300,44},
                                       {285,256,300,44},{285,302,300,44},{285,348,300,44}};
    static constexpr Box cycleGear{285,397,148,46},applyGear{439,397,146,46};
    bool wardrobe{},nextGear{},takeGear{};
    unsigned currentSlot{},selectedSeq{};
    std::string previewGear,message;
    static bool plain(const portable::EquipmentInventorySaveEntry& a,const portable::EquipmentInventorySaveEntry& b){
        auto same=[](const auto& x,const auto& y){
            return x.core==y.core && x.rates==y.rates && x.attack==y.attack && x.react==y.react &&
                   x.extract==y.extract && x.elements==y.elements;
        };
        return a.definition==b.definition && a.type==b.type && a.skill==b.skill && same(a.stats,b.stats) &&
            a.archive_texts==b.archive_texts && a.archive_reserved_words==b.archive_reserved_words &&
            std::equal(a.fields.begin(),a.fields.end(),b.fields.begin(),b.fields.end(),
                [](const auto& x,const auto& y){return x.name==y.name && x.type==y.type && x.value==y.value;});
    }
#include "app/mods/recruit_forge.inc"
    void resetGear(){
        wardrobe=false;nextGear=takeGear=false;currentSlot=selectedSeq=0;message.clear();previewGear.clear();
    }
    void visitGear(portable::ChapterHost& h,const Companion& c){
        if(!expanded || !wardrobe || !c.armory || !h.player_equipment){resetGear();return;}
        if(!nextGear && !takeGear && !previewGear.empty())return;
        const bool cycle=std::exchange(nextGear,false),wear=std::exchange(takeGear,false);
        if(!currentSlot){
            previewGear=c.armed?"卸下佩剑":"佩戴 "+c.weaponName;
            if(wear){
                Party next=ActiveParty();
                next.dress(recruit,0,c.armed?0:c.weaponId);
                adoptGear(next);previewGear.clear();
            }
            return;
        }
        auto& equipment=*h.player_equipment;
        auto& stock=equipment.Stock();
        const auto saved=stock.CaptureSaveState();
        std::vector<std::pair<unsigned,unsigned>> options{{0,0}};
        std::map<unsigned,CompanionForge> forged;
        for(const auto& item:saved.instances){
            auto it=c.armory->find(item.definition);
            if(it==c.armory->end() || !it->second.fits(currentSlot,c.level) || equipment.IsEquipped(item.sequence))continue;
            if(c.sheet && !it->second.traits.valid())continue;
            if(!plain(item,stock.SaveDefinition(item.definition))){
                CompanionForge f;
                if(!c.sheet || !asForge(stock,item,f))continue;
                forged.emplace(item.sequence,f);
            }
            options.emplace_back(item.sequence,item.definition);
        }
        auto found=std::find_if(options.begin(),options.end(),[&](const auto& v){return v.first==selectedSeq;});
        if(found==options.end()){
            selectedSeq=0;previewGear.clear();message="库存有变，请重选";return;
        }
        if(cycle && ++found==options.end())found=options.begin();
        const auto [seq,definition]=*found;
        selectedSeq=seq;
        previewGear=seq?rmlui::EquipmentDisplayText(c.armory->at(definition).name):options.size()>1?"卸下":"无可换装备";
        if(forged.contains(seq))previewGear+="·锻 #"+std::to_string(seq);
        if(!wear || cycle)return;
        const auto old=c.armor.at(currentSlot-1);
        if(!definition && !old){message="无可卸下装备";return;}
        Party next=ActiveParty();
        next.dressInstance(recruit,currentSlot,definition,forged.contains(seq)?&forged.at(seq):nullptr);
        try{
            if(seq && !equipment.RemoveUnequipped(seq))throw std::runtime_error("stock item unavailable");
            if(old){
                const auto before=stock.Instances().size();
                (void)stock.Acquire(old);
                if(stock.Instances().size()!=before+1)throw std::runtime_error("cannot return previous equipment");
                if(c.forged.contains(currentSlot))returnForge(stock,c.forged.at(currentSlot));
            }
            adoptGear(next);
        }catch(...){stock.RestoreSaveState(saved);throw;}
        selectedSeq=0;previewGear.clear();
    }
    void adoptGear(Party& next){
        auto& live=ActiveParty();std::swap(next,live);
        try{CommitPartyProgress();}
        catch(...){std::swap(next,live);throw;}
        message="已更换";log<<"companion gear "<<recruit<<" slot="<<currentSlot<<" seq="<<selectedSeq<<std::endl;
    }
    bool gearHit(float x,float y){
        if(gearButton.has(x,y)){if(wardrobe)resetGear();else wardrobe=true;return true;}
        if(!wardrobe)return false;
        for(unsigned i=0;i<6;++i)if(candidates[i].has(x,y)){
            currentSlot=i;selectedSeq=0;previewGear.clear();message.clear();nextGear=takeGear=false;return true;
        }
        if(cycleGear.has(x,y)){nextGear=true;message.clear();return true;}
        if(applyGear.has(x,y)){takeGear=true;message.clear();return true;}
        return false;
    }
    template<class Label> void drawGear(const Companion& c,const Label& label){
        if(!c.armory)return;
        label(gearButton,wardrobe?"[ 返回状态 ]":"[ 更换装备 ]");
        if(!wardrobe)return;
        constexpr const char* slots[]{"佩剑","头部","衣服","足部","饰物一","饰物二"};
        for(unsigned i=0;i<6;++i){
            auto value=i?(c.armor[i-1]?rmlui::EquipmentDisplayText(c.armory->at(c.armor[i-1]).name):"空"):(c.armed?c.weaponName:"空");
            if(c.forged.contains(i))value+="·锻";
            label(candidates[i],std::string(currentSlot==i?"> ":"  ")+slots[i]+"："+value);
        }
        label(cycleGear,"[ 下一件 ]");label(applyGear,"[ 确定 ]");
        label({285,449,390,42},message.empty()?"候选："+previewGear:message);
    }
