// Included from party_store.inc. Author IDs are always local to the payer's
// private account. An import copies a definition, not somebody else's bag.
void Party::loadContent(const std::string& owner,std::string_view declaration){
    const auto doc=parse(declaration);
    for(const auto& row:list(doc,"imports",128)){
        fields(row,{"from","id","author"});
        const auto key=row.at("from").get<std::string>();
        const auto split=key.find(':');
        if(split==std::string::npos)reject("expected supplier:sku");
        const auto supplier=key.substr(0,split),sku=key.substr(split+1);
        if(owner==supplier || !token(supplier) || !token(sku) ||
           signers_.at(supplier)!=row.at("author").get<std::string>())reject("invalid material supplier or signer");
        auto definition=parse(markets_.at(supplier).items.at(sku));
        if(definition.at("kind")!="material" || !definition.value("shared",false))
            reject("the material is not exported");
        definition["id"]=row.at("id");
        definition.erase("shared"); // imports may not be re-exported
        addOffer(owner,definition.dump(),true);
        const auto id=row.at("id").get<std::string>();
        markets_.at(owner).items.at(id)=row.dump();
    }
}

bool Party::hasItem(const std::string& owner,const std::string& sku)const{
    const auto it=markets_.find(owner);
    return it!=markets_.end() && it->second.items.contains(localItem(owner,sku));
}

void Party::recipe(const std::string& owner,std::string_view text){
    auto row=parse(text);
    fields(row,{"id","name","inputs","outputs"});
    const auto id=row.at("id").get<std::string>();
    const auto name=row.at("name").get<std::string>();
    if(!token(id) || name.empty() || name.size()>192)reject("invalid recipe identifier");
    std::set<std::string> seen;
    for(auto field:{"inputs","outputs"}){
        const auto& entries=row.at(field);
        if(!entries.is_object() || entries.empty() || entries.size()>32)reject("invalid recipe entries");
        auto normalized=J::object();
        for(const auto& [raw,value]:entries.items()){
            const auto sku=localItem(owner,raw);
            if(!hasItem(owner,raw) || !seen.insert(sku).second)reject("unknown or repeated recipe item");
            normalized[sku]=number(entries,raw.c_str(),1,9999);
        }
        row[field]=std::move(normalized);
    }
    auto& rows=markets_.at(owner).recipes;
    if(rows.size()>=256 || !rows.emplace(id,row.dump()).second)reject("duplicate or excessive recipes");
}

void Party::craft(Market& market,const std::string& id,int n,bool restore)const{
    const auto row=parse(market.recipes.at(id));
    for(auto field:{"inputs","outputs"}){
        const bool consuming=std::string_view(field)=="inputs";
        for(const auto& [sku,count]:row.at(field).items()){
            const int num=n*count.get<int>();
            if(num>9999 || (!restore && consuming && num>available(market,sku)))
                reject("craft quantity or ingredients unavailable");
            (consuming?market.used:market.made)[sku]+=num;
        }
    }
}
void Party::fit(const Market& market)const{
    for(const auto& [sku,_]:market.items){
        int count=countItem(market.made,sku)+countItem(market.bought,sku)-countItem(market.used,sku);
        if(count>9999)reject("private stack capacity exceeded");
        (void)available(market,sku);
    }
}

bool Party::grant(const std::string& owner,const std::string& ticket,const std::map<std::string,int>& items){
    if(ticket.empty() || ticket.size()>256 || ticket.find('\0')!=ticket.npos || items.empty() || items.size()>64)
        reject("invalid content grant");
    std::map<std::string,int> local;
    for(const auto& [raw,count]:items){
        if(!hasItem(owner,raw) || count<=0 || count>9999 || !local.emplace(localItem(owner,raw),count).second)
            reject("unknown or invalid granted item");
    }
    auto& market=markets_.at(owner);
    if(auto it=market.grants.find(ticket);it!=market.grants.end()){
        if(local!=it->second)reject("content grant collision");
        return false;
    }
    if(market.grants.size()>=4096)reject("content grant capacity");
    auto next=market;
    next.grants.emplace(ticket,local);
    for(const auto& [sku,n]:local)next.made[sku]+=n;
    fit(next);
    market=std::move(next);
    touch();
    return true;
}

PartyBoost Party::equipment(std::uint32_t role)const{
    const auto target="player:"+std::to_string(role);
    if(!baseRole(target))return {};
    std::int64_t attack=0,defense=0,speed=0;
    for(const auto& [owner,m]:markets_){
        auto it=m.worn.find(target);
        if(it==m.worn.end())continue;
        for(const auto& [_,sku]:it->second){
            const auto item=parse(m.offers.at(sku)).at("item").get<std::string>();
            const auto& gear=gear_.at(qualify(item,owner));
            attack+=gear.attack;defense+=gear.defense;speed+=gear.speed;
        }
    }
    auto bounded=[](std::int64_t x){return static_cast<int>(std::clamp<std::int64_t>(x,-max_stat,max_stat));};
    return {bounded(attack),bounded(defense),bounded(speed)};
}

std::vector<PartyDose> Party::prepared()const{
    std::vector<PartyDose> out;
    for(const auto& [owner,m]:markets_)for(const auto& [target,sku]:m.prepared){
        const auto item=parse(m.offers.at(sku));
        out.push_back({owner,target,sku,item.value("hp",0),item.value("mp",0),
            {item.value("attack",0),item.value("defense",0),item.value("speed",0)}});
    }
    return out;
}
void Party::consumeBattle(const PartyDose& dose){
    auto& market=markets_.at(dose.owner);
    if(market.prepared.at(dose.target)!=dose.sku || market.receipts.size()>=4096)
        reject("missing or expired battle reservation");
    auto next=market;
    const auto ticket="click:"+std::to_string(next.receipts.size()+1);
    if(!next.receipts.emplace(ticket,J{{"op","consumeBattle"},{"id",dose.target},{"sku",dose.sku}}.dump()).second)
        reject("reused reservation");
    next.prepared.erase(dose.target);
    ++next.used[dose.sku];
    fit(next);
    market=std::move(next);
    touch();
}

// Restore quotas from the normalized transaction set, never from a saved
// inventory count. Bind historical recipes and imported SKU provenance.
void Party::restoreContent(const std::string& owner,std::string_view text){
    auto& m=markets_.at(owner);
    auto doc=parse(text);
    fields(doc,{"prepared","grants","imports","recipes"});
    auto& grants=doc.at("grants");
    if(!grants.is_object() || grants.size()>4096)reject("invalid grant journal");
    for(const auto& [ticket,items]:grants.items()){
        if(ticket.empty() || ticket.size()>256 || ticket.find('\0')!=ticket.npos ||
           !items.is_object() || items.empty() || items.size()>64)reject("invalid grant row");
        for(const auto& [sku,n]:items.items()){
            if(!m.items.contains(sku))reject("missing granted item");
            int count=number(items,sku.c_str(),1,9999);
            m.grants[ticket][sku]=count;
            m.made[sku]+=count;
        }
    }
    auto& prepared=doc.at("prepared");
    if(!prepared.is_object() || prepared.size()>max_characters+4)reject("bad reservations");
    for(const auto& [id,value]:prepared.items()){
        validateOrder(owner,J{{"op","prepare"},{"id",id},{"sku",value}}.dump());
        m.prepared.emplace(id,value.get<std::string>());
    }
    auto& recipes=doc.at("recipes");
    if(!recipes.is_object() || recipes.size()>256)reject("invalid recipe history");
    for(const auto& [id,recipe]:recipes.items())if(m.recipes.at(id)!=recipe.get<std::string>())
        reject("recipe changed: migrate historical crafting first");
    auto& imports=doc.at("imports");
    if(!imports.is_object() || imports.size()>256)reject("invalid supplier history");
    for(const auto& [id,binding]:imports.items())if(m.items.at(id)!=binding.get<std::string>())
        reject("material source changed");
}
