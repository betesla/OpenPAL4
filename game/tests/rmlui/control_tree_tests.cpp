#include "ui/game/dialog_assets.h"
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
std::vector<pal4::portable::UiControlDefinition> Read(std::string xml){
    pal4::portable::DialogAssets assets([&](std::string_view member)->std::optional<std::vector<std::uint8_t>>{
        Check(member=="layouts/Choice.xml","control metadata must read only requested original layout");
        return std::vector<std::uint8_t>(xml.begin(),xml.end());
    });
    return assets.ControlTree("Choice");
}
}
int main()try{
    const auto tree=Read("<GUILayout><Window Name='root' Type='DefaultWindow'><Window Name='panel' Type='OiramLook/StaticImage'><Window Name='answer' Type='OiramLook/Button'/></Window><Window Name='footer' Type='OiramLook/StaticImage'/></Window></GUILayout>");
    Check(tree.size()==4&&tree[0].name=="root"&&tree[0].parent.empty(),"one source root");
    Check(tree[1].name=="panel"&&tree[1].parent=="root"&&tree[2].name=="answer"&&tree[2].parent=="panel"&&tree[3].name=="footer"&&tree[3].parent=="root","source sibling order and parent-before-child identities");
    Check(tree[2].type=="OiramLook/Button","source type is retained as a plain value");
    for(const char* xml:{"<GUILayout/>","<GUILayout><Window Name='a' Type='t'/><Window Name='b' Type='t'/></GUILayout>","<GUILayout><Window Name='a' Type='t'><Window Name='a' Type='t'/></Window></GUILayout>","<GUILayout><Window Name='a'/></GUILayout>"}){
        bool rejected{};try{(void)Read(xml);}catch(const std::runtime_error&){rejected=true;}Check(rejected,"ambiguous/incomplete source tree must fail explicitly");
    }
    std::cout<<"PASS source control hierarchy, order, types and invalid definitions\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
