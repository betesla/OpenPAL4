#include "core/effects/geometry_queue_order.h"
#include "core/compat/rw_geometry_plugin.h"
#include <bit>
#include <cmath>
#include <vector>
#include <random>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string_view>
namespace {
using namespace pal4;
using namespace pal4::portable;
class Queue final : public IRwGeometryPluginRuntime {
    static constexpr std::uint32_t array=16, records=256, atoms=0x10000000;
    std::vector<std::uint32_t> words;
    std::uint32_t end{};
public:
    std::vector<std::uint32_t> output, ids;
    explicit Queue(std::span<const GeometryQueueEntry> entries) {
        if(entries.size()>1000000)throw std::invalid_argument("geometry queue capacity exceeded");
        for(std::uint32_t i=0;i<entries.size();++i){
            if(!std::isfinite(entries[i].distance)||entries[i].distance<0)throw std::invalid_argument("invalid geometry queue distance");
            words.push_back(atoms+32*i);words.push_back(std::bit_cast<std::uint32_t>(entries[i].distance));ids.push_back(entries[i].id);
        }
        end=records+static_cast<std::uint32_t>(words.size()*4);
        (void)RwGeometryPlugin::SortAtomicGeometries({1,16},array,*this);
        if(output.size()!=entries.size() || end!=records)throw std::logic_error("original queue did not drain");
    }
    std::uint32_t ReadWord(std::uint32_t address) override {
        if(address==array+4)return records;
        if(address==array+8)return end;
        if(address>=records && address<records+words.size()*4 && address%4==0)return words.at((address-records)/4);
        if(address>=atoms+16 && (address-atoms)%32==16 && (address-atoms)/32<ids.size())return 1;
        throw std::logic_error("unbound original queue read");
    }
    void WriteWord(std::uint32_t address,std::uint32_t value) override {
        if(address==array+8){end=value;return;}
        if(address>=records && address<records+words.size()*4 && address%4==0){words.at((address-records)/4)=value;return;}
        throw std::logic_error("unbound original queue write");
    }
    void InvokeAtomicRenderCallback(std::uint32_t callback,std::uint32_t atomic) override {
        if(callback!=1 || atomic<atoms || (atomic-atoms)%32)throw std::logic_error("unbound original queue callback");
        output.push_back(ids.at((atomic-atoms)/32));
    }
    std::uint32_t DefaultAtomicRenderCallback() override {throw std::logic_error("queue only invokes saved callbacks");}
    std::int32_t RegisterEnginePlugin(std::uint32_t,std::uint32_t) override {throw std::logic_error("queue does not register plugins");}
    std::int32_t RegisterGeometryPlugin(std::uint32_t,std::uint32_t) override {throw std::logic_error("queue does not register plugins");}
    std::int32_t RegisterGeometryStream(std::uint32_t) override {throw std::logic_error("queue does not register streams");}
    void ForAllAtomics(std::uint32_t,std::uint32_t,RwAtomicProcessContext*) override {throw std::logic_error("queue does not traverse clumps");}
    void ResyncInterpolatedSphere(std::uint32_t) override {throw std::logic_error("queue does not interpolate");}
    std::uint32_t GetObjectTransform(std::uint32_t) override {throw std::logic_error("queue does not own transforms");}
    RwPluginVector3 CalculatePosition(std::uint32_t,std::uint32_t) override {throw std::logic_error("queue does not transform points");}
    void ForAllMaterials(std::uint32_t,std::uint32_t,RwAtomicProcessContext&) override {throw std::logic_error("queue does not traverse materials");}
    std::uint8_t ReadByte(std::uint32_t) override {throw std::logic_error("queue has only word records");}
    std::uint32_t CreateImage(std::uint32_t,std::uint32_t,std::uint32_t) override {throw std::logic_error("queue does not create images");}
    void AllocateImagePixels(std::uint32_t) override {throw std::logic_error("queue does not allocate pixels");}
    void SetImageFromRaster(std::uint32_t,std::uint32_t) override {throw std::logic_error("queue does not decode rasters");}
    void DestroyImage(std::uint32_t) override {throw std::logic_error("queue does not destroy images");}
    std::uint32_t AllocateBytes(std::uint32_t) override {throw std::logic_error("queue records are preallocated");}
    void FreeBytes(std::uint32_t) override {throw std::logic_error("queue records use native ownership");}
};
void Differential() {
    std::mt19937 random(9137);
    for (unsigned count : {0u, 1u, 15u, 16u, 17u, 31u, 32u, 63u, 127u, 257u}) {
        for (unsigned mode = 0; mode < 6; ++mode) {
            std::vector<GeometryQueueEntry> entries;
            for (unsigned i = 0; i < count; ++i) {
                float distance = mode == 0 ? 1.f : mode == 1 ? float(i) : mode == 2 ? float(count-i) : float(random() % (mode == 3 ? 3 : 1000));
                entries.push_back({i, distance});
            }
            if (OriginalGeometryQueueOrder(entries) != Queue(entries).output)
                throw std::runtime_error("runtime adapter differential mismatch");
        }
    }
}
}
int main(int argc,char** argv)try{
    Differential();
    if(argc==2 && std::string_view(argv[1])=="--differential")return 0;
    if(argc!=2)throw std::runtime_error("expected original queue capture binary");
    std::ifstream in(argv[1],std::ios::binary);const auto word=[&]{std::uint32_t v{};in.read(reinterpret_cast<char*>(&v),4);if(!in)throw std::runtime_error("truncated original queue capture");return v;};
    const auto cases=word();if(!cases||cases>64)throw std::runtime_error("invalid case count");
    for(unsigned c=0;c<cases;++c){const auto role=word(),count=word();if(count>1000000)throw std::runtime_error("unbounded queue capture");std::vector<pal4::portable::GeometryQueueEntry> entries;
        for(unsigned i=0;i<count;++i){const auto id=word(),bits=word();entries.push_back({id,std::bit_cast<float>(bits)});}
        std::vector<std::uint32_t> expected;for(unsigned i=0;i<count;++i)expected.push_back(word());
        if(pal4::portable::OriginalGeometryQueueOrder(entries)!=expected)throw std::runtime_error("captured original callback order differs");
        std::cout<<"original queue="<<role<<" entries="<<count<<" callback order exact\n";
    }
    if(in.peek()!=std::char_traits<char>::eof())throw std::runtime_error("trailing queue capture");return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
