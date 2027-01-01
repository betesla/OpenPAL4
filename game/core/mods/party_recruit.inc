// Included inside pal4::mods. Only signed definitions survive a remount.
#include "core/mods/party_sheet.inc"
void Party::registerCompanions(const std::string& owner,std::string_view raw) {
    auto doc=parse(raw);
    for(const auto& row:list(doc,"companions",2)){
        fields(row,{"id","token","weapon","weaponName","weaponId","weaponRig","weaponModel","equipmentRole","field","curve","powerFrom","stunts",
                    "scaleSkills","luck","spirit","weaponLuck","weaponSpirit","sheet"});
        Companion c;
        if(row.contains("field")){
            const auto& v=row.at("field");
            fields(v,{"clip","effect","radius","height","seconds","strike","end","atlas","crops","from","to","low","high","landing","yaw"});
            auto& f=c.field;
            f.clip=v.at("clip").get<std::string>();f.effect=v.at("effect").get<std::string>();
            f.from=v.at("from").get<std::string>();f.to=v.at("to").get<std::string>();
            f.atlas=v.at("atlas").get<std::string>();
            if(!token(f.clip) || !token(f.effect) || !token(f.from) || !token(f.to) || f.from==f.to ||
                !portable_path(f.atlas) || !f.atlas.ends_with(".tga"))reject("invalid field skill");
            f.radius=float(number(v,"radius",1,1500));f.height=float(number(v,"height",1,1000));
            f.seconds=float(number(v,"seconds",1,60));f.strike=number(v,"strike",1,5000);
            f.end=number(v,"end",int(f.strike)+1,8000);
            f.low=v.at("low").get<FieldAbility::Point>();f.high=v.at("high").get<FieldAbility::Point>();
            f.landing=v.at("landing").get<FieldAbility::Point>();f.yaw=float(number(v,"yaw",0,359));
            if(!f.contains(f.landing))reject("invalid transition fallback");
            for(unsigned n=0;n<3;++n)if(f.low[n]<-1.e6f || f.high[n]>1.e6f)reject("transition outside world");
            const auto& rects=list(v,"crops",5);
            if(rects.size()!=5)reject("missing companion sprites");
            for(unsigned n=0;n<5;++n){
                auto& r=f.crops[n];const auto& values=rects.at(n);
                if(!values.is_array() || values.size()!=4)reject("bad companion sprite");
                for(unsigned j=0;j<4;++j){
                    if(!values.at(j).is_number_integer() || values.at(j)<0 || values.at(j)>4096)reject("bad crop");
                    r[j]=values.at(j).get<int>();
                }
                if(!r[2] || !r[3] || r[0]+r[2]>4096 || r[1]+r[3]>4096)reject("empty companion sprite");
            }
        }
        if(row.contains("equipmentRole"))c.equipmentRole=number(row,"equipmentRole",1,4);

        c.id=owner+":"+row.at("id").get<std::string>();
        c.weapon=row.at("weapon").get<std::string>();
        c.weaponName=row.at("weaponName").get<std::string>();
        c.weaponModel=row.at("weaponModel").get<std::string>();
        c.weaponId=number(row,"weaponId",1);
        if(row.contains("weaponRig"))c.weaponRig=number(row,"weaponRig",0,3);
        if(!characters_.contains(c.id) || !token(c.weapon) || !token(c.weaponModel) ||
           !gear_.contains(owner+":"+c.weapon) || c.weaponName.empty() || c.weaponName.size()>96)
            reject("unknown companion/gear");
        c.token=number(row,"token",1);
        c.curve=number(row,"curve",1);
        c.powerFrom=number(row,"powerFrom",1,98);
        c.luck=number(row,"luck");c.spirit=number(row,"spirit");
        c.weaponLuck=number(row,"weaponLuck");c.weaponSpirit=number(row,"weaponSpirit");
        const auto fill=[&](const char* key,std::set<unsigned>& ids){
            for(const auto& v:list(row,key,64)){
                if(!v.is_number_integer() || v<1 || v>2147483647 || !ids.insert(v.get<unsigned>()).second)
                    reject("duplicate or invalid companion action");
            }
        };
        fill("stunts",c.stunts);fill("scaleSkills",c.scaling);
        if(row.contains("sheet"))readSheet(row.at("sheet"),c);
        if(c.stunts.empty() || !signers_.contains(owner) || invitation(c.token))reject("missing or duplicate recruitment");
        const auto id=c.id;
        if(!markets_.at(owner).companions.emplace(id,std::move(c)).second)reject("duplicate companion");
    }
}
const Companion* Party::companion(std::string_view id)const{
    auto actor=characters_.find(id);if(actor==characters_.end())return nullptr;
    auto it=markets_.find(actor->second.owner);if(it==markets_.end())return nullptr;
    auto row=it->second.companions.find(actor->first);
    return row==it->second.companions.end()?nullptr:&row->second;
}
const Companion* Party::invitation(unsigned tokenId)const{
    for(const auto& [_,m]:markets_)for(const auto& [id,c]:m.companions)if(c.token==tokenId)return &c;
    return nullptr;
}
void Party::bindLevel(unsigned role,unsigned level,const CompanionLevel& entry){
    if(!level || level>99)return;
    for(auto& [_,m]:markets_)for(auto& [id,c]:m.companions)if(c.curve==role)c.levels[level]=entry;
}
bool Party::invite(unsigned tokenId,unsigned level){
    const auto* profile=invitation(tokenId);if(!profile)reject("unknown invitation");
    const auto id=profile->id;
    auto& target=character(id);
    auto& c=markets_.at(target.owner).companions.at(id);
    const auto joined=std::find(members_.begin(),members_.end(),id)!=members_.end();
    if(!joined){
        c.start(level);join(id);
        const auto effective=projected(target);
        target.hp=effective.max_hp;target.mp=effective.max_mp;
    }
    auto it=target.equipment.find("weapon");
    if(it==target.equipment.end() && c.armed)equip(id,"weapon",c.weapon);
    return !joined;
}
void Party::configureCompanion(const std::string& id,unsigned limit,unsigned slot,bool lead){
    if(limit<3 || limit>5 || slot>=limit || std::find(members_.begin(),members_.end(),id)==members_.end())
        reject("invalid companion seating");
    auto& c=markets_.at(character(id).owner).companions.at(id);
    c.limit=limit;c.slot=slot;c.leading=lead;
    touch();
}
void Party::earn(const std::string& id,unsigned gain,unsigned rage){
    if(!companion(id))return;
    auto& actor=character(id);
    auto& c=markets_.at(actor.owner).companions.at(id);
    c.rage=std::min(100u,rage);
    if(actor.hp>0 && gain){
        auto before=c.level;c.award(gain);
        if(c.level!=before){
            const auto current=projected(actor);
            actor.hp=current.max_hp;actor.mp=current.max_mp;
        }
    }
    touch();
}

bool Party::needsEquipment(unsigned role)const{
    for(const auto& [owner,m]:markets_)for(const auto& [id,c]:m.companions)
        if(c.equipmentRole==role)return true;
    return false;
}
void Party::bindEquipment(unsigned role,std::shared_ptr<const CompanionStock> stock){
    for(auto& [owner,m]:markets_)for(auto& [id,c]:m.companions)
        if(c.equipmentRole==role)c.armory=stock;
}
void Party::dress(const std::string& id,unsigned slot,unsigned definition){
    dressInstance(id,slot,definition,nullptr);
}
void Party::dressInstance(const std::string& id,unsigned slot,unsigned definition,const CompanionForge* forge){
    auto& actor=character(id);
    auto& c=markets_.at(actor.owner).companions.at(id);
    if(!c.armory || slot>5 || std::find(members_.begin(),members_.end(),id)==members_.end())reject("companion unavailable");
    if(forge && (!slot || !definition || !c.sheet || forge->definition!=definition || !forge->valid()))reject("invalid companion forge");
    if(!slot){
        if(definition && definition!=c.weaponId)reject("invalid personal weapon");
        equip(id,"weapon",definition?c.weapon:"");
        c.armed=definition!=0;
    }else{
        if(definition && (!c.armory->contains(definition) ||
           !c.armory->at(definition).fits(slot,c.level)))reject("incompatible companion gear");
        if(definition && c.sheet && !c.armory->at(definition).traits.valid())reject("invalid companion gear coefficients");
        if(forge)c.forged[slot]=*forge;else c.forged.erase(slot);
        c.armor.at(slot-1)=definition;
    }
    auto caps=projected(actor);
    update(id,std::min(caps.hp,caps.max_hp),std::min(caps.mp,caps.max_mp));
}
