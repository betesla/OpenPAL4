#include "mods.h"
#include "paths.h"
#include "signature.h"
#include "launcher/core/integrity/data_sha256.h"
#include <optional/monocypher-ed25519.h>
#include <array>
#include <fstream>
#include <set>

namespace pal4::mods {
namespace fs = std::filesystem;
namespace {
constexpr size_t max_package = 64u << 20;
constexpr size_t max_members = 8192; // Includes one descriptor per streamed asset.
constexpr size_t max_catalog = 256u << 20;

std::string read_bytes(const fs::path& path, size_t limit) {
    if (!fs::is_regular_file(fs::symlink_status(path)))
        fail("io.file", "", "path", "Expected a regular file");
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    const auto bytes = input.tellg();
    if (bytes < 0 || static_cast<size_t>(bytes) > limit)
        fail("io.size", "", "path", "Cannot open input or size limit exceeded");
    std::string data(static_cast<size_t>(bytes), '\0');
    if (!input.seekg(0) || !input.read(data.data(), bytes) || input.peek() != EOF)
        fail("io.changed", "", "path", "Incomplete file or size changed");
    return data;
}

struct Reader {
    std::string_view rest;
    std::string_view take(size_t n) {
        if (n > rest.size()) fail("package.truncated", "", "archive", "Incomplete member");
        const auto bytes = rest.substr(0, n);
        rest.remove_prefix(n);
        return bytes;
    }
    uint32_t length() {
        auto bytes = take(4);
        uint32_t n = 0;
        for (int i = 0; i < 4; ++i) n |= uint32_t(static_cast<unsigned char>(bytes[i])) << (8*i);
        return n;
    }
};

} // namespace

void verify_signed_bytes(const Json& trust, const std::string& id,
                         std::string_view signed_bytes, std::string_view signature) {
    if (!trust.is_object() || !trust.contains(id) || !trust[id].is_string())
        fail("trust.missing", id, "trust", "Package identity not in local trust store");
    const auto& hex = trust[id].get_ref<const std::string&>();
    constexpr std::string_view digits = "0123456789abcdef";
    if (hex.size() != 64 || hex.find_first_not_of(digits) != hex.npos)
        fail("trust.invalid", id, "trust", "Expected a 32-byte public key");
    std::array<uint8_t,32> key{};
    for (size_t i=0; i<key.size(); ++i)
        key[i] = uint8_t(16*digits.find(hex[i*2]) + digits.find(hex[i*2+1]));
    if (signature.size() != 64 ||
        crypto_ed25519_check(reinterpret_cast<const uint8_t*>(signature.data()), key.data(),
                             reinterpret_cast<const uint8_t*>(signed_bytes.data()),
                             signed_bytes.size()) != 0)
        fail("package.signature", id, "archive", "Ed25519 verification failed");
}

ModError::ModError(Json detail)
    : std::runtime_error(detail.at("message").get<std::string>()), diagnostic(std::move(detail)) {}
[[noreturn]] void fail(std::string code, std::string package, std::string field,
                       std::string message, Json details) {
    throw ModError(Json{{"code", code}, {"package", package}, {"field", field},
                        {"message", message}, {"details", std::move(details)}});
}

std::string sha256(std::string_view bytes) {
    launcher::DataSha256 digest;
    digest.Update(bytes.data(), bytes.size());
    return digest.Finish();
}

Json parse_json(std::string_view bytes, const std::string& field) {
    std::vector<std::set<std::string>> keys;
    auto check = [&](int depth, Json::parse_event_t event, Json& value) {
        using Event = Json::parse_event_t;
        if (depth > 48) fail("json.depth", "", field, "Nesting limit exceeded");
        if (event == Event::object_start) keys.emplace_back();
        if (event == Event::key && !keys.back().insert(value.get<std::string>()).second)
            fail("json.duplicate", "", field, "Duplicate JSON member", {{"key", value}});
        if (event == Event::object_end) keys.pop_back();
        return true;
    };
    try {
        return Json::parse(bytes, check);
    } catch (const Json::exception& e) {
        fail("json.invalid", "", field, e.what());
    }
}
Json read_json(const fs::path& file) { return parse_json(read_bytes(file, 4u << 20), "input"); }

Package read_package(const fs::path& file, const Json& trust) {
    return read_package_bytes(read_bytes(file,max_package),trust);
}

Package read_package_bytes(std::string_view bytes,const Json& trust) {
    if(bytes.size()>max_package)fail("io.size","","archive","Size limit exceeded");
    if (bytes.size() < 76) fail("package.truncated", "", "archive", "Missing header or signature");
    const auto content = std::string_view(bytes).substr(0, bytes.size()-64);
    Reader in{content};
    if (in.take(8) != "P4MOD1\r\n") fail("package.format", "", "archive", "Unknown package format");
    const auto count = in.length();
    if (!count || count > max_members) fail("package.count", "", "archive", "Invalid member count");
    Package result;
    std::set<std::string> names;
    std::string last;
    for (uint32_t i=0; i<count; ++i) {
        const auto n = in.length(), size = in.length();
        const auto key = in.take(n);
        if (!portable_path(key) || last >= key || !names.insert(fold(key)).second)
            fail("package.path", "", "archive", "Invalid, duplicate or out-of-order asset path");
        if (key == "mod.json" && size > (1u << 20))
            fail("manifest.size", "", "mod.json", "Manifest too large");
        last = key;
        result.files.emplace(last, in.take(size));
    }
    for (const auto& path : names)
        for (auto slash=path.find('/'); slash != path.npos; slash=path.find('/',slash+1))
            if (names.contains(path.substr(0,slash)))
                fail("package.path","","archive","Member shadows a directory");
    if (!in.rest.empty() || !result.files.contains("mod.json"))
        fail("package.format", "", "archive", "Missing manifest or unexpected trailing bytes");
    auto& m = result.manifest;
    m = parse_json(result.files.at("mod.json"), "mod.json");
    if (!m.is_object() || !m.contains("id") || !m["id"].is_string() || m.contains("digest"))
        fail("manifest.invalid", "", "id", "Missing identity or reserved digest");
    verify_signed_bytes(trust, m.at("id").get<std::string>(), content,
                        std::string_view(bytes).substr(content.size()));
    result.verified_signer = trust.at(m.at("id").get<std::string>()).get<std::string>();
    validate_manifest(result);
    if (m.contains("work")) m["workSigner"] = result.verified_signer;
    m["digest"] = sha256(bytes);
    return result;
}

Library discover(const fs::path& dir, const Json& trust) {
    std::set<fs::path> paths;
    size_t total = 0;
    for (const auto& item : fs::directory_iterator(dir)) {
        if (item.path().extension() != ".p4mod") continue;
        if (!fs::is_regular_file(item.symlink_status()) || paths.size() >= 512)
            fail("catalog.invalid", "", "directory", "Unsupported file or library limit exceeded");
        auto bytes = item.file_size();
        if (bytes > max_catalog - total)
            fail("catalog.invalid", "", "directory", "Library size limit exceeded");
        total += bytes;
        paths.insert(item.path());
    }
    Library library;
    for (const auto& file : paths) {
        auto package = read_package(file, trust);
        const auto id = package.manifest.at("id").get<std::string>();
        if (!library.emplace(id, std::move(package)).second)
            fail("package.duplicate", id, "id", "Duplicate installed identity");
    }
    return library;
}
Catalog catalog(const Library& library) {
    Catalog result;
    for (const auto& [id, package] : library) {
        auto& m=result.emplace(id,package.manifest).first->second;
        m.erase("branchSigner");
        m.erase("saveRouting"); // Only signed resource content can introduce a policy.
        if(m.contains("resources") && m.at("resources").contains("save/routing")){
            const auto& data=package.files.at(m.at("resources").at("save/routing").get<std::string>());
            if(data.size()>1024)fail("branch.policy",id,"save/routing","Routing policy exceeds 1 KiB");
            m["saveRouting"]=parse_json(data,"save/routing");
        }
        if(!m.contains("requires") || !m.at("requires").contains("capabilities"))continue;
        for(const auto& cap:m.at("requires").at("capabilities"))
            if(cap=="vk.save.branch@1" || cap=="vk.save.routing@1")m["branchSigner"]=package.verified_signer;
    }
    return result;
}
} // namespace pal4::mods
