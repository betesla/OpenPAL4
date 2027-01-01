namespace {
template<class Array> void readSheetArray(const J& obj,const char* key,Array& out,bool word=false){
    const J& values=list(obj,key,out.size());
    if(values.size()!=out.size())reject("wrong companion vector width");
    unsigned i=0;
    for(const J& v:values){
        using V=typename Array::value_type;
        if constexpr(std::is_same_v<V,float>){
            if(!v.is_number() || v < -100 || v>100)reject("invalid companion coefficient");
            out[i++]=v.get<float>();
        }else{
            if(!v.is_number_integer() || v<(word?0:-100000) || v>(word?4294967295LL:100000LL))
                reject("invalid companion word");
            out[i++]=v.get<V>();
        }
    }
}
CompanionTraits readTraits(const J& value){
    fields(value,{"gain","elements","attack","rates","react","extract"});
    CompanionTraits t;
    t.gain=number(value,"gain",-100000,100000);
    readSheetArray(value,"elements",t.elements,true);readSheetArray(value,"attack",t.attack,true);
    readSheetArray(value,"rates",t.rates);readSheetArray(value,"react",t.react);readSheetArray(value,"extract",t.extract);
    if(!t.valid())reject("companion coefficients out of range");
    return t;
}
void readSheet(const J& doc,Companion& c){
    fields(doc,{"actor","weapon","arts"});
    auto sheet=std::make_shared<CompanionSheet>();
    sheet->actor=readTraits(doc.at("actor"));sheet->weapon=readTraits(doc.at("weapon"));
    std::set<unsigned> actions,skills;
    for(const auto& row:list(doc,"arts",64)){
        fields(row,{"id","skill","cost","name","target"});
        auto& art=sheet->arts.emplace_back();
        art.id=number(row,"id",1,INT32_MAX);art.skill=number(row,"skill",1,INT32_MAX);
        art.cost=number(row,"cost",0,100);
        art.name=row.at("name").get<std::string>();art.target=row.at("target").get<std::string>();
        auto safe=[](const auto& s){
            return !s.empty() && s.size()<=96 && std::none_of(s.begin(),s.end(),[](unsigned char ch){return ch<32;});
        };
        if(!safe(art.name) || !safe(art.target) || !actions.insert(art.id).second)reject("bad companion art");
        skills.insert(art.skill);
    }
    if(actions!=c.stunts || !std::includes(skills.begin(),skills.end(),c.scaling.begin(),c.scaling.end()))
        reject("companion arts do not match declared actions");
    c.sheet=std::move(sheet);
}
J saveForges(const Companion& c){
    auto out=J::array();
    for(const auto& [slot,f]:c.forged){
        const auto& t=f.traits;
        out.push_back({{"slot",slot},{"definition",f.definition},{"potential",f.potential},{"core",f.core},
            {"traits",{{"gain",t.gain},{"elements",t.elements},{"attack",t.attack},
                       {"rates",t.rates},{"react",t.react},{"extract",t.extract}}}});
    }
    return out;
}
void restoreForges(const J& progress,Companion& c){
    c.forged.clear();
    for(const auto& row:list(progress,"forged",5)){
        fields(row,{"slot","definition","potential","core","traits"});
        const auto slot=unsigned(number(row,"slot",1,5));
        CompanionForge f;
        f.definition=number(row,"definition",1,INT32_MAX);
        f.potential=number(row,"potential",0,100000);
        f.traits=readTraits(row.at("traits"));readSheetArray(row,"core",f.core);
        if(!progress.contains("gear") || !c.sheet || !f.valid() || c.armor[slot-1]!=f.definition ||
           !c.forged.emplace(slot,f).second)reject("invalid companion forged equipment");
    }
}
}
