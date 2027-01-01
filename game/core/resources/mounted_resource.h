#pragma once
#include <cstdint>
#include <memory>
#include <mutex>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace pal4::portable {
// A mounted object pins the verified generation, even for decoder worker
// threads. There are no guest calls, file-system paths or VM locks in read().
struct ResourceMount {
    virtual ~ResourceMount() = default;
    virtual bool lookup(const char* path, std::uint64_t& size) const = 0;
    virtual void read(const char* path, std::uint64_t pos, std::span<std::uint8_t>) const = 0;
};
struct MountedResource {
    std::shared_ptr<const ResourceMount> source;
    std::string path;
    std::uint64_t size{};
    explicit operator bool() const { return !!source; }
    std::size_t read(std::uint64_t pos, std::span<std::uint8_t> out) const {
        if (pos > size) throw std::out_of_range("mounted resource offset");
        if (size-pos < out.size()) out = out.first(static_cast<std::size_t>(size-pos));
        if (!out.empty()) source->read(path.c_str(),pos,out);
        return out.size();
    }
    std::vector<std::uint8_t> bytes(std::size_t limit) const {
        if (size > limit) throw std::length_error("mounted resource exceeds read limit");
        std::vector<std::uint8_t> data(static_cast<std::size_t>(size));
        read(0,data);
        return data;
    }
};
class ResourceRegistry {
    std::mutex mutex_;
    std::weak_ptr<const ResourceMount> current_;
    std::uint64_t revision_{};
public:
    // One synchronous logical load may probe aliases or resolve several children.
    // No registry lock survives lookup/read. Never carry this guard across a wait.
    class ReadScope {
        friend class ResourceRegistry;
        inline static thread_local const ReadScope* top_{};
        const ReadScope* previous_=top_;
        ResourceRegistry* owner_;
        std::shared_ptr<const ResourceMount> source_;
        std::uint64_t revision_{};
        static const ReadScope* active(const ResourceRegistry* registry) {
            for(auto p=top_;p;p=p->previous_)if(p->owner_==registry)return p;
            return nullptr;
        }
    public:
        explicit ReadScope(ResourceRegistry& registry):owner_(&registry) {
            if(const auto* parent=active(owner_)) {
                source_=parent->source_;
                revision_=parent->revision_;
            } else {
                std::lock_guard lock(registry.mutex_);
                source_=registry.current_.lock();
                revision_=source_ ? registry.revision_ : 0;
            }
            top_=this;
        }
        ReadScope(const ReadScope&)=delete;
        ReadScope& operator=(const ReadScope&)=delete;
        ~ReadScope(){top_=previous_;}
        std::uint64_t revision() const noexcept {return revision_;}
        std::shared_ptr<const ResourceMount> pin() const noexcept {return source_;}
        std::string cachePrefix() const {return std::to_string(revision_)+":";}
    };
    void publish(const std::shared_ptr<const ResourceMount>& source) {
        std::lock_guard lock(mutex_);
        current_=source;
        ++revision_;
    }
    void withdraw(const ResourceMount* source) {
        std::lock_guard lock(mutex_);
        if (current_.lock().get()==source) current_.reset();
    }
    MountedResource open(std::string_view member) {
        MountedResource file;
        if(const auto* scope=ReadScope::active(this))file.source=scope->source_;
        else {
            std::lock_guard lock(mutex_);
            file.source=current_.lock();
        }
        if (!file || member.empty() || member.size()>240 || member.find('\0')!=member.npos) return {};
        file.path=member;
        for (auto& c:file.path) if (c=='\\') c='/';
        // Only signed vfs/stream aliases can expose a non-ASCII effect member.
        // Never decode an alias to an OS path or expand package path syntax.
        if(file.path.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_./-")!=std::string::npos &&
           file.path.size()<=50 && (file.path.starts_with("script/") || file.path.starts_with("tex/")) &&
           file.path.find("..")==std::string::npos && file.path.find("//")==std::string::npos){
            constexpr char hex[]="0123456789abcdef";
            std::string encoded="legacy-bytes/";
            bool narrow=false;
            for(unsigned char byte:file.path){
                if(byte>=128)narrow=true;
                else if(byte==' ' || byte==':' || byte<32 || byte==127)return {};
                if(byte>='A' && byte<='Z')byte+=32;
                encoded+=hex[byte>>4];
                encoded+=hex[byte&15];
            }
            if(narrow)file.path.swap(encoded);
        }
        if (!file.source->lookup(file.path.c_str(),file.size)) return {};
        return file;
    }
};
inline ResourceRegistry gameResources;
}
