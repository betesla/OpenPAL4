#pragma once
#include <chrono>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>

namespace pal4::portable {
// Compute a verified profile path without creating any directories. Preview
// must check this exact root, not just a folder whose name looks like a digest.
inline std::filesystem::path SaveProfileRoot(const std::filesystem::path& root,
                                              std::string_view branch) {
    if(branch.empty())return root;
    constexpr std::string_view clean="empty:";
    if(branch.starts_with(clean))branch.remove_prefix(clean.size());
    if(root.empty() || branch.size()!=64 || branch.find_first_not_of("0123456789abcdef")!=branch.npos)
        throw std::invalid_argument("invalid private save profile");
    return root/".pal4-profiles"/std::string(branch);
}

// A ruleset that changes native progression must not share a writable root with
// stock games. Branch names come from the verified resolver, never a save file.
inline std::filesystem::path SelectSaveProfile(const std::filesystem::path& root,
                                              std::string_view branch,int requested=-1) {
    namespace fs=std::filesystem;
    if(branch.empty())return root;
    const bool isolated=branch.starts_with("empty:");
    const auto out=SaveProfileRoot(root,branch);
    auto directory=[](const fs::path& p) {
        if(fs::is_symlink(fs::symlink_status(p)) || !fs::is_directory(p))
            throw std::runtime_error("invalid save directory");
    };
    auto copy=[](const fs::path& src,const fs::path& dst) {
        const auto status=fs::symlink_status(src);
        if(!fs::exists(status))return;
        if(!fs::is_regular_file(status) || fs::file_size(src)>(96ull<<20))
            throw std::runtime_error("invalid save input");
        fs::copy_file(src,dst);
    };
    const auto profiles=out.parent_path();
    fs::create_directories(profiles);
    directory(profiles);
    const bool fresh=!fs::exists(fs::symlink_status(out));
    if(!fresh){
        directory(out);
        directory(out/"save");
        if(isolated || requested<0 || requested>99 || fs::exists(fs::symlink_status(out/"save"/(std::to_string(requested)+".dat"))))
            return out;
    }
    const auto staging=profiles/("incoming-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if(!fs::create_directory(staging))throw std::runtime_error("save staging directory busy");
    try{
        fs::create_directory(staging/"save");
        if(!isolated && fs::exists(fs::symlink_status(root/"save"))){
            directory(root/"save");
            for(int i=0;i<100;++i){
                if(!fresh && requested!=i)continue;
                const auto file=std::to_string(i)+".dat";
                copy(root/"save"/file,staging/"save"/file);
                if(fresh && fs::exists(staging/"save"/file)){
                    const auto image=std::to_string(i)+".png";
                    copy(root/"save"/image,staging/"save"/image);
                }
            }
        }
        if(fresh){
            for(const auto* file:{"config.cfg","pal4.set","pal4-port.set"})copy(root/file,staging/file);
            fs::rename(staging,out);
        }else{
            const auto file=std::to_string(requested)+".dat";
            // Only import a new slot. Never replace a branch save with a newer
            // main-game save, and never propagate branch state in reverse.
            if(fs::exists(staging/"save"/file))fs::copy_file(staging/"save"/file,out/"save"/file);
            fs::remove_all(staging);
        }
    }catch(...){
        std::error_code ignored;
        fs::remove_all(staging,ignored);
        throw;
    }
    return out;
}
}
