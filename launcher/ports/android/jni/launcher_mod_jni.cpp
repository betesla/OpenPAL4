#include "game/ports/android/app/src/main/cpp/android_mod_package.h"

#include <jni.h>
#include "core/mods/signature.h"
#include "core/mods/streams.h"
#include "core/mods/mount_contract.h"
#include "core/mods/works.h"
#include "core/mods/trials.h"
#include "core/mods/document_index.h"

namespace {
using namespace pal4::mods;
using namespace pal4::mods::android_assets;

fs::path archive(const Json& args) {
    const fs::path path(args.at("path").get<std::string>());
    const auto root = path.parent_path().parent_path();
    check_root(root);
    require(path.parent_path() == root / "library" && path.extension() == ".p4mod",
            "Expected a private package");
    check_file(root, path);
    return path;
}

Json request(const Json& args) {
    const auto& op = args.at("op");
    if (op == "parse") return parse_json(args.at("text").get<std::string>(), "profile");
    if (op == "verifyFeed") {
        const auto& raw = args.at("text").get_ref<const std::string&>();
        const auto& hex = args.at("signature").get_ref<const std::string&>();
        constexpr std::string_view digits = "0123456789abcdef";
        require(raw.size() <= (1<<20) && hex.size() == 128 &&
                hex.find_first_not_of(digits) == hex.npos, "Invalid signed feed");
        std::string signature(64, '\0');
        for (size_t i=0;i<signature.size();++i)
            signature[i] = static_cast<char>(16*digits.find(hex[2*i])+digits.find(hex[2*i+1]));
        verify_signed_bytes({{"feed",args.at("key")}},"feed",raw,signature);
        return Json::object();
    }
    if (op == "documents") return documents::plan(read_package(archive(args),args.at("trust")));
    if (op == "inspect" || op == "inspectDetails") {
        const auto path = archive(args);
        auto package = read_package(path, args.at("trust"));
        verify_actors(package);
        if (op == "inspect") return package.manifest;
        // Read only the signed descriptors. Missing external content must not
        // prevent preview or repair, and never becomes part of the manifest.
        Json resources = Json::object();
        const auto id = package.manifest.at("id").get<std::string>();
        if (package.manifest.contains("resources"))
            for (const auto& [key, _] : package.manifest.at("resources").items())
                if (key.starts_with("stream/") || key.starts_with("vfs/")) resources[key] = id;
        // Preview and activation must use the same derived metadata. Never
        // accept a signer identity supplied by an untrusted manifest field.
        Library source;
        source.emplace(id, std::move(package));
        auto record = catalog(source).at(id);
        Json blocks = Json::object();
        if (!resources.empty()) {
            Streams streams(path.parent_path().parent_path() / "store");
            const Json identity{{"digest",record.at("digest")},{"version",record.at("version")}};
            streams.mount({{"resources", resources}, {"packages", {{id,identity}}}}, source);
            blocks = streams.expected();
        }
        return {{"manifest", std::move(record)}, {"blocks", std::move(blocks)}};
    }
    if (op == "workFamilies") {
        const auto catalog=args.at("catalog").get<Catalog>();
        const auto& declaration=args.at("work");
        return work_resource_families(describe_work(declaration,catalog),catalog,declaration.at("families"));
    }
    if (op == "plan") {
        // Exact same plan as pal4_mod plan. The UI supplies signed manifests
        // from inspect; never let a cached plan authorize executable bytes.
        return resolve(args.at("catalog").get<Catalog>(), args.at("profile"));
    }
    if (op == "mount") {
        const auto& lock = args.at("lock");
        const fs::path root(args.at("root").get<std::string>());
        check_root(root);
        Library owners;
        // Keep the owner's closure identical to the lock, including resources
        // known only to the shared host (e.g. a standalone observer).
        for (const auto& selected : lock.at("resources")) {
            const auto id = selected.get<std::string>();
            if (owners.contains(id)) continue;
            const auto file = archive({{"path", args.at("paths").at(id)}});
            require(file.parent_path().parent_path() == root, "Package belongs to another repository");
            auto package = read_package(file, args.at("trust"));
            require(package.manifest.at("id") == id &&
                    package.manifest.at("digest") == lock.at("packages").at(id).at("digest"),
                    "Package changed before profile commit");
            owners.emplace(id, std::move(package));
        }
        Streams streams(root / "store");
        streams.mount(lock, owners);
        streams.verify(false);
        ValidateExtensions(lock, owners);
        return Json::object();
    }
    if (op == "check" || op == "trial-list" || op == "trial-extract") {
        const fs::path root(args.at("path").get<std::string>());
        require(root.is_absolute() && root.lexically_normal() == root &&
                fs::is_directory(fs::symlink_status(root)), "Invalid launch directory");
        const bool trial=root.parent_path().filename()=="trial";
        if(trial) {
            check_root(root.parent_path().parent_path());
            const auto nonce=root.filename().string();
            require(nonce.size()==32 && nonce.find_first_not_of("0123456789abcdef")==nonce.npos &&
                    fs::is_directory(fs::symlink_status(root.parent_path())), "Invalid engine trial directory");
            const auto status=fs::symlink_status(root/"store");
            require(!fs::exists(status) || fs::is_directory(status), "Invalid private trial store");
        }
        const auto store=trial?root/"store":root.parent_path()/"store";
        for (const auto* name : {"profile.json","trust.json","lock.json"}) check_file(root,root/name);
        require(fs::is_directory(fs::symlink_status(root/"library")), "Invalid library");
        auto files = std::make_shared<Library>(discover(root/"library",read_json(root/"trust.json")));
        const auto profile = read_json(root/"profile.json");
        const auto lock = read_json(root/"lock.json");
        if(op == "trial-list" || op == "trial-extract") {
            const auto resolved=resolve(catalog(*files),profile,lock);
            require(resolved==lock,"Snapshot differs from signed configuration");
            if(op == "trial-list")return {{"trials",list_trials(*files,lock)}};
            require(!trial && root.filename()=="live","Only active local profile can start a trial");
            const auto nonce=args.at("nonce").get<std::string>();
            require(nonce.size()==32 && nonce.find_first_not_of("0123456789abcdef")==nonce.npos,"Invalid trial token");
            const auto play=root.parent_path()/"play", trials=play/"trial", branch=trials/nonce, saves=branch/"save";
            for(const auto& path:{play,trials,branch,saves})require(fs::is_directory(fs::symlink_status(path)),"Invalid private trial branch");
            const bool preview=args.value("preview",false);
            const auto dest=preview ? branch/"preview.png" : saves/"0.dat";
            require(!fs::exists(fs::symlink_status(dest)),"Trial slot already exists");
            extract_trial(*files,lock,args.at("owner").get<std::string>(),args.at("id").get<std::string>(),dest,preview);
            return {{"extracted",true}};
        }
        if(args.value("blocksOnly",false)) {
            // Export/import needs the exact signed winner set before copying
            // any external data. This is not an activation or health check.
            const auto resolved=resolve(catalog(*files),profile,lock);
            require(resolved==lock,"Snapshot differs from signed configuration");
            Streams streams(store);
            streams.mount(resolved,*files);
            return {{"lockSha256",sha256(resolved.dump())},{"blocks",streams.expected()}};
        }
        const bool world = lock.at("base") != "pal4.base" &&
            (lock.at("providers").contains("world.grid") || lock.at("resources").contains("world/grid"));
        Runtime runtime(make_guest, !world, !world);
        runtime.activate(files,profile,"android.preflight",lock,store);
        if(trial)runtime.mounts()->verify(true);
        return {{"lockSha256",sha256(lock.dump())},{"generation",runtime.generation()}};
    }
    throw std::runtime_error("Unknown MOD operation");
}
} // namespace

// Use UTF-8 bytes, not JNI modified UTF-8: manifests and diagnostics can
// contain arbitrary Unicode, including supplementary-plane characters.
extern "C" JNIEXPORT jbyteArray JNICALL Java_org_pal4_port_AndroidPlan_nativeRequest(
    JNIEnv* env, jclass, jbyteArray payload) {
    Json answer;
    try {
        require(payload && env->GetArrayLength(payload) <= (16<<20), "MOD request too large");
        std::string input(env->GetArrayLength(payload), '\0');
        env->GetByteArrayRegion(payload,0,input.size(),reinterpret_cast<jbyte*>(input.data()));
        if (env->ExceptionCheck()) return nullptr;
        answer["data"] = request(parse_json(input,"request"));
    } catch (const ModError& error) {
        answer["error"] = error.diagnostic;
    } catch (const std::exception& error) {
        answer["error"] = {{"code","input.invalid"},{"message",error.what()}};
    } catch (...) {
        return nullptr;
    }
    try {
        const auto bytes = answer.dump(-1,' ',false,Json::error_handler_t::replace);
        if (bytes.size() > (16<<20)) return nullptr;
        auto result = env->NewByteArray(static_cast<jsize>(bytes.size()));
        if (result) env->SetByteArrayRegion(result,0,bytes.size(),reinterpret_cast<const jbyte*>(bytes.data()));
        return result;
    } catch (...) { return nullptr; }
}
