#include "mods.h"
#include "paths.h"
#include "runtime_schema.h"
#include <algorithm>
#include <set>
#include <limits>

namespace pal4::mods {
namespace {
bool identifier(std::string_view s) {
    return !s.empty() && s.size() <= 96 && s.front() >= 'a' && s.front() <= 'z' &&
           s.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-") == s.npos &&
           s.back() != '.' && s.find("..") == s.npos;
}
bool text(const Json& v) {
    return v.is_string() && !v.get_ref<const std::string&>().empty() &&
           v.get_ref<const std::string&>().find('\0') == std::string::npos;
}
bool hash(const Json& v) {
    if (!text(v)) return false;
    const auto& s = v.get_ref<const std::string&>();
    return s.size() == 64 && s.find_first_not_of("0123456789abcdef") == s.npos;
}
bool integer(const Json& v) {
    if (v.is_number_unsigned()) return v.get<uint64_t>() <= INT32_MAX;
    return v.is_number_integer() && v.get<int64_t>() >= INT32_MIN && v.get<int64_t>() <= INT32_MAX;
}
const Json& get(const Json& o, const std::string& k) {
    static const Json absent;
    return o.contains(k) ? o.at(k) : absent;
}
} // namespace

void validate_manifest(const Package& p) {
    const auto& m = p.manifest;
    const auto id = text(get(m, "id")) ? m.at("id").get<std::string>() : "";
    auto check = [&](bool valid, const std::string& field, std::string code="manifest.invalid") {
        if (!valid) fail(code, id, field, "Invalid or missing " + field);
    };
    auto list = [&](const Json& obj, const std::string& key) {
        if (!obj.contains(key)) return;
        std::set<std::string> seen;
        check(obj.at(key).is_array(), key);
        for (const auto& v : obj.at(key))
            check(text(v) && seen.insert(v.get<std::string>()).second, key);
    };
    check(m.is_object() && identifier(id), "id");
    check(integer(get(m, "format")) && m.at("format") == 1, "format");
    check(get(m,"role") == "base" || get(m,"role") == "extension", "role");
    check(text(get(m,"version")) && matches(m.at("version").get<std::string>(), "*"), "version");
    check(text(get(m,"hostApi")) && valid_range(m.at("hostApi").get<std::string>()), "hostApi");
    // A work describes a single atomic release, not a trust delegation.
    // Its signer is attached by read_package only after verification.
    check(!m.contains("workSigner"), "workSigner");
    if (m.contains("work")) {
        const auto& w = m.at("work");
        check(m.at("role") == "extension" && w.is_object() && w.size()==4 &&
              text(get(w,"id")) && identifier(w.at("id").get<std::string>()) &&
              text(get(w,"name")) && w.at("name").get_ref<const std::string&>().size() <= 192 &&
              get(w,"members").is_array() && get(w,"families").is_array(), "work");
        const auto& members=w.at("members");
        check(!members.empty() && members.size()<=64 && w.at("families").size()<=256 &&
              std::find(members.begin(),members.end(),id)!=members.end(), "work.members");
        list(w,"members");
        for (const auto& member : members)
            check(identifier(member.get<std::string>()), "work.members");
        list(w,"families");
        std::set<std::string> prefixes;
        for (const auto& family : w.at("families")) {
            const auto prefix=family.get<std::string>();
            check(prefix.ends_with('/') && portable_path(prefix.substr(0,prefix.size()-1)) &&
                  fold(prefix)==prefix, "work.families");
            for (const auto& prior : prefixes)
                check(!prior.starts_with(prefix) && !prefix.starts_with(prior), "work.families");
            prefixes.insert(prefix);
        }
    }

    const bool js = m.contains("entry"), wasm = m.contains("wasm");
    auto file = [&](const std::string& path) {
        return portable_path(path) && p.files.contains(path) && !p.files.at(path).empty();
    };
    if(m.contains("events")){
        check((js || wasm) && m.at("events").is_object() && m.at("events").size()<=32,"events");
        for(const auto& [event,handler]:m.at("events").items()){
            check((event=="story.enter" || event=="story.await" || event=="story.exit" ||
                   event=="battle.begin" || event=="battle.end" || event=="combat.damage") &&
                  text(handler) && identifier(handler.get<std::string>()),"events."+event);
        }
    }
    if(m.contains("trials")){
        const auto& trials=m.at("trials");
        check(trials.is_array() && trials.size()<=32,"trials");
        std::set<std::string> ids;
        for(const auto& t:trials){
            check(t.is_object() && text(get(t,"id")) && identifier(t.at("id").get<std::string>()) &&
                  ids.insert(t.at("id").get<std::string>()).second,"trials.id");
            check(text(get(t,"name")) && text(get(t,"save")),"trials.name/save");
            for(const auto& [k,v]:t.items()){
                check(text(v) && (k=="id" || k=="name" || k=="description" || k=="instructions" ||
                      k=="preview" || k=="save"),"trials."+k);
                const auto& s=v.get_ref<const std::string&>();
                check(s.size()<=(k=="name"?192:2048),"trials."+k);
                if(k!="preview" && k!="save")continue;
                const bool save=k=="save";
                check(s.starts_with("content/") && file(s) && s.ends_with(save?".dat":".png") &&
                      p.files.at(s).size()<=(save?16:2)*1024*1024,"trials."+k);
                if(!save)check(p.files.at(s).starts_with("\x89PNG\r\n\x1a\n"),"trials.preview");
            }
        }
    }
    if (js) {
        check(text(m.at("entry")), "entry", "entry.invalid");
        const auto name = m.at("entry").get<std::string>();
        check(name.starts_with("src/") && name.ends_with(".ts") && file(name) &&
              file("dist/main.js") && file("dist/main.js.map"), "entry", "entry.invalid");
        const auto map = parse_json(p.files.at("dist/main.js.map"), "dist/main.js.map");
        check(get(map, "file") == "main.js" && get(map, "sources") == Json::array({"../" + name}) &&
              get(map,"sourcesContent") == Json::array({p.files.at(name)}) &&
              text(get(map,"mappings")), "dist/main.js.map", "entry.map");
    }
    if (wasm) {
        check(text(m.at("wasm")), "wasm", "entry.invalid");
        const auto name = m.at("wasm").get<std::string>();
        check(name.ends_with(".wasm") && file(name) &&
              p.files.at(name).starts_with(std::string_view("\0asm\1\0\0\0",8)), "wasm", "entry.invalid");
    }
    for (const auto name : {"resources", "provides", "requires", "optional", "settings"})
        if (m.contains(name)) check(m.at(name).is_object(), name);
    for (const auto name : {"functions","hooks"})
        if (m.contains(name)) check(m.at(name).is_array(), name);
    check(js || wasm || !get(m,"resources").empty(), "entry", "entry.invalid");
    list(m, "conflicts");
    std::set<std::string> resources;
    for (const auto& [key,value] : get(m,"resources").items()) {
        check(portable_path(key) && fold(key) == key && resources.insert(key).second && text(value),
              "resources." + key, "resource.invalid");
        auto path = value.get<std::string>();
        check((path.starts_with("content/") || path.starts_with("shaders/")) &&
              portable_path(path) && p.files.contains(path), "resources." + key, "resource.invalid");
    }
    for (const auto name : {"requires","optional"}) {
        const auto& req = get(m,name);
        list(req,"capabilities");
        for (const auto& [section, deps] : req.items()) {
            if (section == "capabilities") continue;
            check((section == "interfaces" || section == "packages") && deps.is_object(), section);
            for (const auto& [key, range] : deps.items())
                check(identifier(key) && text(range) && valid_range(range.get<std::string>()), section + "." + key);
        }
    }
    for (const auto& [api, spec] : get(m,"provides").items()) {
        check(identifier(api) && text(get(spec,"version")) && matches(spec.at("version").get<std::string>(),"*") &&
              (!spec.contains("multi") || spec.at("multi").is_boolean()), "provides." + api);
        list(spec, "methods");
        if (spec.contains("methods")) check(js || wasm, "provides." + api + ".methods");
        if (spec.contains("structured")) {
            const auto prefix="provides."+api+".structured";
            const auto& entries=spec.at("structured");
            check((js || wasm) && entries.is_object() && !entries.empty() && entries.size()<=128,prefix);
            for(const auto& [method,contract]:entries.items()) {
                const auto field=prefix+"."+method;
                check(!method.empty() && method.size()<=96 && method!="init" &&
                      !method.starts_with("__pal4_") && method!="pal4_json_buffer" &&
                      method.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")==method.npos &&
                      (!spec.contains("methods") || std::find(spec.at("methods").begin(),
                          spec.at("methods").end(),method)==spec.at("methods").end()),field);
                check(contract.is_object() && wire::valid_schema(get(contract,"input")) &&
                      wire::valid_schema(get(contract,"output")) &&
                      contract.size()==(contract.contains("state")?3u:2u),field);
                if (contract.contains("state")) {
                    const auto& state=contract.at("state");
                    check(state.is_object() && state.size()==3 && text(get(state,"version")) &&
                          matches(state.at("version").get<std::string>(),"*") &&
                          wire::valid_schema(get(state,"schema")) && state.contains("initial") &&
                          wire::accepts(state.at("schema"),state.at("initial")) &&
                          state.at("initial").dump().size()<=16384,field+".state");
                }
            }
        }
        if (spec.contains("batches")) {
            const auto field = "provides." + api + ".batches";
            check(spec.at("batches").is_object() && spec.contains("methods"), field);
            for (const auto& [method, target] : spec.at("batches").items()) {
                const auto& methods = spec.at("methods");
                check(text(target) && target != method &&
                      std::find(methods.begin(),methods.end(),method)!=methods.end() &&
                      std::find(methods.begin(),methods.end(),target)==methods.end(),field);
            }
        }
    }
    for (const auto& [key, spec] : get(m,"settings").items()) {
        const auto& type = get(spec,"type");
        const auto& v = get(spec,"default");
        check(!key.empty() && ((type == "int" && integer(v) &&
                (!spec.contains("min") || (integer(spec.at("min")) && v >= spec.at("min"))) &&
                (!spec.contains("max") || (integer(spec.at("max")) && v <= spec.at("max")))) ||
              (type == "bool" && v.is_boolean()) || (type == "string" && v.is_string())), "settings." + key);
        if(spec.contains("live"))check(spec.at("live").is_boolean(),"settings."+key+".live");
        // Optional, finite integer domain. Keep ordinary min/max settings unchanged.
        if (spec.contains("choices")) {
            const auto& choices = spec.at("choices");
            const auto field = "settings." + key + ".choices";
            check(type == "int" && choices.is_array() && !choices.empty() && choices.size() <= 256, field);
            std::set<std::int32_t> unique;
            for (const auto& choice : choices) {
                check(integer(choice) && (!spec.contains("min") || choice >= spec.at("min")) &&
                      (!spec.contains("max") || choice <= spec.at("max")) &&
                      unique.insert(choice.get<std::int32_t>()).second, field);
            }
            check(unique.contains(v.get<std::int32_t>()), field);
        }
    }
    std::set<std::string> keys;
    for (const auto& f : get(m,"functions")) {
        check(text(get(f,"key")) && text(get(f,"source")) && text(get(f,"name")) &&
              hash(get(f,"fingerprint")) && integer(get(f,"line")) && f.at("line") > 0, "functions");
        auto key = f.at("key").get<std::string>(), src = f.at("source").get<std::string>();
        check((get(f,"language") == "ts" && js && f.at("source") == m.at("entry")) ||
              (get(f,"language") == "wasm" && wasm && file(src)), "functions.source");
        const auto& source = p.files.at(src);
        const auto signature = key.ends_with("(f32)->f32") ? "(f32)->f32" : "(i32)->i32";
        check(key.starts_with(id + "/") && key.ends_with("::" + f.at("name").get<std::string>() + signature) &&
              keys.insert(key).second && f.at("line") <= 1 + std::count(source.begin(),source.end(),'\n'),
              "functions.key");
    }
    for (const auto& h : get(m, "hooks")) {
        const auto& phase = get(h,"phase");
        check((js || wasm) && text(get(h,"target")) && text(get(h,"handler")) &&
              h.at("handler").get<std::string>().find('/') == std::string::npos &&
              (phase == "before" || phase == "around" || phase == "after" || phase == "replace") &&
              (!h.contains("fingerprint") || hash(h.at("fingerprint"))), "hooks");
        list(h, "before");
        list(h, "after");
    }
}
} // namespace pal4::mods
