#include "frame_bridge.h"
#include "core/mods/frame_values.h"
#include <nlohmann/json.hpp>
#include <charconv>
#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <mutex>

namespace pal4::mods::v2 {
namespace {
using Json=nlohmann::json;
thread_local std::unordered_map<std::uint64_t,std::string> keys;
thread_local Transport transport{};
thread_local unsigned busy{};
struct Active {
    std::uint64_t id;
    const Active* prior;
    static inline thread_local const Active* current{};
    explicit Active(std::uint64_t key):id(key),prior(current){current=this;++busy;}
    ~Active(){current=prior;--busy;}
};
thread_local std::uint32_t handles{};
[[noreturn]] void reject(){throw std::runtime_error("Invalid typed frame operation");}
// A returned view may be cached by the caller past a generation boundary.
// Bound both allocation count and total bytes; never point into a VM.
std::string_view retained(const Json& value){
    static std::mutex mutex;
    static std::unordered_set<std::string> pool;
    static std::size_t bytes{};
    const auto& text=value.get_ref<const std::string&>();
    std::lock_guard guard(mutex);
    if(auto it=pool.find(text);it!=pool.end())return *it;
    if(pool.size()>=8192 || text.size()>65536 || bytes+text.size()>4194304)reject();
    auto it=pool.insert(text).first;
    bytes+=text.size();
    return *it;
}

// Native dictionaries can contain legacy byte text. Do not convert it to
// replacement characters or silently reinterpret it as UTF-8.
constexpr std::size_t textLimit=16384;
Json optionalTextRead(const values::OptionalText& text){
    auto v=text.read();
    if(!v)return nullptr;
    if(v->size()>textLimit)reject();
    Json result=std::string(*v);
    try{(void)result.dump();return result;}
    catch(const Json::type_error&){
        constexpr char digits[]="0123456789abcdef";
        std::string hex;
        hex.reserve(v->size()*2);
        for(unsigned char byte:*v){
            hex.push_back(digits[byte>>4]);hex.push_back(digits[byte&15]);
        }
        return Json{{"hex",std::move(hex)}};
    }
}
void optionalTextWrite(values::OptionalText& text,const Json& value){
    if(++text.writes>256)reject();
    if(value.is_null())text.pending.reset();
    else{
        std::string out;
        if(value.is_string()){
            const auto& raw=value.get_ref<const std::string&>();
            if(raw.size()>textLimit)reject();
            out=raw;
        }else{
            if(!value.is_object() || value.size()!=1)reject();
            const auto& raw=value.at("hex").get_ref<const std::string&>();
            if(raw.size()>2*textLimit || raw.size()%2)reject();
            auto nibble=[](char c)->int{
                if(c>='0' && c<='9')return c-'0';
                if(c>='a' && c<='f')return c-'a'+10;
                reject();
            };
            out.reserve(raw.size()/2);
            for(std::size_t i=0;i<raw.size();i+=2)
                out.push_back(static_cast<char>(16*nibble(raw[i])+nibble(raw[i+1])));
        }
        if(out.find('\0')!=std::string::npos)reject();
        text.pending=std::move(out);
    }
    text.edited=true;
}
bool commitText(Slot sink) noexcept {
    if(sink.kind!=Kind::optionalText)return true;
    auto& text=*static_cast<values::OptionalText*>(sink.address);
    if(!text.edited)return true;
    if(!text.pending){text.native.reset();return true;}
    if(text.native && *text.native==std::string_view(*text.pending))return true;
    try{
        // No pool allocation before all hooks have succeeded. retained() is
        // bounded and immutable; a quota failure aborts the whole transaction.
        text.native=retained(Json(*text.pending));
        return true;
    }catch(...){return false;}
}

template<class T> T load(const Slot& s){
    T v;std::memcpy(&v,s.address,sizeof(T));return v;
}
template<class T> void store(Slot s,T v){std::memcpy(s.address,&v,sizeof(v));}
template<class T> void integer(Slot s,const Json& value){
    T v{};
    if constexpr(sizeof(T)==8){
        const auto& t=value.get_ref<const std::string&>();
        const auto r=std::from_chars(t.data(),t.data()+t.size(),v);
        if(r.ec!=std::errc{} || r.ptr!=t.data()+t.size() || t!=std::to_string(v))reject();
    }else{
        if(!value.is_number_integer() || (value.is_number_unsigned() && value.get<uint64_t>()>UINT32_MAX))reject();
        auto n=value.get<int64_t>();
        if(n<(std::numeric_limits<T>::min)() || n>(std::numeric_limits<T>::max)())reject();
        v=static_cast<T>(n);
    }
    store(s,v);
}
template<class T> void real(Slot s,const Json& value){
    if(!value.is_number())reject();
    auto v=value.get<double>();
    if(!std::isfinite(v) || std::abs(v)>(std::numeric_limits<T>::max)())reject();
    store(s,static_cast<T>(v));
}
unsigned index_of(const Json& n){
    if(!n.is_number_integer() || n.get<std::uint64_t>()>INT32_MAX)reject();
    return n.get<unsigned>();
}
struct Context;
struct Access final:Visitor {
    Context& context;
    Slot parent;
    const Json* input{};
    Json out;
    std::string_view operation,name;
    unsigned index{},level{};
    bool found{};
    Access(Context& c,Slot p,const Json* in,unsigned depth):context(c),parent(p),input(in),level(depth){}
    void field(const char*,Slot) override;
    bool method(const char*,unsigned,bool) override;
    void argument(unsigned,Slot) override;
    void output(Slot) override;
    bool creating() const override{return operation=="create";}
    void length(std::size_t n) override{if(n>4096)reject();}
    std::size_t requested(std::size_t n) override{
        if(parent.kind==Kind::choice){
            if(!input){out={{"index",n}};return n;}
            if(!input->is_object() || input->size()!=2 || !input->contains("value"))reject();
            return index_of(input->at("index"));
        }
        if(!input)return n;
        if(parent.kind==Kind::optional)return input->is_null()?0:1;
        if(!input->is_array() || input->size()>4096)reject();
        return input->size();
    }
};
struct Context {
    Frame& frame;
    std::unordered_map<unsigned,Slot> objects;
    std::vector<std::pair<Slot,Json>> changes;
    std::exception_ptr error;
    std::string reply;
    bool returned{},invalidWrite{};
    unsigned remaining=32768;
    explicit Context(Frame& f):frame(f){}
    ~Context(){
        for(auto& [id,s]:objects)if(s.dispose)s.dispose(s.address);
    }
    unsigned handle(Slot s){
        if(s.kind!=Kind::object || !s.address)reject();
        for(auto& [id,prior]:objects)if(prior.address==s.address && prior.writable==s.writable)return id;
        if(objects.size()>=64 || handles==INT32_MAX)reject();
        objects.emplace(++handles,s);
        return handles;
    }
    Json get(Slot s,unsigned level=0){
        if(level>8 || !remaining)reject();
        --remaining;
        switch(s.kind){
        case Kind::optionalText:return optionalTextRead(*static_cast<const values::OptionalText*>(s.address));
        case Kind::empty:return nullptr;
        case Kind::unit:return nullptr;
        case Kind::borrow:{
            const auto& b=*static_cast<const Borrow*>(s.address);
            Json description={{"fromArg",b.selected}};
            if(b.selected<0 && b.original.kind==Kind::object)
                description["handle"]=handle(b.original);
            return description;
        }
        case Kind::boolean:return load<bool>(s);
        case Kind::sint:
            if(s.bytes==1)return load<int8_t>(s);
            if(s.bytes==2)return load<int16_t>(s);
            if(s.bytes==4)return load<int32_t>(s);
            if(s.bytes==8)return std::to_string(load<int64_t>(s));
            reject();
        case Kind::uint:
            if(s.bytes==1)return load<uint8_t>(s);
            if(s.bytes==2)return load<uint16_t>(s);
            if(s.bytes==4)return load<uint32_t>(s);
            if(s.bytes==8)return std::to_string(load<uint64_t>(s));
            reject();
        case Kind::real:{
            if(s.bytes!=4 && s.bytes!=8)reject();
            double d=s.bytes==4?load<float>(s):load<double>(s);
            if(!std::isfinite(d))reject();
            return d;
        }
        case Kind::view:case Kind::text:{
            auto value=s.kind==Kind::view?*static_cast<std::string_view*>(s.address):
                std::string_view(*static_cast<std::string*>(s.address));
            if(value.size()>65536)reject();
            return std::string(value);
        }
        case Kind::object:case Kind::optional:case Kind::sequence:case Kind::choice:{
            if(s.borrowed)return handle(s);
            Access v(*this,s,nullptr,level);
            if(s.kind==Kind::object)v.out=Json::object();
            if(s.kind==Kind::sequence)v.out=Json::array();
            s.visit(s.address,v);
            if(s.kind==Kind::choice && v.index!=1)reject();
            return v.out;
        }
        default:reject();
        }
    }
    void set(Slot s,const Json& value,unsigned level=0){
        if(!s.writable || level>8 || !remaining)reject();
        --remaining;
        switch(s.kind){
        case Kind::boolean:if(!value.is_boolean())reject();return store(s,value.get<bool>());
        case Kind::sint:
            if(s.bytes==1)return integer<int8_t>(s,value);
            if(s.bytes==2)return integer<int16_t>(s,value);
            if(s.bytes==4)return integer<int32_t>(s,value);
            if(s.bytes==8)return integer<int64_t>(s,value);
            reject();
        case Kind::uint:
            if(s.bytes==1)return integer<uint8_t>(s,value);
            if(s.bytes==2)return integer<uint16_t>(s,value);
            if(s.bytes==4)return integer<uint32_t>(s,value);
            if(s.bytes==8)return integer<uint64_t>(s,value);
            reject();
        case Kind::real:
            if(s.bytes==4)return real<float>(s,value);
            if(s.bytes==8)return real<double>(s,value);
            reject();
        case Kind::text:*static_cast<std::string*>(s.address)=value.get<std::string>();return;
        case Kind::view:*static_cast<std::string_view*>(s.address)=retained(value);return;
        case Kind::unit:if(!value.is_null())reject();return;
        case Kind::borrow:{
            auto& b=*static_cast<Borrow*>(s.address);
            if(!value.is_object() || value.size()!=1)reject();
            const auto index=index_of(value.at("fromArg"));
            for(std::size_t i=0;i<b.count;++i)
                if(b.permitted[i]==index){b.selected=static_cast<int>(index);return;}
            reject();
        }
        case Kind::object:case Kind::optional:case Kind::sequence:case Kind::choice:{
            if(s.borrowed || (s.kind==Kind::object && !value.is_object()))reject();
            Access v(*this,s,&value,level);
            s.visit(s.address,v);
            if(s.kind==Kind::choice){if(v.index!=1)reject();return;}
            if(s.kind!=Kind::optional && v.index!=value.size())reject();
            if(s.kind==Kind::optional && v.index!=unsigned(!value.is_null()))reject();
            return;
        }
        default:reject();
        }
    }
    void change(Slot s,const Json& value){
        // A failed composite write may have changed its first fields already.
        // The guest cannot catch the error and subsequently commit that prefix.
        invalidWrite=true;
        if(!s.writable || changes.size()>=256)reject();
        if(s.kind==Kind::optionalText){
            if(s.address!=frame.result.address || !remaining)reject();
            --remaining;
            optionalTextWrite(*static_cast<values::OptionalText*>(s.address),value);
            invalidWrite=false;
            return; // native remains untouched; no JSON reconstruction on undo
        }
        changes.emplace_back(s,get(s));
        set(s,value);
        invalidWrite=false;
    }
    void rollback() noexcept {
        remaining=65536;
        for(auto it=changes.rbegin();it!=changes.rend();++it){
            try{
                if(it->first.kind==Kind::borrow)
                    static_cast<Borrow*>(it->first.address)->selected=it->second.at("fromArg").get<int>();
                else set(it->first,it->second);
            }catch(...){}
        }
        changes.clear();
    }
    void original(){
        if(frame.called)reject();
        changes.clear(); // input edits have been consumed; never run the body twice
        frame.called=true;
        // Other engine sites reached by the original are still moddable. Keep
        // dispatch and reflective method calls guarded, including self-recursion.
        struct Body { Body(){--busy;} ~Body(){++busy;} } scope;
        try{frame.original(frame.context);returned=true;}
        catch(...){error=std::current_exception();throw;}
    }
    Json command(const Json& req){
        const auto op=req.at("op").get<std::string>();
        if(op=="original"){original();return nullptr;}
        if(op=="result" || op=="complete"){
            if(!returned && frame.result.kind!=Kind::empty)reject();
            if(op=="complete")return nullptr;
            return get(frame.result);
        }
        if(op=="return"){
            if(frame.result.kind!=Kind::empty)change(frame.result,req.at("value"));
            returned=true;return nullptr;
        }
        if(op=="get" || op=="set"){
            auto index=index_of(req.at("index"));
            if(index>=frame.count)reject();
            const auto s=frame.args[index];
            if(op=="get")return get(s);
            change(s,req.at("value"));return nullptr;
        }
        if(op=="self")return handle(frame.self);
        auto h=index_of(req.at("handle"));
        auto s=objects.at(h);
        if(op=="destroy"){
            if(!s.dispose)reject();
            // Temporary fields never enter the undo journal.
            objects.erase(h);
            s.dispose(s.address);return nullptr;
        }
        Access v(*this,s,&req,0);
        v.operation=op;
        if(op=="call")v.name=req.at("method").get_ref<const std::string&>();
        else if(op=="create"){
            if(req.contains("args") && (!req.at("args").is_array() || !req.at("args").empty()))reject();
        }else if(op=="read" || op=="write")v.name=req.at("field").get_ref<const std::string&>();
        else reject();
        s.visit(s.address,v);
        if(!v.found)reject();
        return v.out;
    }
    static const char* request(void* opaque,const char* data,std::size_t len,std::size_t* n) noexcept {
        auto& c=*static_cast<Context*>(opaque);
        try{
            if(len>65536 || c.error || c.invalidWrite)return nullptr;
            c.reply=c.command(Json::parse(data,data+len)).dump();
            *n=c.reply.size();return c.reply.c_str();
        }catch(...){return nullptr;}
    }
};

void Access::field(const char* key,Slot slot){
    if(!parent.writable)slot.writable=false;
    if(!operation.empty()){
        if((operation=="read" || operation=="write") && name==key){
            found=true;
            if(operation=="read")out=context.get(slot);
            else if(parent.dispose)context.set(slot,input->at("value"));
            else context.change(slot,input->at("value"));
        }
        return;
    }
    if(parent.kind==Kind::object){
        if(!input)out[key]=context.get(slot,level+1);
        else context.set(slot,input->at(key),level+1);
    }else if(parent.kind==Kind::choice){
        if(!input)out["value"]=context.get(slot,level+1);
        else context.set(slot,input->at("value"),level+1);
    }else if(parent.kind==Kind::sequence){
        if(!input)out.push_back(context.get(slot,level+1));
        else context.set(slot,input->at(index),level+1);
    }else if(!input)out=context.get(slot,level+1);
    else context.set(slot,*input,level+1);
    ++index;
}
bool Access::method(const char* key,unsigned n,bool constant){
    if(operation!="call" || name!=key)return false;
    if(!constant && !parent.writable)reject();
    auto& args=input->at("args");
    if(!args.is_array() || args.size()!=n)reject();
    found=true;
    return true;
}
void Access::argument(unsigned i,Slot slot){context.set(slot,input->at("args").at(i));}
void Access::output(Slot slot){
    if(creating()){
        const auto id=context.handle(slot);
        out=id;found=true;
    }else out=context.get(slot);
}

bool available(std::uint64_t id) noexcept{
    if(busy || !keys.contains(id))return false;
    for(auto* p=Active::current;p;p=p->prior)if(p->id==id)return false;
    return true;
}
void invoke(Frame& frame){
    Active guard(frame.id);
    Context context(frame);
    Pal4FrameV2 api{&context,Context::request};
    const auto key=keys.find(frame.id);
    const bool ok=key!=keys.end() && transport && transport(key->second.c_str(),api);
    if(context.error)std::rethrow_exception(context.error);
    if(!ok || context.invalidWrite || (frame.result.kind!=Kind::empty && !context.returned) ||
       !commitText(frame.result)){
        context.rollback();
        if(!frame.called)context.original();
    }
}
constexpr Callbacks table{available,invoke};
}
void clear() noexcept{events=nullptr;keys.clear();transport=nullptr;}
void install(const nlohmann::json& lock,Transport send){
    clear();
    constexpr std::string_view prefix="@engine/native::",suffix=".frame(i32)->i32";
    for(auto& [key,phases]:lock.at("hooks").items()){
        if(!key.starts_with(prefix) || !key.ends_with(suffix) || key.size()!=prefix.size()+16+suffix.size())continue;
        std::uint64_t id{};
        auto start=key.data()+prefix.size();
        if(std::from_chars(start,start+16,id,16).ec==std::errc{})keys.emplace(id,key);
    }
    transport=send;
    if(!keys.empty())events=&table;
}
} // namespace pal4::mods::v2
