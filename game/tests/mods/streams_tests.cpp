#include "streams.h"
#include <array>
#include <atomic>
#include <chrono>
#include <fstream>
#include <iostream>
#include <thread>
#include <vector>

namespace {
using namespace pal4::mods;
namespace fs = std::filesystem;

struct Scratch {
    fs::path dir = fs::temp_directory_path() /
        ("pal4-streams-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Scratch() {
        if (!fs::create_directory(dir)) throw std::runtime_error("test workspace unavailable");
    }
    ~Scratch() {
        std::error_code ignored;
        fs::remove_all(dir, ignored);
    }
};

void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

template<class Fn>
void rejects(const char* code, Fn fn) {
    try { fn(); }
    catch (const ModError& e) {
        if (e.diagnostic.at("code") == code) return;
        throw std::runtime_error("expected " + std::string(code) + ", got " + e.diagnostic.dump());
    }
    throw std::runtime_error("expected rejection: " + std::string(code));
}

void write_block(const fs::path& path, const std::string& bytes) {
    std::ofstream out(path, std::ios::binary);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    out.close();
    check(out.good(), "write block");
}

Package resource(std::string key, std::string bytes, std::string id = "demo.stream") {
    // Mirror read_package's verified snapshot, without requiring production keys.
    Package p;
    p.manifest = {{"format",1}, {"id",id}, {"hostApi","^1.0.0"}, {"version","1.0.0"},
                  {"role",id == "world" ? "base" : "extension"}, {"digest",sha256(bytes)},
                  {"resources",{{key,"content/data"}}}};
    p.files["content/data"] = std::move(bytes);
    p.verified_signer = std::string(64, 'a');
    return p;
}

Json spec(std::uint64_t size, Json hashes, std::size_t width = 65536) {
    return {{"schema",1}, {"size",size}, {"chunkSize",width}, {"chunks",std::move(hashes)}};
}

void winners() {
    Streams vfs(fs::path{});
    vfs.verify(true);
    Library library{{"world",resource("vfs/ui/splash", "base", "world")},
                    {"demo.stream",resource("vfs/ui/splash", std::string("a\0b",3))}};
    auto lock = resolve(catalog(library), {{"base","world"}, {"enabled",{"demo.stream"}}});
    auto stale = lock;
    stale["packages"]["demo.stream"]["digest"] = "changed";
    rejects("stream.lock", [&]{ vfs.mount(stale, library); });
    check(!vfs.contains("ui/splash"), "stale lock mutated mounts");
    vfs.mount(lock, library);
    library.clear();
    check(vfs.owner("UI/Splash") == "demo.stream" && vfs.size("ui/splash") == 3, "lock owner");
    std::array<char, 5> result{};
    check(vfs.read("ui/splash",1,result) == 2 && result[0] == '\0' && result[1] == 'b', "binary VFS");
    check(vfs.read("ui/splash",3,result) == 0 && vfs.expected().empty(), "small file EOF");
    vfs.verify(true);
    rejects("stream.range", [&]{ vfs.read("ui/splash", UINT64_MAX, result); });
    rejects("stream.missing", [&]{ vfs.read("../ui/splash",0,result); });
    rejects("stream.conflict", [&]{ vfs.mount("stream/ui/splash", resource("stream/ui/splash","")); });
    rejects("stream.conflict", [&]{ vfs.mount("vfs/ui", resource("vfs/ui","")); });
    rejects("stream.conflict", [&]{ vfs.mount("vfs/ui/splash/name", resource("vfs/ui/splash/name","")); });
    for (const auto key : {"vfs/../b", "vfs/Upper", "vfs/a\\b", "vfs//b", "stream/nul.dat", "music/a"})
        rejects("stream.key", [&]{ vfs.mount(key, resource(key, "")); });
    auto unsigned_package = resource("vfs/u", "xxx");
    unsigned_package.verified_signer.clear();
    rejects("trust.missing", [&]{ vfs.mount("vfs/u",unsigned_package); });
}

void malformed() {
    Streams vfs(fs::path{});
    const auto hash = sha256("Z");
    auto mount = [&](const Json& text) { vfs.mount("stream/bad", resource("stream/bad", text.dump())); };
    for (auto bad : {spec(1,Json::array()), spec(0,{hash}), spec(UINT64_MAX,{hash}),
                     spec(1,{hash},0), spec(1,{hash},65537), spec(1,{hash},1u<<24)})
        rejects("stream.descriptor", [&]{ mount(bad); });
    for (const auto& field : {"size","schema","chunkSize"}) {
        auto bad = spec(1,{hash});
        bad[field] = -1;
        rejects("stream.descriptor", [&]{ mount(bad); });
        bad[field] = 1.0;
        rejects("stream.descriptor", [&]{ mount(bad); });
    }
    auto extra = spec(1,{hash});
    extra["url"] = "file:///etc/passwd";
    rejects("stream.descriptor", [&]{ mount(extra); });
    rejects("stream.hash", [&]{ mount(spec(1,{"../x"})); });
    rejects("stream.hash", [&]{ mount(spec(1,{std::string(64,'A')})); });
    rejects("stream.length", [&]{ mount(spec(65537,{hash,hash})); });
    rejects("json.duplicate", [&]{ vfs.mount("stream/bad", resource("stream/bad", R"({"size":1,"size":0})")); });
    check(vfs.expected().empty(), "failed descriptor leaked blocks");
    mount(spec(0,Json::array()));
    check(vfs.size("bad") == 0 && vfs.read("bad",0,{}) == 0, "empty stream");
}

void large_and_lazy(const fs::path& store) {
    constexpr std::size_t width = 1u << 18;
    constexpr std::uint64_t split = 8ull << 30;
    auto body = std::string(width, 'a');
    body.back() = 'z';
    const auto a = sha256(body), b = sha256("end");
    auto hashes = Json::array();
    for (std::size_t i=0; i<split/width; ++i) hashes.push_back(a);
    hashes.push_back(b);
    Streams vfs(store);
    vfs.mount("stream/movie", resource("stream/movie", spec(split+3,std::move(hashes),width).dump()));
    vfs.mount("stream/reused", resource("stream/reused", spec(3,{b}).dump()));
    const auto lengths = vfs.expected();
    check(vfs.size("movie") == split+3 && lengths.size()==2 && lengths.at(a)==width && lengths.at(b)==3,
          "64-bit logical size and deduplication");
    write_block(store/a, body);
    std::array<char, 7> out{};
    check(vfs.read("movie",width-1,out)==out.size() && out[0]=='z' && out[1]=='a', "lazy cross-block");
    rejects("stream.file", [&]{ vfs.verify(false); });
    rejects("stream.file", [&]{ vfs.read("movie",split,out); });
    write_block(store/b,"bad!");
    rejects("stream.length", [&]{ vfs.verify(false); });
    write_block(store/b,"BAD");
    vfs.verify(false);
    rejects("stream.digest", [&]{ vfs.read("movie",split,out); });
    rejects("stream.digest", [&]{ vfs.verify(true); });
    write_block(store/b,"end");
    std::atomic<bool> ok{true};
    std::vector<std::thread> readers;
    for (int n=0; n<6; ++n) readers.emplace_back([&]{
        try {
            std::array<char, 7> bytes{};
            for (int i=0; i<100; ++i)
                if (vfs.read("movie",split-1,bytes)!=4 || std::string_view(bytes.data(),4)!="zend") ok=false;
        } catch (...) { ok=false; }
    });
    for (auto& thread : readers) thread.join();
    check(ok.load(), "concurrent reads around 8 GiB");
    vfs.verify(true);
    write_block(store/b,"BAD");
    rejects("stream.digest", [&]{ vfs.verify(true); }); // always bypass the hot cache
    check(vfs.read("reused",0,out)==3 && std::string_view(out.data(),3)=="end", "verified immutable cache");
    write_block(store/b,"end");
    fs::create_hard_link(store/b,store/"alias");
    rejects("stream.file", [&]{ vfs.verify(false); });
    fs::remove(store/"alias");
    fs::rename(store/b,store/"target");
    std::error_code ec;
    fs::create_symlink(store/"target",store/b,ec);
    if (!ec) rejects("stream.file", [&]{ vfs.verify(true); }); // Windows may require developer mode
    else std::cout << "symlink check unavailable: " << ec.message() << '\n';
}

void eviction(const fs::path& store) {
    constexpr std::size_t width = 1u << 20;
    auto hashes = Json::array();
    for (int i=0; i<17; ++i) {
        const auto data = std::string(width,static_cast<char>(i));
        const auto hash = sha256(data);
        write_block(store/hash,data);
        hashes.push_back(hash);
    }
    Streams vfs(store);
    vfs.mount("stream/evict",resource("stream/evict",spec(17*width,hashes,width).dump()));
    std::array<char,1> out{};
    for (int i=0; i<17; ++i)
        check(vfs.read("evict",i*width,out)==1 && out[0]==i, "cache load");
    fs::remove(store/hashes.at(0).get<std::string>());
    rejects("stream.file", [&]{ vfs.read("evict",0,out); });
}
} // namespace

int main() {
    try {
        Scratch scratch;
        winners();
        malformed();
        large_and_lazy(scratch.dir);
        eviction(scratch.dir);
        std::cout << "streams: lock, 8 GiB boundary, corruption, links, concurrency and eviction passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
