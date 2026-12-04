#include "core/scene/native_gob_config_document.h"
#include "core/objects/native_base_object_memory.h"
#include "core/resources/binary_xml_config.h"

#include <array>
#include <cstdio>
#include <new>
#include <stdexcept>

namespace {
void Check(bool ok,const char* message) {if(!ok)throw std::runtime_error(message);}
class Storage final : public pal4::IStringBufferStorageRuntime {
public:
    pal4::NativeBaseObjectMemory memory;
    unsigned calls{},fail_at{};
    std::uint32_t Allocate(std::uint32_t n) override {
        if(++calls==fail_at)throw std::bad_alloc{};
        return memory.Allocate(n);
    }
    std::uint32_t Free(std::uint32_t p) override {return memory.Free(p);}
    std::uint32_t ReadDword(std::uint32_t p) override {return memory.ReadDword(p);}
    void WriteDword(std::uint32_t p,std::uint32_t v) override {memory.WriteDword(p,v);}
    void WriteByte(std::uint32_t p,std::uint8_t v) override {memory.WriteByte(p,v);}
};
pal4::BinaryXmlConfig Source() {
    const pal4::BinaryXmlNode condition{"PAL4_GameObject-machine-condition",{{"test",1u,std::int32_t{7}}},{}};
    const pal4::BinaryXmlNode machine{"PAL4_GameObject-machine",{{"PAL4_GameObject-machine-repeat",1u,std::int32_t{3}}},{condition}};
    const pal4::BinaryXmlNode parameters{"PAL4-GameObject-Parameters",{},{machine}};
    const pal4::BinaryXmlNode root{"PAL4-GameObject",{{"PAL4-GameObject-object-scale",2u,1.0f}},{parameters}};
    const auto bytes=pal4::BinaryXmlConfig::Serialize(root);
    pal4::BinaryXmlConfig source;
    Check(bytes && source.Parse(*bytes),"valid retained GOB source");return source;
}
}
int main() try {
    const auto source=Source();
    // Exercise the configuration that exists between model initialization and
    // scene-record loading, including Machine base nodes of derived objects.
    for(const auto type : {2u,3u,4u,5u,6u,7u,8u,10u}) {
        Storage storage;std::array<std::uint32_t,113> object{};
        {
            pal4::NativeGobConfigDocument config(storage,reinterpret_cast<std::uint32_t>(object.data()),type);
            auto& docs=config.Documents();
            const auto parameters=docs.FindChild(config.Address(),"PAL4-GameObject-Parameters");
            Check(parameters!=0u,"model initialization creates the actual parameter owner");
            const bool machine_base=type==2u || type==5u || type==10u;
            const auto machine=docs.FindChild(parameters,"PAL4_GameObject-machine");
            Check(bool(machine)==machine_base,"Machine configuration follows real GOB inheritance");
            if(machine_base) {
                Check(docs.ChildCount(machine)==5u,"Machine starts with five condition nodes");
                for(std::uint32_t i=0;i<5u;++i)
                    Check(docs.NodeName(docs.ChildAt(machine,i))=="PAL4_GameObject-machine-condition",
                          "default conditions preserve their original names and order");
                docs.WriteIntAttribute(machine,"PAL4_GameObject-machine-repeat",9);
                Check(docs.AttributeToInt(docs.FindNumericAttribute(machine,"PAL4_GameObject-machine-repeat"),0)==9,
                      "default configuration is usable before scene-record loading");
            }
            const char* section=type==2u?"PAL4_GAMEOBJECT_float":type==3u?"PAL4-GameObject-sound":
                type==4u?"PAL4_GameObject-climb":type==6u?"PAL4_GameObject-action":
                type==7u?"PAL4_GameObject-getItem":type==8u?"PAL4_GameObject-effect":
                type==10u?"PAL4_GameObject-obstacle":nullptr;
            if(section) Check(docs.FindChild(parameters,section)!=0u,"derived initializer creates its actual section");
            const auto address=config.Address();config.Load(source);
            Check(config.Address()==address && docs.DocumentCount()==4u,
                  "record loading replaces defaults in the same retained document");
            const auto loaded=docs.FindChild(docs.FindChild(address,"PAL4-GameObject-Parameters"),"PAL4_GameObject-machine");
            Check(docs.ChildCount(loaded)==1u &&
                      docs.AttributeToInt(docs.FindNumericAttribute(loaded,"PAL4_GameObject-machine-repeat"),0)==3,
                  "record fields replace the default values and default condition array");
        }
        Check(!object[112] && storage.memory.OutstandingAllocations()==0u,
              "typed default and loaded configuration retire all actual nodes");
        bool success{};
        for(unsigned failure=1u;failure<384u;++failure) {
            Storage failing;failing.fail_at=failure;object.fill(0u);bool failed{};
            try {
                pal4::NativeGobConfigDocument config(failing,reinterpret_cast<std::uint32_t>(object.data()),source,type);
            } catch(const std::bad_alloc&) {failed=true;}
            Check(!object[112] && failing.memory.OutstandingAllocations()==0u,
                  "every derived-default or record-load failure retires the retained root");
            if(!failed){success=true;break;}
        }
        Check(success,"typed configuration allocation-failure sweep reaches success");
    }
    bool reload_completed{};
    for(unsigned failure=1u;failure<160u;++failure) {
        Storage storage;std::array<std::uint32_t,113> object{};bool failed{};
        {
            pal4::NativeGobConfigDocument config(storage,reinterpret_cast<std::uint32_t>(object.data()),10u);
            const auto address=config.Address();storage.fail_at=storage.calls+failure;
            try {config.Load(source);} catch(const std::bad_alloc&) {failed=true;}
            Check(config.Address()==address,"record load failure preserves the actual root owner");
            storage.fail_at=0u;config.Load(source);
            Check(config.Address()==address && config.Documents().DocumentCount()==4u,
                  "record load retries on the same root after each allocation failure");
        }
        Check(!object[112] && storage.memory.OutstandingAllocations()==0u,
              "failed load and retry retire without default-node or parsed-node leaks");
        if(!failed){reload_completed=true;break;}
    }
    Check(reload_completed,"record load retry fault sweep reaches success");
    bool completed{};
    for(unsigned failure=1u;failure<160u;++failure) {
        Storage storage;storage.fail_at=failure;
        std::array<std::uint32_t,113> object{};
        bool failed{};
        try {
            pal4::NativeGobConfigDocument config(storage,reinterpret_cast<std::uint32_t>(object.data()),source);
            Check(config.Address()==object[112] && config.Address()!=0u,"GOB+1C0 owns actual native document");
            auto& docs=config.Documents();
            Check(docs.NodeName(config.Address())=="PAL4-GameObject" && docs.DocumentCount()==4u,
                "native GOB source retains all four document nodes");
            const auto parameters=docs.FindChild(config.Address(),"PAL4-GameObject-Parameters");
            const auto machine=docs.FindChild(parameters,"PAL4_GameObject-machine");
            Check(docs.AttributeToInt(docs.FindNumericAttribute(machine,"PAL4_GameObject-machine-repeat"),0)==3,
                "retained machine field is readable");
            config.Reset();config.Reset();
            Check(object[112]==0u && docs.DocumentCount()==0u,"GOB configuration reset clears its slot and references");
        } catch(const std::bad_alloc&){failed=true;}
        if(object[112] || storage.memory.OutstandingAllocations()!=0u)
            std::fprintf(stderr,"failure=%u calls=%u slot=%08x outstanding=%zu\n",failure,storage.calls,object[112],storage.memory.OutstandingAllocations());
        Check(!object[112] && storage.memory.OutstandingAllocations()==0u,
            "GOB creation/parse failure releases every allocation and clears slot");
        if(!failed){completed=true;break;}
    }
    Check(completed,"bounded GOB configuration fault sweep reaches success");
    {
        Storage storage;std::array<std::uint32_t,113> object{};
        {
            pal4::NativeGobConfigDocument config(storage,reinterpret_cast<std::uint32_t>(object.data()),source);
            const auto document=config.Address();
            config.Documents().DestroyDocument(document);(void)storage.Free(document);object[112]=0u;
        }
        Check(storage.memory.OutstandingAllocations()==0u,"ordinary GOB cleanup followed by owner destruction is not a double free");
    }
    std::puts("Native retained GOB XML construction/parse rollback and cleanup PASS");return 0;
} catch(const std::exception& e) {std::fprintf(stderr,"FAIL: %s\n",e.what());return 1;}
