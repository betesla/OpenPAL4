// Exercise ReceiveArtifact with the host filesystem and
// a host crypto adapter. This is not a substitute for SD/hbmenu device tests.
#include "../artifact_install.h"
#include "../resource_upload.h"
#include <iostream>

using namespace pal4::dev;
constexpr auto game_path = "sdmc:/switch/pal4-test/pal4_test.nro";
void Check(bool ok){if(!ok)throw std::runtime_error("upload transaction test failed");}
std::string Digest(const std::string& data){Sha256Context hash;sha256ContextCreate(&hash);sha256ContextUpdate(&hash,data.data(),data.size());return Sha256Hex(hash);}
std::string Read(const std::string& path){std::ifstream in(path,std::ios::binary);return {std::istreambuf_iterator<char>(in),{}};}
std::string Transfer(const std::string& data,const std::string& expected,bool incomplete=false){
    const auto header = ParseUpload("PAL4PUT1 " + std::to_string(data.size()) + " " + expected);
    const auto payload = incomplete ? std::string_view(data).substr(0, 31) : std::string_view(data);
    std::size_t offset = 0;
    const auto read = [&](char* buffer, std::size_t size) {
        const auto count = std::min(size, payload.size() - offset);
        std::copy_n(payload.data() + offset, count, buffer);
        offset += count;
        return count;
    };
    const auto reply = [](std::string_view line) { return line == "{\"ready\":true}\n"; };
    try {
        return ReceiveArtifact(header, game_path, read, reply);
    } catch (const std::exception& error) {
        return error.what();
    }
}
int main(){
    const auto previous=std::filesystem::current_path();char directory[]="/tmp/pal4-upload-test-XXXXXX";
    const char* temporary=mkdtemp(directory);if(!temporary)return 1;
    try{
        std::filesystem::current_path(temporary);
        std::string first(150000,'a');first.replace(16,4,"NRO0");const auto hash1=Digest(first);
        Check(Transfer(first,hash1)==hash1);Check(Read(game_path)==first);Check(InstalledHash(game_path)==hash1);
        auto second=first;second.back()='b';const auto hash2=Digest(second);
        Check(Transfer(second,hash2)==hash2);Check(Read(std::string(game_path)+".previous")==first);
        Check(Transfer(first,std::string(64,'0')).find("mismatch")!=std::string::npos);Check(Read(game_path)==second);
        Check(Transfer(first,hash1,true).find("incomplete")!=std::string::npos);Check(Read(game_path)==second);
        auto invalid=first;invalid.replace(16,4,"BAD!");Check(Transfer(invalid,Digest(invalid)).find("NRO0")!=std::string::npos);Check(Read(game_path)==second);
        Check(!std::filesystem::exists(std::string(game_path)+".upload"));
        const std::string asset="new UI resource";
        const auto header=ParseUpload("PAL4FILE1 "+std::to_string(asset.size())+" "+Digest(asset)+" pal4 19",true);
        Check(header.batch && ParseUpload("PAL4END1",true).done);
        const auto path=ResourceUploadTarget(header.kind,"ui/rmlui/layout.bin");
        const auto transaction=std::filesystem::path("usb-transaction");
        std::filesystem::create_directory(transaction);
        std::filesystem::create_directories(std::filesystem::path(path).parent_path());
        {std::ofstream old(path);old<<"previous contents";}
        std::size_t offset=0;
        const auto read=[&](char* buffer,std::size_t size){
            const auto count=std::min(size,asset.size()-offset);
            std::copy_n(asset.data()+offset,count,buffer);
            offset+=count;
            return count;
        };
        const auto ready=[](std::string_view){return true;};
        Check(ReceiveArtifact(header,path.c_str(),read,ready,transaction)==header.sha256);
        Check(Read(path)==asset);
        Check(std::filesystem::is_empty(transaction));
        const auto empty=ParseUpload("PAL4FILE1 0 "+Digest("")+" pal4 19",true);
        Check(ReceiveArtifact(empty,path.c_str(),read,ready,transaction)==empty.sha256);
        Check(Read(path).empty() && std::filesystem::is_empty(transaction));
        for(const std::string_view unsafe:{"../ui.cpk","/system","sdmc:/test","a/../b","a\\b"}){
            bool rejected=false;
            try{(void)ResourceUploadTarget(header.kind,unsafe);}catch(const std::runtime_error&){rejected=true;}
            Check(rejected);
        }
        Check(ResourceUploadTarget(header.kind,"ui.rml.Previous").ends_with("/ui.rml.Previous"));
        std::filesystem::remove(std::string(game_path)+".previous");std::filesystem::create_directory(std::string(game_path)+".previous");
        {std::ofstream block(std::string(game_path)+".previous/block");block<<"keep";}
        Check(Transfer(first,hash1)!=hash1);Check(Read(game_path)==second);
        std::filesystem::current_path(previous);std::filesystem::remove_all(temporary);
        std::cout<<"actual receiver: streaming/readback, replacement, bad hash, disconnect, invalid NRO, scoped USB resources and filesystem failure passed\n";
    }catch(const std::exception& error){std::filesystem::current_path(previous);std::filesystem::remove_all(temporary);std::cerr<<error.what()<<'\n';return 1;}
}
