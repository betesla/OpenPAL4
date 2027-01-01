#pragma once
#include "core/mods/focus_policy.h"
#include "core/mods/frame_control_file.h"

namespace pal4::mods::focus {
template<class Reader> Policy Read(const controls::Document& lock,Reader read) {
    using namespace controls;
    const auto& resources=lock.at("resources");
    Policy result;
    for(const std::string key:{"presentation/focus","presentation/audio-focus"}){
        if(!resources.contains(key))continue;
        const auto owner=resources.at(key).get<std::string>();
        const std::string text=read(key,owner);
        Check(!owner.empty() && text.size()<=4096,"invalid focus document");
        const Document doc=Document::parse(text);
        Check(doc.at("format").is_number_integer() && doc.at("format")==1,"unknown focus contract");
        if(key=="presentation/audio-focus"){
            Fields(doc,{"format","muteOnBlur"});
            result.muteOnBlur=doc.at("muteOnBlur").get<bool>();
            continue;
        }
        Fields(doc,{"format","windowedOnly","run","keepAudio","noMinimize","action"});
        auto flag=[&](const std::string& field){
            const auto& value=doc.at(field);
            if(value.is_boolean())return value.get<bool>();
            const auto setting=Token(value);
            const Document& options=lock.at("settings").at(owner);
            Check(options.contains(setting) && options.at(setting).is_boolean(),
                  "focus requires bool setting "+owner+"."+setting);
            return options.at(setting).get<bool>();
        };
        result.owner=owner;
        result.windowedOnly=doc.value("windowedOnly",false);
        result.run=flag("run");
        result.keepAudio=flag("keepAudio");
        result.noMinimize=flag("noMinimize");
        if(doc.contains("action"))result.action=Token(doc.at("action"));
    }
    return result;
}
} // namespace pal4::mods::focus
