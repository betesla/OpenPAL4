#include "core/effects/geometry_queue_order.h"
#include "core/compat/rw_geometry_plugin.h"
#include <bit>
#include <cmath>
#include <stdexcept>

namespace pal4::portable {
namespace {
// A bounded address view over queue records only, not an x86 process image.
// Reuses the existing original game sorter and its callback/clear sequence.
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
}
std::vector<std::uint32_t> OriginalGeometryQueueOrder(std::span<const GeometryQueueEntry> entries){return Queue(entries).output;}
float OriginalGeometryQueueDistance(const float* point,const float* camera){
    return RwGeometryPlugin::CalculateSquaredDistance({point[0],point[1],point[2]},{camera[0],camera[1],camera[2]});
}
}
