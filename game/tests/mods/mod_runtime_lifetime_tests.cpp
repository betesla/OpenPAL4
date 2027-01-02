#include "app/mods/mod_runtime.h"
#include "app/sdl/signed_language_pack.h"
#include "app/mods/p0_bridge.h"
#include "app/mods/dev_provider.h"
#include "core/combat/physical_provider.h"
#include <nlohmann/json.hpp>
#include <iostream>
#include <stdexcept>
int main(int argc,char** argv) try {
    if(argc==2 && std::string(argv[1])=="no-root") {
        if(pal4::mods::AcquireModRuntime() || pal4::AcquirePhysicalProvider() || pal4::mods::HasModRuntime())
            throw std::runtime_error("unconfigured runtime unexpectedly active");
        return 0;
    }
    if(argc==2 && std::string(argv[1])=="invalid-root") {
        try {(void)pal4::mods::AcquireModRuntime();}
        catch(const std::exception& e) {
            const std::string message=e.what();
            if(message.find("Missing engine pal4_combat_host")!=std::string::npos ||
               message.find("Missing pal4_combat_v1")!=std::string::npos)
                throw std::runtime_error("host ABI unavailable; invalid-root was not exercised");
            return 0;
        }
        throw std::runtime_error("configured invalid root was silently ignored");
    }
    auto runtime=pal4::mods::AcquireModRuntime();
    if(!runtime || !pal4::mods::HasModRuntime())throw std::runtime_error("test requires PAL4_MOD_ROOT");
    if(argc==5 && std::string(argv[1])=="language-pack") {
        namespace lang=pal4::portable::i18n;
        using lang::Locale;
        auto check=[](Locale locale, std::string_view expected) {
            pal4::sdl_game::LoadSignedLanguagePack(locale);
            if(lang::Tr("rml.main.new_game")!=expected)
                throw std::runtime_error("incorrect language overlay or stale fallback");
        };
        check(Locale::EnUs,"Begin QA");
        check(Locale::JaJp,lang::LookupBuiltin(Locale::JaJp,"rml.main.new_game"));
        check(Locale::ItIt,lang::LookupBuiltin(Locale::ItIt,"rml.main.new_game")); // signed but malformed
        check(Locale::EnUs,"Begin QA");
        using Json=nlohmann::json;
        auto apply=[](const char* root,const char* id,bool reject=false){
            const auto before=pal4::mods::contentRevision;
            const auto status=Json::parse(pal4::mods::DevRequest(R"({"op":"status"})"));
            const Json request={{"op","apply"},{"id",id},{"root",root},
                                {"expectedGeneration",status.at("generation")}};
            const auto result=Json::parse(pal4::mods::DevRequest(request.dump()));
            if(reject){
                if(!result.contains("error") || result.at("error").at("code")!="chapter.restart" ||
                   before!=pal4::mods::contentRevision)
                    throw std::runtime_error("non-caption resource must retain the chapter guard");
            }else if(result.contains("error") || before==pal4::mods::contentRevision)
                throw std::runtime_error("language generation not published: "+result.dump());
        };
        apply(argv[2],"disable-language");
        check(Locale::EnUs,lang::LookupBuiltin(Locale::EnUs,"rml.main.new_game"));
        apply(argv[3],"enable-language");
        check(Locale::EnUs,"Begin QA");
        apply(argv[4],"reject-other-resource",true);
        check(Locale::EnUs,"Begin QA");
        std::cout<<"signed language pack: enabled, switched, malformed, restored, disabled: PASS\n";
        return 0;
    }
    auto first=pal4::AcquirePhysicalProvider(),second=pal4::AcquirePhysicalProvider();
    if(!first || first!=second)throw std::runtime_error("battle adapter was not shared");
    first.reset();second.reset();
    auto status=nlohmann::json::parse(pal4::mods::DevRequest(R"({"op":"status"})"));
    if(!status.value("active",false))throw std::runtime_error("runtime died with battle adapter");
    runtime.reset();
    status=nlohmann::json::parse(pal4::mods::DevRequest(R"({"op":"status"})"));
    if(!status.contains("error") || pal4::mods::HasModRuntime())
        throw std::runtime_error("runtime outlived last application lease");
    std::cout<<"application runtime lifetime passed\n";
    return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
