#pragma once
#include <nlohmann/json.hpp>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

namespace pal4::mods {
using Json = nlohmann::json;
using Catalog = std::map<std::string, Json>;
struct Package {
    Json manifest;
    std::map<std::string, std::string> files; // virtual path -> verified, immutable bytes
    std::string verified_signer; // trust record that authenticated these bytes, never from manifest
};
using Library = std::map<std::string, Package>;

struct ModError : std::runtime_error {
    Json diagnostic;
    explicit ModError(Json detail);
};
[[noreturn]] void fail(std::string code, std::string package, std::string field,
                       std::string message, Json details = Json::object());
std::string sha256(std::string_view bytes);
Json parse_json(std::string_view bytes, const std::string& field);
Json read_json(const std::filesystem::path& file);
bool matches(const std::string& version, const std::string& range);
bool valid_range(const std::string& range);
void validate_manifest(const Package& package);
Package read_package(const std::filesystem::path& file, const Json& trust);
Package read_package_bytes(std::string_view bytes, const Json& trust);
Library discover(const std::filesystem::path& directory, const Json& trust);
Catalog catalog(const Library& library);
Json resolve(const Catalog& packages, const Json& profile, const Json& previous = Json::object());
const Json& engine_functions();
Json native_site(const std::string& key);

using After = std::function<int32_t(const std::string&, int32_t)>;
// One 32-bit ABI slot: i32 directly, f32 as IEEE bits. Continuations live only
// on the synchronous stack and are never stored inside a script value.
using Next = std::function<int32_t(int32_t)>;
using Intercept = std::function<int32_t(const std::string&, int32_t, const Next&)>;
struct Guest {
    std::function<Json(int32_t,const Json&)> frame;
    std::function<Json(const Json&)> objects;
    std::function<Json(const Json&)> services;
    Intercept intercept;
    std::function<int32_t(const std::string&, const std::string&, int32_t, const std::string&)> service;
    virtual ~Guest() = default;
    virtual Json start(const Json& settings, After after) = 0;
    virtual bool supports_live_settings() const noexcept { return false; }
    virtual void update_live_settings(const Json&) { fail("live.unavailable","","settings","Guest does not support live settings"); }
    virtual int32_t call(const std::string& name, int32_t value) = 0;
    // One VM call over an owned i32 buffer. Empty input validates the export.
    virtual void batch(const std::string& name, std::span<int32_t>) {
        fail("service.batch", "", name, "Guest has no batch adapter");
    }
    // nullptr validates an export without executing user code; a JSON null
    // payload is a normal call and has a non-null pointer.
    virtual Json structured(const std::string& name, const Json*) {
        fail("service.json", "", name, "Guest has no structured adapter");
    }
    virtual void check_handler(const std::string& name) = 0;
    virtual void check_i32_handler(const std::string& name) { check_handler(name); }
    virtual int32_t transform(const std::string& name, int32_t bits, bool floating, const Next& next) = 0;
    virtual Json physical(const Json& input) = 0;
};
using Factory = std::function<std::unique_ptr<Guest>(const Package&)>;
std::unique_ptr<Guest> make_guest(const Package& package); // supplied by the language adapter

// Single owner, synchronous action boundaries. No VM headers in the core.
class Streams;
struct PostBindingV1;
class Runtime {
  public:
    explicit Runtime(Factory factory, bool require_physical = false, bool require_chapter = false);
    ~Runtime();
    Runtime(const Runtime&) = delete;
    Runtime& operator=(const Runtime&) = delete;
    Json activate(std::shared_ptr<const Library> library, const Json& profile,
                  const std::string& request, const Json& locked = nullptr,
                  const std::filesystem::path& store = {});
    Json activate_checked(std::shared_ptr<const Library> library,const Json& profile,
                          const std::string& request,const Json& locked,const std::filesystem::path& store,
                          const PostBindingV1& post,bool plan);
    Json preview_code(std::string_view bytes,const Json& profile,const std::string& request,
                      const std::filesystem::path& store,bool plan);
    Json preview_post(std::string_view bytes,const Json& profile,const std::string& request,
                      const std::filesystem::path& store,const PostBindingV1& post,bool plan);
    std::shared_ptr<const Streams> mounts() const;
    std::shared_ptr<const Library> library() const;
    Json status() const;
    bool supports_live_settings(const std::string& owner) const;
    void update_live_settings(const std::string& owner,const Json& values);
    Json resource(const std::string& key) const;
    Json signed_text(const std::string& key) const;
    std::string read(const Json& handle) const;
    Json call(const std::string& id, const std::string& function, int32_t input);
    Json engine_request(const Json& request);
    int32_t engine_int(const std::string& key, int32_t input, Json* receipt = nullptr, bool* handled = nullptr);
    bool engine_frame(const std::string& key,const std::function<Json(const Json&)>& access);
    Json physical(const Json& input);
    // Fresh guest state over the active immutable bytes, not a save of VM memory.
    [[nodiscard]] std::unique_ptr<Runtime> fork_active() const;
    void begin_action();
    void end_action(bool success) noexcept;
    std::uint64_t generation() const noexcept { return serial_; }
    void deactivate();
  private:
    struct Generation;
    Factory factory_;
    std::unique_ptr<Generation> active_;
    std::unique_ptr<Generation> pending_;
    std::string pending_request_;
    bool require_physical_{}, require_chapter_{}, in_action_{};
    std::uint64_t serial_{};
    std::map<std::string, std::pair<std::uint64_t, std::string>> requests_;
};
} // namespace pal4::mods
