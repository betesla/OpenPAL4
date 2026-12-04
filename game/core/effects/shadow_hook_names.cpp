#include "core/effects/shadow_atomic_flags.h"
#include "core/objects/object_memory.h"
#include "core/scene/clump_manager.h"
#include "core/base/text_file_scanner.h"
#include <cctype>
#include <map>
#include <stdexcept>
namespace pal4::portable {
namespace {
[[noreturn]] void Unsupported(){throw std::logic_error("shadow hook view does not own clump singleton/container");}
// Keep the original scanner and CRT I/O, with exception-safe file retirement.
class Scanner final:public ITextFileScannerRuntime {
    CrtTextFileScannerRuntime crt_;void* open_{};
public:
    explicit Scanner(ITextFilePairSink& sink):crt_(sink){}
    ~Scanner(){if(open_)crt_.Close(open_);}
    void* OpenRead(const char* path)override{return open_=crt_.OpenRead(path);}
    bool EndOfFile(void* file)override{return crt_.EndOfFile(file);}
    void ReadChunk(void* file,char* buffer,int capacity)override{crt_.ReadChunk(file,buffer,capacity);}
    void Close(void* file)override{crt_.Close(file);open_=nullptr;}
    void InsertPair(std::string_view first,std::string_view second)override{crt_.InsertPair(first,second);}
};
}
struct ShadowHookNames::Impl final:IClumpManagerRuntime,ITextFilePairSink {
    ObjectMemory memory;
    std::uint32_t manager=memory.Allocate(16),query=memory.Allocate(12);
    std::map<std::uint32_t,std::string> texts;
    std::vector<std::uint32_t> collection;
    ~Impl(){
        ClearLoadCollection(1);CleanupString(query);
        const auto begin=ReadWord(manager+4),end=ReadWord(manager+8);
        for(auto p=begin;p!=end;p+=12)CleanupString(p);
        (void)memory.Free(begin);(void)memory.Free(query);(void)memory.Free(manager);
    }
    const std::string& Text(std::uint32_t token)const{return texts.at(token);}
    void Assign(std::uint32_t record,std::string_view value){
        // A text belongs to its actual record. Query identity is reused after
        // cleanup; per-frame lookups cannot exhaust a monotonic token space.
        const auto id=record|0x80000000u;
        if(!texts.emplace(id,value).second)throw std::logic_error("hook text record already initialized");
        WriteWord(record,id);WriteWord(record+4,static_cast<std::uint32_t>(value.size()));WriteWord(record+8,static_cast<std::uint32_t>(value.size()+8));
    }
    std::uint8_t ReadByte(std::uint32_t p)override{return memory.ReadByte(p);}
    std::uint32_t ReadWord(std::uint32_t p)override{return memory.ReadDword(p);}
    void WriteByte(std::uint32_t p,std::uint8_t v)override{memory.WriteByte(p,v);}
    void WriteWord(std::uint32_t p,std::uint32_t v)override{memory.WriteDword(p,v);}
    std::uint32_t Allocate(std::uint32_t n)override{return memory.Allocate(n);}
    std::uint32_t Free(std::uint32_t p)override{return memory.Free(p);}
    void CleanupString(std::uint32_t record)override{
        const auto id=ReadWord(record);if(id)texts.erase(id);
        WriteWord(record,0);WriteWord(record+4,0);WriteWord(record+8,0);
    }
    std::uint32_t LowercaseString(std::uint32_t record)override{
        auto& text=texts.at(ReadWord(record));for(auto& c:text)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));return record;
    }
    void CopyStringRecord(std::uint32_t destination,std::uint32_t source)override{Assign(destination,Text(ReadWord(source)));}
    std::uint32_t CreateLoadCollection()override{ClearLoadCollection(1);return 1;}
    void CheckCollection(std::uint32_t id)const{if(id!=1)throw std::invalid_argument("foreign hook name collection");}
    void ScanClumpFile(std::uint32_t id,std::string_view path)override{
        CheckCollection(id);Scanner scanner(*this);const std::string name(path);(void)TextFileScanner::ParseFile(name.c_str(),scanner);
    }
    void InsertPair(std::string_view first,std::string_view second)override{
        const auto record=Allocate(24);
        try{Assign(record,first);Assign(record+12,second);collection.push_back(record);}
        catch(...){CleanupString(record);CleanupString(record+12);(void)Free(record);throw;}
    }
    int LoadCollectionCount(std::uint32_t id)override{CheckCollection(id);return static_cast<int>(collection.size());}
    std::uint32_t LoadCollectionElement(std::uint32_t id,int i)override{CheckCollection(id);return collection.at(static_cast<std::size_t>(i));}
    void ClearLoadCollection(std::uint32_t id)override{
        CheckCollection(id);for(auto record:collection){CleanupString(record);CleanupString(record+12);(void)Free(record);}collection.clear();
    }
    void DestroyLoadCollection(std::uint32_t id)override{ClearLoadCollection(id);}
    std::uint32_t CreateLookupString(std::string_view text)override{CleanupString(query);Assign(query,text);return query;}
    int FindStringSubstring(std::uint32_t record,std::uint32_t candidate,std::uint32_t offset)override{
        const auto index=Text(ReadWord(record)).find(Text(candidate),offset);
        return index==std::string::npos?-1:static_cast<int>(index);
    }
    void CleanupLookupString(std::uint32_t record)override{CleanupString(record);}
    std::uint32_t SingletonManager()override{Unsupported();}
    std::uint32_t RegisterSingleton(std::uint32_t,std::string_view,std::uint32_t,ClumpManagerCallback,ClumpManagerCallback)override{Unsupported();}
    void InitializeContainer(std::uint32_t)override{Unsupported();}
    void DestroyContainer(std::uint32_t)override{Unsupported();}
    void SetContainerName(std::uint32_t,std::string_view)override{Unsupported();}
    void SetContainerFlag(std::uint32_t,std::uint32_t)override{Unsupported();}
    void SetContainerCallback(std::uint32_t,ClumpManagerCallback)override{Unsupported();}
    std::uint32_t CleanupEmbeddedContainer(std::uint32_t)override{Unsupported();}
};
ShadowHookNames::ShadowHookNames():impl_(std::make_unique<Impl>()){}
ShadowHookNames::~ShadowHookNames()=default;
bool ShadowHookNames::Load(const std::filesystem::path& path){return ClumpManager::LoadClump(impl_->manager,path.string(),*impl_);}
bool ShadowHookNames::Matches(std::string_view name){return ClumpManager::FindClump(impl_->manager,name,*impl_)!=0;}
std::size_t ShadowHookNames::Count()const{return (impl_->memory.ReadDword(impl_->manager+8)-impl_->memory.ReadDword(impl_->manager+4))/12;}
std::size_t ShadowHookNames::LiveLogicalRecords()const{return impl_->memory.OwnedAllocationCount()+impl_->texts.size();}
}
