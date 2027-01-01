#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
#include "app/mods/room_wire.h"
#include <mbedtls/ssl.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/sha256.h>
#include <psa/crypto.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <set>
#include <stdexcept>
#include <utility>

namespace pal4::mods::room {
namespace {
#ifdef _WIN32
using Fd=SOCKET;using Len=int;
constexpr Fd invalid=INVALID_SOCKET;
void release(Fd f){closesocket(f);}
bool again(){int e=WSAGetLastError();return e==WSAEWOULDBLOCK || e==WSAEINPROGRESS || e==WSAEINTR;}
bool nonblock(Fd s){u_long v=1;return ioctlsocket(s,FIONBIO,&v)==0;}
constexpr int flags=0;
struct Platform {
    Platform(){WSADATA data{};if(WSAStartup(MAKEWORD(2,2),&data))throw std::runtime_error("socket init");}
    ~Platform(){WSACleanup();}
};
#else
using Fd=int;using Len=socklen_t;
constexpr Fd invalid=-1;
void release(Fd f){::close(f);}
bool again(){return errno==EAGAIN || errno==EWOULDBLOCK || errno==EINPROGRESS || errno==EINTR;}
bool nonblock(Fd s){return fcntl(s,F_SETFL,O_NONBLOCK)==0;}
constexpr int flags=MSG_NOSIGNAL;
struct Platform {};
#endif
void need(bool value,const char* error="room.protocol"){if(!value)throw std::runtime_error(error);}
struct Socket {
    Fd fd=invalid;
    ~Socket(){reset();}
    void reset(){if(fd!=invalid)release(fd);fd=invalid;}
    void adopt(Fd f){reset();fd=f;need(f!=invalid && nonblock(f),"room.socket");}
    void open(int type){adopt(::socket(AF_INET,type,0));}
    Socket()=default;
    Socket(const Socket&)=delete;
};
bool permitted(std::uint32_t ip,bool lan){
    return ip==0x7f000001u || (lan && ((ip>>24)==10 || (ip>>20)==0xac1u || (ip>>16)==0xc0a8u));
}
sockaddr_in endpoint(std::uint32_t ip,unsigned short port){
    sockaddr_in a{};a.sin_family=AF_INET;a.sin_addr.s_addr=htonl(ip);a.sin_port=htons(port);return a;
}
std::uint32_t ipv4(const std::string& address){
    in_addr addr{};
    if(address.find('\0')!=address.npos || inet_pton(AF_INET,address.c_str(),&addr)!=1)return 0;
    return ntohl(addr.s_addr);
}
constexpr std::string_view alphabet="ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
bool validId(const std::string& s){return s.size()==20 && s.find_first_not_of("0123456789abcdef")==s.npos;}
std::string hex(const unsigned char* p,unsigned size){
    constexpr char digits[]="0123456789abcdef";std::string s;
    for(unsigned i=0;i<size;i++){s+=digits[p[i]>>4];s+=digits[p[i]&15];}return s;
}
J hidden(){return {{"scene",""},{"actor",0},{"action",0},{"x",0},{"y",0},{"z",0},{"yaw",0}};}
bool allow(std::deque<Tick>& sent,Tick now){
    while(!sent.empty() && now-sent.front()>=3000)sent.pop_front();
    if(sent.size()>=4)return false;
    sent.push_back(now);return true;
}
struct Security {
    mbedtls_ssl_config cfg;
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context drbg;
    Security(){
        mbedtls_ssl_config_init(&cfg);mbedtls_entropy_init(&entropy);mbedtls_ctr_drbg_init(&drbg);
    }
    ~Security(){mbedtls_ssl_config_free(&cfg);mbedtls_ctr_drbg_free(&drbg);mbedtls_entropy_free(&entropy);}
    std::array<unsigned char,20> random(){
        std::array<unsigned char,20> out{};
        need(mbedtls_ctr_drbg_random(&drbg,out.data(),out.size())==0,"room.random");return out;
    }
    void init(bool host,std::string& invite){
        need(psa_crypto_init()==PSA_SUCCESS,"room.entropy");
        need(!mbedtls_ctr_drbg_seed(&drbg,mbedtls_entropy_func,&entropy,nullptr,0),"room.entropy");
        if(host)for(auto n:random())invite+=alphabet[n&31];
        need(invite.size()==20);
        need(!mbedtls_ssl_config_defaults(&cfg,host?MBEDTLS_SSL_IS_SERVER:MBEDTLS_SSL_IS_CLIENT,
             MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT),"room.tls");
        mbedtls_ssl_conf_rng(&cfg,mbedtls_ctr_drbg_random,&drbg);
        mbedtls_ssl_conf_min_tls_version(&cfg,MBEDTLS_SSL_VERSION_TLS1_3);
        mbedtls_ssl_conf_max_tls_version(&cfg,MBEDTLS_SSL_VERSION_TLS1_3);
        mbedtls_ssl_conf_tls13_key_exchange_modes(&cfg,MBEDTLS_SSL_TLS1_3_KEY_EXCHANGE_MODE_PSK_EPHEMERAL);
        constexpr unsigned char identity[]="vk-room-v1";
        need(!mbedtls_ssl_conf_psk(&cfg,reinterpret_cast<const unsigned char*>(invite.data()),invite.size(),
             identity,sizeof(identity)-1),"room.psk");
    }
};
struct Link {
    Socket socket;
    mbedtls_ssl_context ssl;
    std::string id,input;
    // Nonempty only before rendezvous. No game data or invite crosses
    // this boundary. Read exactly one control byte, never TLS read-ahead.
    std::string route;
    std::size_t routeSent{};
    bool registered{};
    J pose=hidden();
    bool waiting{},secured{},joined{},closing{};
    Tick last{},start{};
    std::deque<Tick> chats;
    std::deque<std::string> output;
    std::size_t queued{},offset{};
    Link(){mbedtls_ssl_init(&ssl);}
    ~Link(){mbedtls_ssl_free(&ssl);}
    static int write(void* c,const unsigned char* data,std::size_t size){
        int n=int(::send(static_cast<Link*>(c)->socket.fd,reinterpret_cast<const char*>(data),int(size),flags));
        return n<0?(again()?MBEDTLS_ERR_SSL_WANT_WRITE:MBEDTLS_ERR_SSL_INTERNAL_ERROR):n;
    }
    static int read(void* c,unsigned char* data,std::size_t size){
        int n=int(::recv(static_cast<Link*>(c)->socket.fd,reinterpret_cast<char*>(data),int(size),0));
        return n<0?(again()?MBEDTLS_ERR_SSL_WANT_READ:MBEDTLS_ERR_SSL_INTERNAL_ERROR):n;
    }
    void init(Security& sec,Tick now){
        last=start=now;need(!mbedtls_ssl_setup(&ssl,&sec.cfg),"room.setup");
        mbedtls_ssl_set_bio(&ssl,this,write,read,nullptr);
    }
    bool queue(const J& msg){
        auto text=msg.dump()+"\n";
        if(text.size()>4096 || queued+text.size()>32768){closing=true;return false;}
        queued+=text.size();output.push_back(std::move(text));return true;
    }
    bool ready(Tick now,bool host){
        if(waiting){
            fd_set set,err;FD_ZERO(&set);FD_ZERO(&err);
#ifndef _WIN32
            need(socket.fd<FD_SETSIZE);
#endif
            FD_SET(socket.fd,&set);FD_SET(socket.fd,&err);
            timeval zero{};
            int n=::select(int(socket.fd)+1,nullptr,&set,&err,&zero);need(n>=0,"room.connect");
            if(!n)return false;
            int error=0;Len length=sizeof(error);
            need(!getsockopt(socket.fd,SOL_SOCKET,SO_ERROR,reinterpret_cast<char*>(&error),&length)&&!error,"room.connect");
            waiting=false;
        }
        if(!route.empty()){
            if(routeSent<route.size()){
                const auto* p=reinterpret_cast<const unsigned char*>(route.data()+routeSent);
                const auto n=write(this,p,route.size()-routeSent);
                if(n==MBEDTLS_ERR_SSL_WANT_WRITE)return false;
                need(n>0,"room.relay");
                routeSent+=std::size_t(n);
                if(routeSent!=route.size())return false;
            }
            unsigned char sig{};
            const auto n=read(this,&sig,1);
            if(n==MBEDTLS_ERR_SSL_WANT_READ)return false;
            need(n==1,"room.relay");
            if(host && sig=='W'){
                registered=true;last=now;return false;
            }
            need(sig=='G',"room.relay");
            route.clear();last=start=now;
        }
        if(secured)return true;
        auto n=mbedtls_ssl_handshake(&ssl);
        if(n==MBEDTLS_ERR_SSL_WANT_READ || n==MBEDTLS_ERR_SSL_WANT_WRITE)return false;
        need(!n,"room.authentication");secured=true;return true;
    }
    void flush(){
        for(int i=0;i<8&&!output.empty();i++){
            auto& s=output.front();
            int n=mbedtls_ssl_write(&ssl,reinterpret_cast<const unsigned char*>(s.data()+offset),s.size()-offset);
            if(n==MBEDTLS_ERR_SSL_WANT_READ || n==MBEDTLS_ERR_SSL_WANT_WRITE)return;
            need(n>0,"room.disconnect");
            offset+=std::size_t(n);
            if(offset==s.size()){queued-=s.size();output.pop_front();offset=0;}
        }
    }
    template<class Receive> void pump(Receive receive){
        flush();
        if(closing){need(!output.empty(),"room.closed");return;}
        char buf[4096];
        for(unsigned n=0;n<4;n++){
            int got=mbedtls_ssl_read(&ssl,reinterpret_cast<unsigned char*>(buf),sizeof(buf));
            if(got==MBEDTLS_ERR_SSL_WANT_READ || got==MBEDTLS_ERR_SSL_WANT_WRITE)break;
            need(got>0,"room.disconnect");
            input.append(buf,std::size_t(got));
            for(;;){
                const auto pos=input.find('\n');
                if(pos==input.npos)break;
                need(pos>0 && pos<4096);
                auto msg=J::parse(input.begin(),input.begin()+pos,[](int depth,J::parse_event_t,J&){
                    need(depth<6);return true;
                });
                input.erase(0,pos+1);
                need(msg.is_object());receive(msg);if(closing)break;
            }
            need(input.size()<4096);
            if(closing)break;
        }
        flush();
    }
};
}
std::string normalize(std::string_view code){
    std::string out;
    for(char c:code){
        if(c=='-'||c==' '||c=='\n'||c=='\r'||c=='\t')continue;
        if(c>='a'&&c<='z')c=char(c-'a'+'A');
        if(alphabet.find(c)==alphabet.npos || out.size()==20)return {};
        out+=c;
    }
    return out.size()==20?out:"";
}
std::string display(const std::string& id){
    if(!validId(id))return {};
    auto s=std::to_string(10000+std::stoul(id.substr(0,8),nullptr,16)%10000);
    return s.substr(1);
}
bool localAddress(std::string_view text){return permitted(ipv4(std::string(text)),true);}
bool relayAddress(std::string_view text){
    if(text.empty() || text.size()>15 || text.find_first_not_of("0123456789.")!=text.npos)return false;
    auto ip=ipv4(std::string(text));
    return (ip>>24)!=0 && (ip>>24)<224 && (ip>>16)!=0xa9fe &&
           (ip&255)!=255 && ((ip>>24)!=127 || ip==0x7f000001u);
}
bool validPose(const J& p){
    if(!p.is_object() || p.size()!=7 || !p.contains("scene") || !p.at("scene").is_string())return false;
    auto& scene=p.at("scene").get_ref<const std::string&>();
    if(scene.size()>31 || scene.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-")!=scene.npos)return false;
    for(const auto* k:{"x","y","z","yaw","actor","action"})if(!p.contains(k) || !p.at(k).is_number())return false;
    for(const auto* k:{"x","y","z"})if(!(std::abs(p.at(k).get<double>())<1e6))return false;
    return std::abs(p.at("yaw").get<double>())<=100 && p.at("actor").is_number_integer() && p.at("actor")>=0 &&
           p.at("actor")<=3 && p.at("action").is_number_integer() && p.at("action")>=0 && p.at("action")<=6;
}

struct Wire::Impl {
    Platform platform;
    Security tls;
    Options options;
    Socket server,discovery;
    std::vector<std::unique_ptr<Link>> links;
    int limit{};
    bool master{};
    std::string invite,id,topic;
    std::uint32_t relay{};
    Tick retry{},lastRoute{};
    bool listening()const{
        return !relay || std::any_of(links.begin(),links.end(),[](const auto& l){
            return l->joined || (!l->route.empty() && l->registered);
        });
    }
    Tick started{},broadcast{},publish{};
    J snapshots=J::array();
    std::vector<Message> inbox;
    std::deque<Tick> chats;
    std::size_t count()const{
        return std::count_if(links.begin(),links.end(),[](const auto& p){return p->joined;});
    }
    void connectTo(std::uint32_t ip,Tick now){
        // Separate route, not a relaxation of direct peer filtering.
        need(relay ? ip==relay : permitted(ip,options.lan),"room.address");
        auto target=endpoint(ip,relay?static_cast<unsigned short>(47462):options.port);
        auto l=std::make_unique<Link>();l->socket.open(SOCK_STREAM);
        if(::connect(l->socket.fd,reinterpret_cast<sockaddr*>(&target),sizeof(target))<0){
            need(again(),"room.connect");l->waiting=true;
        }
        l->init(tls,now);
        if(relay)l->route=topic;
        if(!master)l->queue({{"type","hello"},{"edition",options.edition}});
        links.push_back(std::move(l));discovery.reset();
    }
    void start(const Options& opt,int capacity,Tick now){
        options=opt;started=now;master=capacity>0;limit=capacity;
        need(!opt.edition.empty() && opt.edition.size()<=128 && opt.port>=1024);
        tls.init(master,invite);
        if(master)id=hex(tls.random().data(),10);
        if(relay){
            const auto input="pal4-room-rendezvous-v1:"+invite;
            unsigned char hash[32];
            need(!mbedtls_sha256(reinterpret_cast<const unsigned char*>(input.data()),input.size(),hash,0));
            topic=std::string(master?"P4R1 H ":"P4R1 J ")+hex(hash,16)+"\n";
            lastRoute=now;
            connectTo(relay,now);
            return; // Neither listener nor UDP discovery in this mode.
        }
        auto bindTo=endpoint(opt.lan?INADDR_ANY:INADDR_LOOPBACK,opt.port);
        if(master){
            server.open(SOCK_STREAM);
#ifdef _WIN32
            int one=1;setsockopt(server.fd,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,reinterpret_cast<const char*>(&one),sizeof(one));
#else
            int one=1;setsockopt(server.fd,SOL_SOCKET,SO_REUSEADDR,&one,sizeof(one));
#endif
            need(!::bind(server.fd,reinterpret_cast<sockaddr*>(&bindTo),sizeof(bindTo)) && !::listen(server.fd,10),"room.port");
            if(!opt.lan)return;
        }else if(!opt.address.empty() || !opt.lan){
            connectTo(opt.address.empty()?INADDR_LOOPBACK:ipv4(opt.address),now);return;
        }
        // Only a one-way discovery tag is visible on the LAN. The invite
        // itself is a TLS 1.3 PSK; no peer data is sent outside TLS.
        auto input="vk-room-discovery-v1:"+invite;
        unsigned char hash[32];
        need(!mbedtls_sha256(reinterpret_cast<const unsigned char*>(input.data()),input.size(),hash,0));
        topic="VK1"+hex(hash,16);
        discovery.open(SOCK_DGRAM);
        if(master)need(!::bind(discovery.fd,reinterpret_cast<sockaddr*>(&bindTo),sizeof(bindTo)),"room.port");
        else{
            int one=1;
            need(!setsockopt(discovery.fd,SOL_SOCKET,SO_BROADCAST,reinterpret_cast<const char*>(&one),sizeof(one)),"room.broadcast");
        }
    }
    void discover(Tick now){
        if(discovery.fd==invalid)return;
        if(!master && now>=broadcast){
            for(std::uint32_t ip:{std::uint32_t(INADDR_LOOPBACK),std::uint32_t(INADDR_BROADCAST)}){
                auto dst=endpoint(ip,options.port);
                (void)::sendto(discovery.fd,topic.data(),int(topic.size()),flags,reinterpret_cast<sockaddr*>(&dst),sizeof(dst));
            }
            broadcast=now+800;
        }
        for(unsigned i=0;i<8;i++){
            char buf[128];sockaddr_in peer{};Len size=sizeof(peer);
            int n=int(::recvfrom(discovery.fd,buf,sizeof(buf),0,reinterpret_cast<sockaddr*>(&peer),&size));
            if(n<0)return;
            if(!permitted(ntohl(peer.sin_addr.s_addr),true))continue;
            std::string_view text(buf,std::size_t(n));
            if(master && text==topic){
                const auto reply=topic+"!";
                (void)::sendto(discovery.fd,reply.data(),int(reply.size()),flags,reinterpret_cast<sockaddr*>(&peer),size);
            }else if(!master && text==topic+"!" && ntohs(peer.sin_port)==options.port){
                connectTo(ntohl(peer.sin_addr.s_addr),now);return;
            }
        }
    }
    void acceptOne(Tick now){
        if(links.size()>=10)return;
        sockaddr_in addr{};Len n=sizeof(addr);
        auto fd=::accept(server.fd,reinterpret_cast<sockaddr*>(&addr),&n);
        if(fd==invalid)return;
        auto l=std::make_unique<Link>();l->socket.adopt(fd);
        if(!permitted(ntohl(addr.sin_addr.s_addr),options.lan))return;
        l->init(tls,now);links.push_back(std::move(l));
    }
    void record(const std::string& from,const std::string& text){
        if(inbox.size()>=24)inbox.erase(inbox.begin());
        inbox.push_back({from,text});
    }
    void forward(const std::string& from,const std::string& text){
        if(master)for(auto& member:links)if(member->joined && member->id!=from)
            member->queue({{"type","chat"},{"id",from},{"text",text}});
        record(from,text);
    }
    void receive(Link& l,const J& msg,Tick now,const Check& valid){
        auto type=msg.at("type").get<std::string>();
        l.last=now;
        if(!l.joined){
            if(master){
                need(type=="hello" && msg.size()==2);
                if(msg.at("edition")!=options.edition || count()>=std::size_t(limit-1)){
                    l.queue({{"type",msg.at("edition")!=options.edition?"version":"full"}});l.closing=true;return;
                }
                l.id=hex(tls.random().data(),10);
                l.queue({{"type","welcome"},{"edition",options.edition},{"capacity",limit},{"id",l.id}});
                publish=0;
            }else{
                need(type!="full","room.full");need(type!="version","room.version");
                need(type=="welcome" && msg.size()==4 && msg.at("edition")==options.edition);
                need(msg.at("capacity").is_number_integer() && msg.at("capacity")>=2 && msg.at("capacity")<=8);
                limit=msg.at("capacity").get<int>();id=msg.at("id").get<std::string>();need(validId(id));
            }
            l.joined=true;return;
        }
        if(type=="chat"){
            need(msg.size()==(master?2u:3u));
            auto text=msg.at("text").get<std::string>();
            need(text.size()<=480 && !text.empty());
            if(!allow(l.chats,now)&&master)return;
            const auto sender=master?l.id:msg.at("id").get<std::string>();
            if(!master && !std::any_of(snapshots.begin(),snapshots.end(),[&](const J& s){return s.at("id")==sender;}))return;
            need(valid(text));forward(sender,text);return;
        }
        if(master){
            need(type=="pose" && msg.size()==2 && validPose(msg.at("pose")));l.pose=msg.at("pose");
        }else{
            need(type=="peers" && msg.size()==2);
            auto& rows=msg.at("peers");
            need(rows.is_array() && !rows.empty() && rows.size()<std::size_t(limit));
            std::set<std::string> ids{id};
            for(auto p:rows){
                auto who=p.at("id").get<std::string>();p.erase("id");
                need(validId(who) && ids.insert(who).second && validPose(p));
            }
            snapshots=rows;
        }
    }
    void step(Tick now,const J& pose,const Check& valid){
        if(!master && !count())need(now-started<12000,"room.timeout");
        discover(now);
        if(master && !relay)acceptOne(now);
        if(master && relay){
            if(listening())lastRoute=now;
            need(now-lastRoute<12000,"room.relay");
            // One outbound standby connection per room. Replenish it
            // after pairing, including at capacity (TLS sends room.full).
            if(now>=retry && links.size()<10 &&
               std::none_of(links.begin(),links.end(),[](const auto& p){return !p->route.empty();})){
                try{connectTo(relay,now);}
                catch(const std::exception&){retry=now+2000;}
            }
        }
        for(auto it=links.begin();it!=links.end();){
            auto& l=**it;
            try{
                need(now-l.last<7000 && (l.joined || (master && l.registered && !l.route.empty()) ||
                     now-l.start<6000),"room.timeout");
                if(l.ready(now,master))l.pump([&](const auto& message){receive(l,message,now,valid);});
                ++it;
            }catch(const std::exception&){
                if(!master)throw;
                if(!l.route.empty())retry=now+1500;
                it=links.erase(it);publish=0;
            }
        }
        if(now<publish)return;
        publish=now+100;
        auto local=validPose(pose)?pose:hidden();
        if(master){
            snapshots=J::array();
            for(auto& l:links)if(l->joined){
                auto p=l->pose;p["id"]=l->id;snapshots.push_back(std::move(p));
            }
            local["id"]=id;
            for(auto& l:links)if(l->joined){
                auto rows=J::array();rows.push_back(local);
                for(auto& other:snapshots)if(other.at("id")!=l->id)rows.push_back(other);
                l->queue({{"type","peers"},{"peers",std::move(rows)}});
            }
        }else if(!links.empty() && links.front()->joined)links.front()->queue({{"type","pose"},{"pose",local}});
    }
};
Wire::Wire()=default;
Wire::~Wire()=default;
void Wire::host(const Options& o,int n,Tick now){
    need(!impl && n>=2 && n<=8);
    auto s=std::make_unique<Impl>();s->start(o,n,now);impl=std::move(s);
}
void Wire::join(const Options& o,std::string code,Tick now){
    need(!impl);auto s=std::make_unique<Impl>();s->invite=normalize(code);
    need(!s->invite.empty(),"room.invite");s->start(o,0,now);impl=std::move(s);
}
void Wire::hostVia(const Options& o,int n,Tick now,std::string_view target){
    need(!impl && o.lan && n>=2 && n<=8 && relayAddress(target),"room.relay");
    auto s=std::make_unique<Impl>();s->relay=ipv4(std::string(target));
    s->start(o,n,now);impl=std::move(s);
}
void Wire::joinVia(const Options& o,std::string code,Tick now,std::string_view target){
    need(!impl && o.lan && relayAddress(target),"room.relay");
    auto s=std::make_unique<Impl>();s->invite=normalize(code);
    need(!s->invite.empty(),"room.invite");s->relay=ipv4(std::string(target));
    s->start(o,0,now);impl=std::move(s);
}
void Wire::stop(){impl.reset();}
bool Wire::active()const{return !!impl;}
bool Wire::hosting()const{return impl && impl->master;}
bool Wire::connected()const{return impl && (impl->master ? impl->listening() : impl->count()!=0);}
int Wire::capacity()const{return impl?impl->limit:0;}
std::string Wire::code()const{return hosting()?impl->invite:"";}
std::string Wire::self()const{return impl?impl->id:"";}
J Wire::peers()const{return impl?impl->snapshots:J::array();}
std::vector<Message> Wire::drain(){return impl?std::exchange(impl->inbox,std::vector<Message>{}):std::vector<Message>{};}
void Wire::step(Tick t,const J& local,const Check& valid){if(impl)impl->step(t,local,valid);}
bool Wire::send(Tick t,const std::string& text,const Check& valid){
    if(!connected() || !impl->count() || text.empty() || text.size()>480 || !valid(text) || !allow(impl->chats,t))return false;
    if(!hosting() && !impl->links.front()->queue({{"type","chat"},{"text",text}}))return false;
    impl->forward(impl->id,text);return true;
}
} // namespace pal4::mods::room
