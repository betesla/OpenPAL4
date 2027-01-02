#pragma once
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <new>
#include <ostream>
#include <streambuf>
#include <string>
#include <string_view>

namespace pal4::portable {

// Single-threaded session diagnostics. Serialize at the original observation
// point: writers may inspect live owners which will be gone by shutdown.
class SessionProbeFiles {
    static constexpr std::size_t maxFiles=48, nameBytes=64;
    struct Entry {
        char name[nameBytes]{};
        std::unique_ptr<char[]> data;
        std::size_t size{},capacity{};
    };
public:
    static constexpr std::size_t maxFileBytes=256*1024, maxSavedBytes=1024*1024;
    struct Stats {
        std::size_t captured{},skipped{},saved{},failed{},reserved{},peak{};
    };
private:
    // Consume the ENTIRE report, even when it won't fit. A short write would
    // signal a gameplay error to callers that check the stream state.
    struct Scratch final:std::streambuf {
        char bytes[maxFileBytes];
        bool exceeded{};
        void Begin(){exceeded=false;setp(bytes,bytes+sizeof(bytes));}
        std::size_t Size() const {return std::size_t(pptr()-pbase());}
        int_type overflow(int_type c) override {
            exceeded=true;
            setp(bytes,bytes+sizeof(bytes));
            return traits_type::not_eof(c);
        }
    };
    struct Cache {
        Scratch scratch;
        std::array<Entry,maxFiles> files{};
        Stats stats{};
        Entry* Find(std::string_view name){
            for(auto& e:files)if(name==e.name)return &e;
            return nullptr;
        }
        void Release(Entry& e){
            stats.reserved-=e.capacity;
            e={};
        }
        void Store(std::string_view name,bool valid){
            auto* entry=Find(name);
            if(!entry)entry=Find("");
            const auto n=scratch.Size();
            if(!entry || !valid || !n || scratch.exceeded || name.empty() ||
               name.size()>=nameBytes || n>maxSavedBytes-stats.reserved+entry->capacity){
                if(entry)Release(*entry);
                ++stats.skipped;
                return;
            }
            if(n>entry->capacity){
                Release(*entry);
                entry->data.reset(new(std::nothrow) char[n]);
                if(!entry->data){++stats.skipped;return;}
                entry->capacity=n;
                stats.reserved+=n;
                stats.peak=std::max(stats.peak,stats.reserved);
            }
            std::memcpy(entry->name,name.data(),name.size());
            entry->name[name.size()]='\0';
            std::memcpy(entry->data.get(),scratch.bytes,n);
            entry->size=n;
            ++stats.captured;
        }
    };
    std::unique_ptr<Cache> cache_;
public:
    bool Deferred() const noexcept {return bool(cache_);}
    bool Defer() noexcept {
        if(!cache_)cache_.reset(new(std::nothrow) Cache);
        return Deferred();
    }
    void Forget(std::string_view name){
        if(cache_)if(auto* entry=cache_->Find(name))cache_->Release(*entry);
    }
    // Internal leaf names only. Do not pass paths or names from game assets.
    template<class Write>
    void Record(const std::string& directory,const char* name,Write write){
        if(!cache_){
            std::ofstream out(directory+"/"+name,std::ios::trunc);
            write(out);
            return;
        }
        auto& buffer=cache_->scratch;
        buffer.Begin();
        std::ostream out(&buffer);
        write(out);
        cache_->Store(name,out.good());
    }
    Stats Export(const std::string& directory) noexcept {
        auto cache=std::move(cache_);
        if(!cache)return {};
        for(const auto& e:cache->files){
            if(!e.size)continue;
            try{
                std::ofstream out(directory+"/"+e.name,std::ios::trunc);
                out.write(e.data.get(),std::streamsize(e.size));
                out.close();
                if(out){++cache->stats.saved;continue;}
            }catch(...){}
            ++cache->stats.failed;
        }
        return cache->stats;
    }
};
} // namespace pal4::portable
