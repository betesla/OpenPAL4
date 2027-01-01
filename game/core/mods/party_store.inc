// Included inside pal4::mods; share the same strict identifier, number and
// JSON validators with party definitions, UI preflight and save restoration.
namespace {
J quotePartyOffer(const J& offer,int story,int bought) {
    int price=offer.contains("price")?number(offer,"price",1,500000):0;
    int stock=price?number(offer,"stock",1,9999):0;
    const int first=offer.contains("storyMin")?number(offer,"storyMin",0,INT32_MAX):0;
    const int last=offer.contains("storyMax")?number(offer,"storyMax",first,INT32_MAX):INT32_MAX;
    int prior=-1;
    for(const auto& row:list(offer,"schedule",64)){
        fields(row,{"from","price","stock"});
        const int from=number(row,"from",first,last);
        if(from<=prior)reject("market schedule must be strictly increasing");
        prior=from;
        const int cost=number(row,"price",1,500000);
        const int cap=number(row,"stock",1,9999);
        if(story>=from){price=cost;stock=cap;}
    }
    auto result=offer;
    result.erase("schedule");
    result["price"]=price;
    result["stock"]=story>=first && story<=last?std::max(0,stock-bought):0;
    return result;
}
int countItem(const std::map<std::string,int>& table,const std::string& key){
    auto it=table.find(key);
    return it==table.end()?0:it->second;
}
int quantity(const J& request){
    return request.contains("quantity")?number(request,"quantity",1,9999):1;
}
int purchaseCost(const J& request){
    auto price=number(request,"price",1,500000);
    auto total=std::int64_t(price)*quantity(request);
    if(total>500000)reject("single purchase exceeds limit");
    return static_cast<int>(total);
}
bool baseRole(std::string_view id){
    return id=="player:1001" || id=="player:1002" || id=="player:1003" || id=="player:1004";
}
std::string localItem(const std::string& owner,const std::string& sku){
    return sku.starts_with(owner+":")?sku.substr(owner.size()+1):sku;
}
}

void Party::addOffer(const std::string& owner,std::string_view offer,bool content){
    auto doc=parse(offer);
    if(content)fields(doc,{"id","name","kind","price","stock","storyMin","storyMax","schedule",
                "slot","item","skill","hp","mp","sell","shared","attack","defense","speed"});
    else fields(doc,{"id","name","kind","price","stock","storyMin","storyMax","schedule",
                     "character","slot","item","skill","hp","mp"});
    const auto sku=doc.at("id").get<std::string>(),kind=doc.at("kind").get<std::string>();
    const auto& name=doc.at("name").get_ref<const std::string&>();
    if(!token(sku) || name.empty() || name.size()>192 ||
       std::any_of(name.begin(),name.end(),[](unsigned char c){return c<32;}))reject("bad market entry");
    if(!doc.contains("price") && (!content || doc.contains("stock") || doc.contains("schedule") ||
        doc.contains("storyMin") || doc.contains("storyMax")))reject("missing item price");
    if(doc.contains("sell"))(void)number(doc,"sell",1,500000);
    if(doc.contains("shared") && (!doc.at("shared").is_boolean() || kind!="material"))reject("invalid material sharing");
    (void)quotePartyOffer(doc,0,0);
    auto& market=markets_.at(owner);
    for(auto key:{"hp","mp","item","slot","character","skill","attack","defense","speed"})if(doc.contains(key)){
        const auto field=std::string_view(key);
        if(!((kind=="battle" && (field=="hp" || field=="mp" || field=="attack" || field=="defense" || field=="speed")) ||
             (kind=="restore" && (field=="hp" || field=="mp")) ||
             (kind=="gear" && (field=="item" || field=="slot")) ||
             (kind=="recruit" && field=="character") || (kind=="skill" && field=="skill")))
            reject("unexpected offer effect");
    }
    if(content && kind=="battle"){
        bool effect=false;
        for(auto field:{"hp","mp","attack","defense","speed"})if(doc.contains(field)){
            (void)number(doc,field,1,max_stat);
            effect=true;
        }
        if(!effect)reject("empty battle item");
    }else if(kind=="restore"){
        auto hp=doc.contains("hp")?number(doc,"hp"):0,mp=doc.contains("mp")?number(doc,"mp"):0;
        if(!hp && !mp)reject("empty recovery");
    }else if(kind=="gear"){
        const auto key=qualify(doc.at("item").get<std::string>(),owner);
        if(!token(doc.at("slot").get<std::string>()) || !key.starts_with(owner+":") ||
           !gear_.contains(key))reject("market equipment must be defined by this owner");
    }else if(kind=="recruit"){
        const auto id=qualify(doc.at("character").get<std::string>(),owner);
        if(character(id).owner!=owner || doc.at("stock")!=1)reject("invalid recruit");
        for(const auto& row:list(doc,"schedule",64))if(row.at("stock")!=1)reject("duplicate recruit stock");
        doc["character"]=id;
        for(const auto& [_,other]:market.offers)
            if(parse(other).value("character","")==id)reject("multiple recruit entries");
    }else if(kind=="skill")asset(doc.at("skill").get<std::string>());
    else if(!content || kind!="material")reject("unsupported market effect");
    if(market.offers.size()>=256 || !market.offers.emplace(sku,doc.dump()).second)
        reject("duplicate or excessive market stock");
    if(content)market.items.emplace(sku,doc.dump());
}

#include "core/mods/party_content.inc"

void Party::validateOrder(const std::string& owner,std::string_view command)const{
    auto req=parse(command);
    const auto& market=markets_.at(owner);
    auto op=req.at("op").get<std::string>();
    if(req.contains("ticket") && !token(req.at("ticket").get<std::string>()))reject("bad trade ticket");
    if(op=="list"){fields(req,{"op"});return;}
    if(op=="craft"){
        fields(req,{"op","recipe","quantity","ticket"});
        if(!market.recipes.contains(req.at("recipe").get<std::string>()))reject("missing recipe");
        (void)quantity(req);
        return;
    }
    if(op=="sell"){
        fields(req,{"op","sku","price","quantity","ticket"});
        const auto sku=req.at("sku").get<std::string>();
        if(!market.items.contains(sku) || !parse(market.offers.at(sku)).contains("sell"))
            reject("item cannot be sold");
        (void)purchaseCost(req);
        return;
    }
    if(op=="prepare"){
        fields(req,{"op","sku","id","ticket"});
        const auto sku=req.at("sku").get<std::string>();
        if(!market.items.contains(sku) || parse(market.offers.at(sku)).at("kind")!="battle")
            reject("expected a battle item");
    }else if(op=="unprepare")fields(req,{"op","id","ticket"});
    else if(op=="buy" || op=="use" || op=="equip"){
        const auto& row=market.offers.at(req.at("sku").get<std::string>());
        const auto kind=parse(row).at("kind").get<std::string>();
        if(op=="buy"){
            fields(req,{"op","sku","price","quantity","ticket"});
            if(!parse(row).contains("price"))reject("item is not for sale");
            (void)purchaseCost(req);
            return;
        }
        fields(req,{"op","sku","id","ticket"});
        if(op=="use" ? (kind!="restore" && kind!="skill") : kind!="gear")reject("wrong item action");
    }else if(op=="unequip"){
        fields(req,{"op","slot","id","ticket"});
        if(!token(req.at("slot").get<std::string>()))reject("invalid equipment slot");
    }else if(op=="move"){
        fields(req,{"op","id","position","ticket"});
        (void)number(req,"position",0,int(max_characters-1));
    }else if(op=="join" || op=="leave")fields(req,{"op","id","ticket"});
    else reject("unknown roster action");
    auto id=qualify(req.at("id").get<std::string>(),owner);
    if(baseRole(id) && !market.items.empty() && (op=="prepare" || op=="unprepare" || op=="unequip" ||
       (op=="equip" && market.items.contains(req.at("sku").get<std::string>()))))return;
    if(characters_.at(id).owner!=owner)reject("foreign party transaction");
}

int Party::available(const Market& market,const std::string& sku) const{
    int n=countItem(market.bought,sku)+countItem(market.made,sku)-countItem(market.used,sku);
    for(const auto& [id,reserved]:market.prepared)if(reserved==sku)--n;
    for(const auto& [id,slots]:market.worn)for(const auto& [slot,worn]:slots)if(worn==sku)--n;
    if(n<0)reject("unbalanced private inventory");
    return n;
}

PartyCharge Party::transact(const std::string& owner,std::string_view command,int story,std::int64_t balance){
    Party next=*this;
    auto charge=next.execute(owner,command,story,balance);
    if(!charge.repeated)*this=std::move(next);
    return charge;
}
PartyCharge Party::execute(const std::string& owner,std::string_view command,int story,std::int64_t balance){
    validateOrder(owner,command);
    auto req=parse(command);
    auto& market=markets_.at(owner);
    const auto op=req.at("op").get<std::string>();
    if(op=="list")reject("list is a read-only operation");
    auto ticket=req.value("ticket",std::string{});
    if(ticket.empty()){
        // The colon deliberately separates local click IDs from author tokens.
        ticket="click:"+std::to_string(market.receipts.size()+1);
    }
    req.erase("ticket");
    if(auto old=market.receipts.find(ticket);old!=market.receipts.end()){
        if(old->second!=req.dump())reject("ticket already bound to a different command");
        return {ticket,{},0,true};
    }
    if(market.receipts.size()>=4096)reject("party receipt limit");
    const auto sku=req.value("sku",std::string{});
    const auto id=qualify(req.value("id",std::string{}),owner);
    PartyCharge charge{ticket,sku};
    if(op=="sell"){
        if(parse(market.offers.at(sku)).at("sell")!=req.at("price") || available(market,sku)<quantity(req))
            reject("sale price or quantity changed");
        charge.amount=-purchaseCost(req);
        market.used[sku]+=quantity(req);
    }else if(op=="craft"){
        craft(market,req.at("recipe").get<std::string>(),quantity(req),false);
    }else if(op=="prepare"){
        if(!available(market,sku) || market.prepared.contains(id))reject("reservation unavailable");
        market.prepared[id]=sku;
    }else if(op=="unprepare"){
        if(!market.prepared.erase(id))reject("no reserved item");
    }else if(op=="buy"){
        auto quote=quotePartyOffer(parse(market.offers.at(sku)),story,countItem(market.bought,sku));
        if(quote.at("price")!=req.at("price") || quote.at("stock")<quantity(req))reject("stale price or stock");
        charge.amount=purchaseCost(req);
        if(charge.amount>balance)reject("insufficient projected balance");
        if(quote.at("kind")=="recruit")join(quote.at("character").get<std::string>());
        market.bought[sku]+=quantity(req);
    }else if(op=="join"){
        for(const auto& [key,raw]:market.offers)
            if(parse(raw).value("character","")==id && !countItem(market.bought,key))reject("not recruited");
        join(id);
    }else if(op=="leave")leave(id);
    else if(op=="move")move(id,number(req,"position"));
    else if(op=="unequip"){
        const auto slot=req.at("slot").get<std::string>();
        if(!market.worn.contains(id) || !market.worn.at(id).contains(slot))reject("item is not equipped");
        if(baseRole(id)){
            auto& slots=market.worn.at(id);
            slots.erase(slot);
            if(slots.empty())market.worn.erase(id);
        }else equip(id,slot,"");
    }else{
        if(!available(market,sku))reject("private inventory empty");
        const auto offer=parse(market.offers.at(sku));
        if(!baseRole(id) && std::find(members_.begin(),members_.end(),id)==members_.end())reject("target not in party");
        if(op=="equip"){
            const auto slot=offer.at("slot").get<std::string>();
            if(!baseRole(id))equip(id,slot,offer.at("item").get<std::string>());
            else if(market.worn[id].size()>=64 && !market.worn[id].contains(slot))reject("equipment limit");
            market.worn[id][slot]=sku;
        }else{
            auto& target=character(id);
            if(offer.at("kind")=="restore"){
                const auto cap=projected(target);
                const auto hp=std::min(cap.max_hp,target.hp+offer.value("hp",0));
                const auto mp=std::min(cap.max_mp,target.mp+offer.value("mp",0));
                if(hp==target.hp && mp==target.mp)reject("no restoration needed");
                update(id,hp,mp);
            }else{
                auto skill=offer.at("skill").get<std::string>();
                if(std::find(target.skills.begin(),target.skills.end(),skill)!=target.skills.end())
                    reject("skill already learned");
                learn(id,skill);
            }
            ++market.used[sku];
        }
    }
    fit(market);
    market.receipts.emplace(ticket,req.dump());
    touch();
    return charge;
}
std::string Party::catalog(int story) const{
    auto result=J::parse(describe());
    result["story"]=story;
    auto& entries=result["offers"]=J::array();
    for(const auto& [owner,market]:markets_)for(const auto& [sku,raw]:market.offers){
        const auto n=countItem(market.bought,sku);
        auto row=quotePartyOffer(parse(raw),story,n);
        row["owner"]=owner;
        row["owned"]=row.at("kind")=="recruit"?n:available(market,sku);
        if(market.items.contains(sku))row["key"]=owner+":"+sku;
        row["sold"]=n;
        entries.push_back(std::move(row));
    }
    for(const auto& [owner,market]:markets_)if(!market.items.empty()){
        auto recipes=J::array();
        for(const auto& [id,raw]:market.recipes)recipes.push_back(parse(raw));
        result["content"][owner]={{"prepared",market.prepared},{"equipment",market.worn},{"recipes",recipes}};
    }
    return result.dump();
}
std::vector<PartyCharge> Party::charges(const std::string& owner) const{
    std::vector<PartyCharge> out;
    for(const auto& [ticket,text]:markets_.at(owner).receipts){
        const auto req=parse(text);
        if(req.at("op")=="buy")out.push_back({ticket,req.at("sku").get<std::string>(),purchaseCost(req)});
        if(req.at("op")=="sell")out.push_back({ticket,req.at("sku").get<std::string>(),-purchaseCost(req)});
    }
    return out;
}

std::string Party::record(const std::string& owner) const{
    const auto& market=markets_.at(owner);
    J doc={{"schema",1},{"owner",owner},{"author",signers_.at(owner)},
           {"characters",J::object()},{"worn",market.worn},{"receipts",market.receipts}};
    if(!market.items.empty()){
        auto recipes=J::object(),imports=J::object();
        for(const auto& [_,raw]:market.receipts){
            auto row=parse(raw);
            if(row.at("op")=="craft"){
                auto id=row.at("recipe").get<std::string>();
                recipes[id]=market.recipes.at(id);
            }
        }
        for(const auto& [sku,definition]:market.items)
            if(parse(definition).contains("from"))imports[sku]=definition;
        doc["content"]={{"prepared",market.prepared},{"grants",market.grants},
                        {"recipes",std::move(recipes)},{"imports",std::move(imports)}};
    }
    for(const auto& [id,c]:characters_)if(c.owner==owner){
        // Only raw skills and equipment survive; bonuses are recomputed from
        // the currently mounted signed definitions, never baked into saves.
        auto& row=doc["characters"][id];
        row={{"hp",c.hp},{"mp",c.mp},{"skills",c.skills},{"equipment",c.equipment}};
        if(auto* r=companion(id))row["progress"]={{"level",r->level},{"xp",r->xp},{"rage",r->rage},
            {"limit",r->limit},{"slot",r->slot},{"lead",r->leading}};
        if(auto* r=companion(id);r && r->equipmentRole){
            row["progress"]["gear"]=r->armor;
            row["progress"]["armed"]=r->armed;
            if(!r->forged.empty())row["progress"]["forged"]=saveForges(*r);
        }
    }
    for(std::size_t i=0;i<members_.size();++i)
        if(doc.at("characters").contains(members_[i]))doc["characters"][members_[i]]["position"]=i;
    auto payload=doc.dump();
    if(payload.size()>(1u<<20))reject("party save too large");
    return payload;
}

void Party::restore(const std::string& owner,std::string_view payload){
    auto doc=parse(payload);
    fields(doc,{"schema","owner","author","characters","receipts","worn","content"});
    number(doc,"schema",1,1);
    if(doc.at("owner")!=owner || doc.at("author")!=signers_.at(owner))reject("foreign party record");
    Party next=*this;
    const auto& live=doc.at("characters");
    if(!live.is_object() || live.size()>max_characters)reject("invalid saved roster");
    std::set<int> positions;
    for(const auto& [id,row]:live.items()){
        auto& target=next.character(id);
        if(target.owner!=owner)reject("foreign saved member");
        fields(row,{"hp","mp","skills","equipment","position","progress"});
        if(row.contains("progress")){
            auto& r=next.markets_.at(owner).companions.at(id);
            const auto& q=row.at("progress");
            fields(q,{"level","xp","rage","limit","slot","lead","gear","armed","forged"});
            r.level=number(q,"level",1,99);r.xp=number(q,"xp",0,INT32_MAX);
            r.rage=number(q,"rage",0,100);r.limit=number(q,"limit",3,5);
            r.slot=number(q,"slot",0,int(r.limit-1));r.leading=q.at("lead").get<bool>();
            if(q.contains("gear") || q.contains("armed")){
                r.armed=q.at("armed").get<bool>();
                const auto& gear=list(q,"gear",5);
                if(!r.equipmentRole || gear.size()!=5)reject("bad private equipment");
                for(unsigned i=0;i<5;++i){
                    const auto& v=gear.at(i);
                    if(!v.is_number_integer() || v<0 || v>2147483647)reject("invalid equipment id");
                    auto definition=v.get<unsigned>();
                    if(definition && (!r.armory || !r.armory->contains(definition) ||
                       !r.armory->at(definition).fits(i+1,r.level)))reject("incompatible saved equipment");
                    if(definition && r.sheet && !r.armory->at(definition).traits.valid())reject("invalid saved gear coefficients");
                    r.armor[i]=definition;
                }
            }
            restoreForges(q,r);
            if(!r.levels.empty() && ((r.level>1 && r.xp<r.levels.at(r.level-1).xp) ||
               (r.level<99 && r.xp>=r.levels.at(r.level).xp)))reject("inconsistent companion experience");
        }
        const auto caps=next.projected(target);
        target.hp=number(row,"hp",0,caps.max_hp);
        target.mp=number(row,"mp",0,caps.max_mp);
        target.skills.clear();
        std::set<std::string> learned;
        for(const auto& s:list(row,"skills",256)){
            const auto value=s.get<std::string>();asset(value);
            if(!learned.insert(value).second)reject("duplicate saved skill");
            target.skills.push_back(value);
        }
        const auto& gear=row.at("equipment");
        if(!gear.is_object() || gear.size()>64)reject("invalid saved equipment");
        target.equipment.clear();
        for(const auto& [slot,item]:gear.items()){
            if(!token(slot))reject("invalid saved slot");
            const auto value=item.get<std::string>();asset(value);
            target.equipment.emplace(slot,value);
        }
        next.restored_positions_.erase(id);
        if(row.contains("position")){
            const int pos=number(row,"position",0,int(max_characters-1));
            if(!positions.insert(pos).second)reject("duplicate saved position");
            next.restored_positions_[id]=pos;
        }
    }
    // Same global order after all package records have been attached;
    // compact gaps while other owners are absent, never edit their rows.
    std::erase_if(next.members_,[&](const auto& id){
        return live.contains(id) || next.restored_positions_.contains(id);
    });
    std::vector<std::pair<int,std::string>> order;
    for(const auto& [id,pos]:next.restored_positions_)order.emplace_back(pos,id);
    std::sort(order.begin(),order.end());
    for(const auto& [pos,id]:order)
        next.members_.insert(next.members_.begin()+std::min(std::size_t(pos),next.members_.size()),id);
    auto& market=next.markets_.at(owner);
    market.bought.clear();market.used.clear();market.receipts.clear();market.worn.clear();
    market.grants.clear();market.made.clear();market.prepared.clear();
    if(doc.contains("content"))next.restoreContent(owner,doc.at("content").dump());
    std::map<std::string,int> reserved;
    const auto& receipts=doc.at("receipts");
    if(!receipts.is_object() || receipts.size()>4096)reject("invalid party receipts");
    for(const auto& [ticket,value]:receipts.items()){
        const auto text=value.get<std::string>();
        const auto req=parse(text);
        if((!token(ticket) && !(ticket.starts_with("click:") && token(ticket.substr(6)))) ||
           req.contains("ticket") || req.at("op")=="list" || req.dump()!=text)reject("invalid stored trade");
        const auto op=req.at("op").get<std::string>();
        if(op=="consumeBattle"){
            auto order=req;
            order["op"]="prepare";
            next.validateOrder(owner,order.dump());
        }else next.validateOrder(owner,text);
        if(op=="prepare" || op=="unprepare" || op=="consumeBattle"){
            auto id=qualify(req.at("id").get<std::string>(),owner);
            reserved[id]+=op=="prepare"?1:-1;
        }
        if(req.at("op")=="buy"){
            int& n=market.bought[req.at("sku").get<std::string>()];
            n+=quantity(req);
            if(n>9999)reject("invalid saved purchase quantity");
        }else if(op=="use" || op=="consumeBattle")++market.used[req.at("sku").get<std::string>()];
        else if(op=="sell"){
            const auto sku=req.at("sku").get<std::string>();
            if(parse(market.offers.at(sku)).at("sell")!=req.at("price"))reject("sale terms changed");
            market.used[sku]+=quantity(req);
        }else if(op=="craft"){
            const auto id=req.at("recipe").get<std::string>();
            if(!doc.at("content").at("recipes").contains(id))reject("missing recipe history");
            next.craft(market,id,quantity(req),true);
        }
        market.receipts.emplace(ticket,text);
    }
    for(const auto& [target,_]:market.prepared)--reserved[target];
    for(const auto& [_,count]:reserved)if(count)reject("unbalanced battle reservation");
    const auto& worn=doc.at("worn");
    if(!worn.is_object())reject("bad equipment receipts");
    for(const auto& [id,slots]:worn.items()){
        if((!baseRole(id) && next.character(id).owner!=owner) || !slots.is_object() || slots.empty() ||
           slots.size()>64)reject("invalid wearer");
        for(const auto& [slot,value]:slots.items()){
            auto sku=value.get<std::string>();
            auto offer=parse(market.offers.at(sku));
            if(offer.at("kind")!="gear" || offer.at("slot")!=slot ||
               (baseRole(id)?!market.items.contains(sku):offer.at("item")!=next.character(id).equipment.at(slot)))
                reject("saved item is no longer available");
            market.worn[id][slot]=sku;
        }
    }
    for(const auto& [sku,offer]:market.offers){
        (void)next.available(market,sku);
        if(parse(offer).at("kind")=="recruit" && countItem(market.bought,sku)>1)
            reject("duplicate saved recruitment");
    }
    next.fit(market);
    next.touch();
    *this=std::move(next);
}
void Party::suspend(const std::string& owner){
    if(!signers_.erase(owner))return;
    markets_.erase(owner);
    std::erase_if(members_,[&](const auto& id){return characters_.at(id).owner==owner;});
    std::erase_if(restored_positions_,[&](const auto& row){return characters_.at(row.first).owner==owner;});
    std::erase_if(characters_,[&](const auto& row){return row.second.owner==owner;});
    std::erase_if(actions_,[&](const auto& row){return row.owner==owner;});
    touch();
}
