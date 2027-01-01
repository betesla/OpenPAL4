#include "mods.h"
#include "capabilities.h"
#include "streams.h"
#include "mount_contract.h"
#include "trials.h"
#include "document_index.h"
#include <fstream>
#include <iostream>
#include <random>

namespace {
using namespace pal4::mods;

std::string string_at(const Json& msg, const std::string& key) {
    if (!msg.contains(key) || !msg.at(key).is_string())
        fail("request.invalid", "", key, "String required");
    auto value = msg.at(key).get<std::string>();
    if (value.empty() || value.find('\0') != std::string::npos)
        fail("request.invalid", "", key, "Empty or invalid string");
    return value;
}

Json respond(Runtime& runtime, const std::filesystem::path& directory,
             const Json& trust, const Json& msg) {
    const auto op = string_at(msg,"op");
    if (op == "status") return runtime.status();
    if (op=="scope.emit" || op=="scope.inspect" || op=="trace.inspect" || op=="capabilities.inspect" || op=="engine.list" || op=="engine.call" || op=="ui.action" || op=="service.call" ||
        op=="service.batch" || op=="service.describe" || op=="service.json") return runtime.engine_request(msg);
    if (op == "stop") { runtime.deactivate(); return runtime.status(); }
    if (op == "resource") return runtime.resource(string_at(msg,"key"));
    if (op == "read") {
        auto data = runtime.read(msg.at("handle"));
        return {{"bytes",data.size()},{"sha256",sha256(data)}};
    }
    if (op == "call") {
        const auto& value = msg.at("value");
        if (!value.is_number_integer() ||
            (value.is_number_unsigned() ? value.get<uint64_t>() > INT32_MAX :
             (value.get<int64_t>() < INT32_MIN || value.get<int64_t>() > INT32_MAX)))
            fail("request.invalid", "", "value", "Expected i32");
        return runtime.call(string_at(msg,"id"),string_at(msg,"function"),value.get<int32_t>());
    }
    if (op == "activate")
        return runtime.activate(std::make_shared<const Library>(discover(directory, trust)),
            msg.at("profile"), string_at(msg,"request"), msg.value("lock", Json(nullptr)));
    fail("request.invalid", "", "op", "Unknown operation");
}

template<class F>
bool print_result(F action) {
    Json out;
    try {
        out = {{"ok",true},{"data",action()}};
    } catch (const ModError& e) {
        out = {{"ok",false},{"error",e.diagnostic}};
    } catch (const std::exception& e) {
        out = {{"ok",false},{"error",{{"code","input.invalid"},{"package",""},{"field","request"},
                                      {"message",e.what()},{"details",Json::object()}}}};
    }
    std::cout << out.dump(-1,' ',false,Json::error_handler_t::replace) << std::endl;
    return out.at("ok").get<bool>();
}

Json plan(const Library& library, const Json& profile, const Json& previous) {
    const auto metadata = catalog(library);
    auto lock = resolve(metadata, profile, previous);
    ValidateExtensions(lock,library);
    Streams streams({});
    streams.mount(lock,library);
    Json functions = Json::object();
    Json capabilities = Json::object();
    for (const auto& cap : lock.at("capabilities"))
        capabilities[cap.get<std::string>()]["available"] = true;
    for (const auto& item : lock.at("order")) {
        const auto& m = metadata.at(item.get<std::string>());
        for (auto field : {"requires","optional"}) {
            if (!m.contains(field) || !m.at(field).contains("capabilities")) continue;
            for (const auto& cap : m.at(field).at("capabilities")) {
                auto& row = capabilities[cap.get<std::string>()];
                if (!row.contains("available")) row["available"] = false;
                row[field].push_back(item);
            }
        }
        if (m.contains("functions"))
            for (const auto& entry : m.at("functions"))
                functions[entry.at("key").get<std::string>()] = entry;
    }
    auto sites=engine_functions();
    for(const auto& [key,chain]:lock.at("hooks").items())
        if(key.starts_with("@engine/native::"))sites[key]=native_site(key);
    return {{"lock",lock},{"lockSha256",sha256(lock.dump())},{"functions",functions},
            {"capabilityTable",capabilities},{"engineFunctions",sites},{"streams",streams.expected()}};
}

// Single-writer local profile. Publish only a fully instantiated configuration.
void publish(const std::filesystem::path& path, const Json& lock) {
    auto stage = path;
    stage += ".tmp-" + std::to_string(std::random_device{}());
    if (std::filesystem::exists(stage)) fail("lock.busy","","lock","Retry with a new temporary file");
    try {
        std::ofstream file;
        file.exceptions(std::ios::failbit | std::ios::badbit);
        file.open(stage, std::ios::binary);
        file << lock.dump();
        file.close();
        std::filesystem::rename(stage,path);
    } catch (...) {
        std::error_code error;
        std::filesystem::remove(stage,error);
        fail("lock.publish", "", "lock", "Could not replace the local profile lock");
    }
}
} // namespace

int main(int argc, char** argv) {
    if (argc == 4 && std::string_view(argv[1]) == "session") {
        Runtime runtime(make_guest);
        Json trust;
        if (!print_result([&]() -> Json {
                trust = read_json(argv[3]);
                return {{"protocol",1}};
            })) return 1;
        std::string line;
        while (std::getline(std::cin,line))
            print_result([&] { return respond(runtime,argv[2],trust,parse_json(line,"request")); });
        return 0;
    }
    return print_result([&]() -> Json {
        if (argc==2 && std::string_view(argv[1])=="capabilities") return capabilities();
        if (argc==2 && std::string_view(argv[1])=="engine-list") return engine_functions();
        if (argc==3 && std::string_view(argv[1])=="engine-describe") {
            if(engine_functions().contains(argv[2]))return engine_functions().at(argv[2]);
            auto site=native_site(argv[2]);
            if(site.is_null())fail("hook.target","@engine",argv[2],"No such engine site");
            return site;
        }
        if (argc >= 4) {
            const std::string_view command = argv[1];
            if ((command=="trial-list" && argc==6) || ((command=="trial-extract" || command=="trial-preview") && argc==9)) {
                const auto library=discover(argv[2],read_json(argv[3]));
                const auto profile=read_json(argv[4]);const auto lock=read_json(argv[5]);
                const auto checked=plan(library,profile,lock);
                if(checked.at("lock")!=lock)fail("lock.invalid","","lock","Trial lock does not match signed packages");
                if(command=="trial-list")return {{"trials",list_trials(library,lock)}};
                extract_trial(library,lock,argv[6],argv[7],std::filesystem::u8path(argv[8]),command=="trial-preview");
                return {{"extracted",true}};
            }
            const auto trust = read_json(argv[3]);
            if (command == "inspect" && argc == 4) return read_package(argv[2],trust).manifest;
            if (command == "documents" && argc == 4) return documents::plan(read_package(argv[2],trust));
            if (command == "stream-plan" && argc == 4) {
                const auto file=read_package(argv[2],trust);
                Streams streams({});
                if (file.manifest.contains("resources"))
                    for (const auto& [key,_]:file.manifest.at("resources").items())
                        if (key.starts_with("stream/") || key.starts_with("vfs/")) streams.mount(key,file);
                return streams.expected();
            }
            if (command == "catalog" && argc == 4) return catalog(discover(argv[2],trust));
            if (command == "plan" && (argc == 5 || argc == 6))
                return plan(discover(argv[2],trust),read_json(argv[4]),
                            argc == 6 ? read_json(argv[5]) : Json::object());
            if ((command == "apply" || command == "replay") && argc == 6) {
                const auto library = std::make_shared<const Library>(discover(argv[2],trust));
                const auto profile = read_json(argv[4]);
                const auto prior = std::filesystem::exists(argv[5]) ? read_json(argv[5]) : Json::object();
                const auto lock = command == "apply" ? resolve(catalog(*library),profile,prior) : prior;
                if (!lock.is_object() || lock.empty()) fail("lock.invalid","","lock","Missing profile lock");
                Runtime runtime(make_guest);
                auto result = runtime.activate(library,profile,"startup",lock);
                if (command == "apply") publish(argv[5],lock);
                return result;
            }
        }
        fail("usage", "", "args", "engine-list | engine-describe KEY | inspect/documents/stream-plan FILE TRUST | catalog DIR TRUST | plan DIR TRUST PROFILE [LOCK] | apply/replay DIR TRUST PROFILE LOCK | session DIR TRUST");
    }) ? 0 : 1;
}
