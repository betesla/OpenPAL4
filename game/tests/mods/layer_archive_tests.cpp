#include "core/saves/layer_publication.h"
#include "core/saves/layer_bindings.h"
#include "core/saves/layer_branch.h"
#include "core/saves/slot_publication.h"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <iterator>

namespace {
using namespace pal4::portable;
namespace fs=std::filesystem;
using Bytes=std::vector<std::byte>;

void Check(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}
template<class F> void Reject(F fn,const char* reason) {
    try { fn(); } catch(const std::exception&) {return;}
    throw std::runtime_error(reason);
}
Bytes Read(const fs::path& file) {
    std::ifstream input(file,std::ios::binary);
    std::string data(std::istreambuf_iterator<char>(input),{});
    const auto view=std::as_bytes(std::span(data));
    return {view.begin(),view.end()};
}
void Write(const fs::path& file,const Bytes& data) {
    std::ofstream out(file,std::ios::binary|std::ios::trunc);
    out.write(reinterpret_cast<const char*>(data.data()),static_cast<std::streamsize>(data.size()));
    out.close();
    Check(bool(out),"failed to write fixture");
}
struct Scratch {
    fs::path path=fs::temp_directory_path()/("pal4-layer-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    Scratch(){Check(fs::create_directory(path),"scratch collision");}
    ~Scratch(){std::error_code ignored;fs::remove_all(path,ignored);}
};

void RecoveryForks(){
    Scratch scratch;
    const auto live=scratch.path/"0.dat",stage=scratch.path/"0.dat.tmp";
    auto origin=AdvanceSaveLayers({},"manual");
    origin.lock="wallet+story";
    origin.layers.push_back({"demo.bundle","signer","venue.1",1,{},{std::byte{1}}});
    auto frame=[&](std::string key,unsigned progress){
        auto next=AdvanceSaveLayers(origin,std::move(key));
        const Bytes base{std::byte(progress)};
        return EncodeLayerArchive(next,base);
    };
    auto rotate=[&](const Bytes& data,bool publish=true){
        Write(stage,data);
        const auto branch=RetainCompatibilityBranch(live,stage,true);
        if(publish){
            RetainLayeredSave(live);
            fs::rename(stage,live);
        }
        return branch;
    };
    ResetLayerRecoverySession();
    const auto one=frame("resume.1",1),two=frame("resume.2",2);
    Check(rotate(one).empty() && rotate(two).empty(),"normal background saves forked");
    // System load of the old numbered slot: the next .resume is a sibling
    // with identical layer metadata but different original story progress.
    ResetLayerRecoverySession();
    const auto first=frame("replay.1",3),second=frame("replay.2",4);
    const auto branch=rotate(first);
    Check(!branch.empty() && Read(branch)==two,"reload lost prior recovery head");
    Check(rotate(second).empty() && Read(PreviousSavePath(live))==first &&
          Read(branch)==two,"later .previous rotation destroyed branch");
    // A staging failure leaves the old file live. A stale cursor is not
    // evidence that the attempted replacement was actually published.
    Check(rotate(frame("aborted",5),false).empty() && Read(live)==second,"bad failed stage");
    const auto retained=rotate(frame("after-failure",6));
    Check(!retained.empty() && Read(retained)==second,"failed stage granted false continuity");
    const auto parent=DecodeLayerArchive(Read(live)).state;
    const auto direct=AdvanceSaveLayers(parent,"payment");
    ResetLayerRecoverySession();
    Check(rotate(EncodeLayerArchive(direct,Bytes{std::byte{7}})).empty(),"direct child incorrectly forked");
    ResetLayerRecoverySession();
}

void MultiNamespace(){
    const Bytes mystery{std::byte{0xff},std::byte{0x31},std::byte{0x00}},base{std::byte{1}};
    SaveLayers current=AdvanceSaveLayers({},"chapter");
    const std::string id="demo.bundle",author="author-key";
    const SaveLayer old{id,author,"story-node:1",1,{},mystery};
    current.layers.push_back(old);
    const auto legacy=current;
    LayerRegistry known{{id,{author,1,{},{}}}};
    const records::Key first{"task","chapter-a"},second{"task","chapter-b"};
    auto update=[&](SaveLayers& next){
        records::Put(next,known,first,{id,author,"map/1",1,{},mystery});
        records::Put(next,known,second,{id,author,"map/2",1,{},{std::byte{4}}});
        records::Put(next,known,records::outfit,{id,author,"",1,{},{std::byte{5}}});
        next=AdvanceSaveLayers(next,"branch");
    };
    Check(records::Mount(current,known,records::nodes).active.at(id)==old,"v1 checkpoint inaccessible");
    Reject([&]{records::Commit(current,update,[](const auto&){throw std::runtime_error("disk full");});},
           "failed publish acknowledged");
    Check(current==legacy,"partial multi-record update");
    Bytes archive;
    records::Commit(current,update,[&](const auto& next){archive=EncodeLayerArchive(next,base);});
    const auto cold=DecodeLayerArchive(archive);
    Check(current.layers.size()==1 && cold.state==current && std::ranges::equal(cold.base,base) &&
          !branch_detail::Continues(legacy,current,false),"legacy branch not protected");
    Check(records::Mount(current,known,records::nodes).active.at(id)==old &&
          records::Mount(current,known,first).active.at(id).payload==mystery &&
          records::Mount(current,known,second).active.at(id).payload==Bytes{std::byte{4}},
          "record instance overlap");
    Check(records::Mount(current,{},first).active.empty() && EncodeLayerArchive(current,base)==archive,
          "disabled owner bytes changed");
    auto foreign=known;
    foreign.at(id).author="different";
    Check(records::Mount(current,foreign,first).suspended.at(id)=="author","foreign record mounted");
    Reject([&]{records::Put(current,foreign,records::nodes,old);},"foreign writer replaced record");
    auto migrated=AdvanceSaveLayers(current,"upgrade");
    known.at(id).schema=2;
    known.at(id).migrate=[](auto,auto)->Bytes{throw std::runtime_error("bad schema");};
    Check(records::Mount(current,known,first).suspended.at(id)=="migration","failed migration mounted");
    Reject([&]{records::Put(migrated,known,first,{id,author,"map/1",2,{},mystery});},
           "writer bypassed a failed migration");
    Check(migrated.layers==current.layers,"migration failure mutated branch");
    known.at(id).migrate=[](auto,auto){return Bytes{std::byte{6}};};
    records::Put(migrated,known,first,records::Mount(current,known,first).active.at(id));
    Check(!branch_detail::Continues(current,migrated,false) && current==cold.state &&
          records::Open(migrated.layers.front()).at(records::nodes)==old &&
          records::Open(migrated.layers.front()).at(first).schema==2,"inner upgrade lost fallback");
    auto corrupted=current;
    corrupted.layers.front().payload.back()^=std::byte{1};
    Check(records::Mount(corrupted,known,first).suspended.at(id)=="schema","bad inner CRC accepted");
    Reject([&]{records::Put(corrupted,known,first,{id,author,"map/1",2,{},mystery});},
           "corrupt directory replaced");
    auto blocked=current;
    known.at(id)={author,1,{},{}};
    Reject([&]{records::Put(blocked,known,{"task","missing"},{id,author,"",1,{"absent"},mystery});},
           "missing namespace dependency ignored");
    Check(blocked==current,"dependency failure modified sibling namespace");
}

void Test() {
    RecoveryForks();
    MultiNamespace();
    // A valid old prefix (one marker byte and 52 bytes of header), not a
    // claim that this synthetic input is a full gameplay snapshot.
    Bytes base(57); base[0]=std::byte{1}; base[4]=std::byte{0x61}; base[53]=std::byte{1};
    auto legacy=DecodeLayerArchive(base);
    Check(!legacy.layered && legacy.base.data()==base.data() && !HasSaveLayers(legacy.state),
          "legacy DAT should not be wrapped on read");
    auto first=AdvanceSaveLayers(legacy.state,"one");
    first.lock="config-a";
    const Bytes mystery{std::byte{0xff},std::byte{0},std::byte{0xaa}};
    first.layers.push_back({"demo.unknown","key-a","base-v1",19,{"demo.other"},mystery});
    first.layers.push_back({"demo.style","key-b","base-v1",1,{},{}});
    LayerRegistry registry{{"demo.style",{"key-b",1,{}, {}}}};
    const auto untouched=first;
    auto mount=MountLayers(first,first.world,registry);
    Check(mount.needs_branch && mount.active.contains("demo.style") &&
          mount.suspended.at("demo.unknown")=="missing","uninstalled owner was mounted");
    Reject([&]{MountLayers(first,"other.world",registry);},"foreign base accepted");
    registry["demo.unknown"]={"key-c",19,{},{}};
    Check(MountLayers(first,first.world,registry).suspended.at("demo.unknown")=="author","author changed");
    registry["demo.unknown"].author="key-a";
    Check(MountLayers(first,first.world,registry).suspended.at("demo.unknown")=="dependency","missing dep");
    auto eraseDeps=first.layers[0];
    eraseDeps.dependencies.clear();
    Reject([&]{PutLayer(first,registry,eraseDeps);},"write stripped dormant map dependency");
    Check(first==untouched,"dormant payload changed");
    registry["demo.other"]={"key-d",1,{},{}};
    auto cycle=first;
    cycle.layers.push_back({"demo.other","key-d","",1,{"demo.unknown"},mystery});
    cycle.layers[1].dependencies={"demo.unknown"};
    const auto blocked=MountLayers(cycle,first.world,registry);
    Check(blocked.active.empty() && blocked.suspended.size()==3,"cyclic map dependency activated");
    Reject([&]{PutLayer(cycle,registry,cycle.layers[1]);},"dependent overwrote dormant task");
    registry["demo.style"].compatible=[](auto s){return s=="base-v2";};
    Check(MountLayers(first,first.world,registry).suspended.at("demo.style")=="baseline","wrong chapter");
    Reject([&]{PutLayer(first,registry,first.layers[1]);},"overwriting newer progress");
    registry["demo.style"]={"key-b",2,{},[](auto,auto)->Bytes{throw std::runtime_error("interrupted");}};
    Reject([&]{MountLayers(first,first.world,registry);},"migration interrupted");
    registry["demo.style"].migrate=[](auto,auto){return Bytes{std::byte{22}};};
    mount=MountLayers(first,first.world,registry);
    Check(mount.needs_branch && mount.active.at("demo.style").schema==2 &&
          mount.active.at("demo.unknown").payload==mystery && first==untouched,"migration must fork");
    const Bytes preview{std::byte{137},std::byte{80}}, runtime{std::byte{9},std::byte{1}};
    const auto data=EncodeLayerArchive(first,base,preview);
    auto loaded=DecodeLayerArchive(data);
    Check(loaded.layered && loaded.state==first && std::ranges::equal(loaded.base,base) &&
          std::ranges::equal(loaded.preview,preview) && loaded.runtime.empty(),"layer envelope round trip");
    auto second=AdvanceSaveLayers(loaded.state,"two");
    second.lock="config-b";
    second.layers[1].payload.push_back(std::byte{3});
    base[5]=std::byte{2};
    const auto next=EncodeLayerArchive(second,base,{},runtime);
    auto branch=DecodeLayerArchive(next);
    Check(branch.state.parent=="one" && branch.state.lineage=="one" &&
          branch.state.layers[0]==first.layers[0] && branch.state.layers[1]!=first.layers[1] &&
          std::ranges::equal(branch.runtime,runtime) && std::ranges::equal(branch.base,base) &&
          loaded.base[5]==std::byte{} && loaded.state.layers[1].payload.empty(),"branch contamination");
    auto duplicate=first;
    duplicate.layers.push_back(first.layers.front());
    Reject([&]{EncodeLayerArchive(duplicate,base);},"duplicate identity accepted");
    Reject([&]{EncodeLayerArchive(first,data);},"nested save accepted");
    Reject([&]{AdvanceSaveLayers(first,"one");},"reused snapshot identity");
    const std::string_view standard="123456789";
    Check(layer_detail::Crc(std::as_bytes(std::span(standard)))==0xcbf43926u,"wrong CRC-32 variant");
    for(std::size_t i=8;i<data.size();++i) {
        auto damaged=data; damaged[i]^=std::byte{1};
        Reject([&]{DecodeLayerArchive(damaged);},"corruption accepted");
        Reject([&]{DecodeLayerArchive(std::span(data).first(i));},"truncation accepted");
    }
    auto corrupt=data;
    const auto at=std::ranges::search(corrupt,mystery).begin();
    Check(at!=corrupt.end(),"fixture lacks opaque bytes");
    *at^=std::byte{1};
    const auto crc=layer_detail::Crc(std::span(corrupt).first(corrupt.size()-4));
    for(unsigned i=0;i<4;++i)corrupt[corrupt.size()-4+i]=std::byte((crc>>(8*i))&255u);
    Reject([&]{DecodeLayerArchive(corrupt);},"per-layer integrity not checked");

    Scratch scratch;
    auto publish=[&](const Bytes& bytes) {
        SlotPublication slot(scratch.path,8);
        Write(slot.Archive(),bytes); Write(slot.Preview(),preview);
        slot.Commit();
    };
    const auto live=scratch.path/"8.dat", previous=PreviousSavePath(live);
    publish(data);
    const auto updated=EncodeLayerArchive(second,base,preview);
    publish(updated);
    Check(Read(live)==updated && Read(previous)==data,"previous generation missing");
    const auto dir=scratch.path/".pal4-branches";
    const auto branchPath=fs::directory_iterator(dir)->path();
    Check(Read(branchPath)==data,"compatibility branch missing");
    auto third=AdvanceSaveLayers(second,"three");
    publish(EncodeLayerArchive(third,base,preview));
    Check(Read(previous)==updated && Read(branchPath)==data,"rolling backup replaced compatibility branch");
    Write(live,corrupt);
    Reject([&]{publish(base);},"overwrote a damaged save with an empty layer set");
    Check(Read(live)==corrupt && Read(previous)==updated && Read(branchPath)==data,"rejection changed original or backup");
}
} // namespace

int main() try {
    Test();
    std::cout<<"Layered DAT: legacy, branch, opaque bytes, CRC and publication passed\n";
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
