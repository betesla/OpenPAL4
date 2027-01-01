#pragma once
#include "core/mods/live_settings.h"
#include <filesystem>
#include <fstream>
#include <random>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#if defined(__ANDROID__) && !defined(F_OFD_SETLK)
#define F_OFD_SETLK 37
#endif
#endif

namespace pal4::mods::live_settings {
namespace fs=std::filesystem;
class Writer final {
#ifdef _WIN32
    HANDLE file_{INVALID_HANDLE_VALUE}; OVERLAPPED position_{};
#else
    int file_{-1};
#endif
public:
    explicit Writer(const fs::path& root,bool create=true) {
        if(!fs::is_directory(fs::symlink_status(root)))throw std::runtime_error("Invalid live settings root");
#ifdef _WIN32
        const auto path=root/".live-settings.lock";
        file_=CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,
                          create?OPEN_ALWAYS:OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        BY_HANDLE_FILE_INFORMATION info{};
        if(file_==INVALID_HANDLE_VALUE || !GetFileInformationByHandle(file_,&info) ||
           (info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT) ||
           !LockFileEx(file_,LOCKFILE_EXCLUSIVE_LOCK|LOCKFILE_FAIL_IMMEDIATELY,0,1,0,&position_)){
            if(file_!=INVALID_HANDLE_VALUE)CloseHandle(file_);file_=INVALID_HANDLE_VALUE;
            throw std::runtime_error("Live settings writer unavailable");
        }
#else
#ifdef __ANDROID__
        const auto path=root.parent_path()/".install.lock";
#else
        const auto path=root/".live-settings.lock";
#endif
        file_=::open(path.c_str(),(create?O_CREAT:0)|O_RDWR|O_NOFOLLOW|O_CLOEXEC,0600);
        struct flock l{};l.l_type=F_WRLCK;l.l_whence=SEEK_SET;l.l_len=0;
#ifdef __ANDROID__
        constexpr int command=F_OFD_SETLK; // conflicts with Java FileChannel even in the same process
#else
        constexpr int command=F_SETLK;
#endif
        if(file_<0 || fcntl(file_,command,&l)<0){if(file_>=0)::close(file_);file_=-1;throw std::runtime_error("Live settings writer unavailable");}
#endif
    }
    ~Writer(){
#ifdef _WIN32
        if(file_!=INVALID_HANDLE_VALUE){UnlockFileEx(file_,0,1,0,&position_);CloseHandle(file_);}
#else
        if(file_>=0){struct flock l{};l.l_type=F_UNLCK;l.l_whence=SEEK_SET;l.l_len=0;
#ifdef __ANDROID__
            fcntl(file_,F_OFD_SETLK,&l);
#else
            fcntl(file_,F_SETLK,&l);
#endif
            ::close(file_);}
#endif
    }
    Writer(const Writer&)=delete;Writer& operator=(const Writer&)=delete;
};
inline bool present(const fs::path& p){return fs::exists(fs::symlink_status(p));}
inline Json read(const fs::path& p){
    if(!fs::is_regular_file(fs::symlink_status(p)) || fs::file_size(p)>(4u<<20))throw std::runtime_error("Invalid live settings file");
    return read_json(p);
}
inline std::string token(){std::random_device r;return sha256(std::to_string(r())+":"+std::to_string(r())+":"+std::to_string(r())+":"+std::to_string(r())).substr(0,32);}
inline void publish(const fs::path& p,const Json& document){
    const auto temp=p.parent_path()/(".live-settings-"+token()+".tmp");const auto bytes=document.dump();
    if(bytes.size()>(4u<<20))throw std::runtime_error("Live settings too large");
#ifdef _WIN32
    HANDLE f=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(f==INVALID_HANDLE_VALUE)throw std::runtime_error("Live settings temporary create failed");
    DWORD written=0;const bool ok=WriteFile(f,bytes.data(),static_cast<DWORD>(bytes.size()),&written,nullptr) && written==bytes.size() && FlushFileBuffers(f);
    CloseHandle(f);
    if(!ok || !MoveFileExW(temp.c_str(),p.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){
        DeleteFileW(temp.c_str());throw std::runtime_error("Live settings publish failed");}
#else
    int fd=::open(temp.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
    if(fd<0)throw std::runtime_error("Live settings temporary create failed");
    size_t offset=0;bool ok=true;
    while(offset<bytes.size()){auto n=::write(fd,bytes.data()+offset,bytes.size()-offset);if(n<=0){ok=false;break;}offset+=static_cast<size_t>(n);}
    ok=ok && ::fsync(fd)==0;::close(fd);
    if(!ok || ::rename(temp.c_str(),p.c_str())!=0){::unlink(temp.c_str());throw std::runtime_error("Live settings publish failed");}
#endif
}
inline bool hex(const Json& value,std::size_t length){
    if(!value.is_string())return false;const auto& text=value.get_ref<const std::string&>();
    return text.size()==length && text.find_first_not_of("0123456789abcdef")==std::string::npos;
}
inline void check_document(const Json& doc,const Json& lock){
    if(!doc.is_object() || doc.size()!=4 || doc.value("schema",0)!=1 || doc.at("lock")!=lock ||
       !hex(doc.at("revision"),32) || !doc.at("owners").is_object() || doc.at("owners").empty() || doc.at("owners").size()>64)
        throw std::runtime_error("Live settings conflict: invalid proposal");
    for(const auto& [owner,record]:doc.at("owners").items()){
        (void)owner;
        if(!record.is_object() || record.size()!=3 || !hex(record.at("revision"),32) || !hex(record.at("digest"),64) ||
           !record.at("edits").is_object() || record.at("edits").empty() || record.at("edits").size()>64)
            throw std::runtime_error("Live settings conflict: invalid author proposal");
    }
}
inline Json snapshot(const fs::path& root,const Library& library,const Json& lock,const Json& profile,const std::string& owner){
    const auto path=root/"live-settings.json";
    if(!present(path))return {{"revision",nullptr},{"values",lock.at("settings").value(owner,Json::object())}};
    Writer guard(root,false);
    if(!present(path))return {{"revision",nullptr},{"values",lock.at("settings").value(owner,Json::object())}};
    const auto doc=read(path);
    check_document(doc,lock);
    const auto& owners=doc.at("owners");
    const auto checked=plan_all(library,lock,profile,owners);
    Json revision=nullptr;
    if(owners.contains(owner)){
        revision=owners.at(owner).at("revision");
        if(!revision.is_string() || revision.get<std::string>().size()!=32 ||
           revision.get<std::string>().find_first_not_of("0123456789abcdef")!=std::string::npos)
            throw std::runtime_error("Invalid live settings revision");
    }
    return {{"revision",revision},{"values",checked.at("lock").at("settings").value(owner,Json::object())}};
}
// Read-only boot restore. Never creates a lock file or alters a proposal.
inline Json snapshot_all(const fs::path& root,const Library& library,const Json& lock,const Json& profile){
    const auto path=root/"live-settings.json";
    if(!present(path))return Json::object();
    Writer guard(root,false);
    if(!present(path))return Json::object();
    if(read(root/"lock.json")!=lock)throw std::runtime_error("Live settings lock changed");
    const auto doc=read(path);check_document(doc,lock);
    const auto checked=plan_all(library,lock,profile,doc.at("owners"));
    Json out=Json::object();
    for(const auto& [owner,record]:doc.at("owners").items())
        out[owner]={{"revision",record.at("revision")},{"values",checked.at("lock").at("settings").at(owner)}};
    return out;
}
inline Json change(const fs::path& root,const Library& library,const Json& lock,const Json& profile,
                   const std::string& owner,const Json& expected,const Json& edits){
    Writer guard(root);const auto path=root/"live-settings.json";
    if(read(root/"lock.json")!=lock)throw std::runtime_error("Live settings lock changed");
    Json owners=Json::object();
    if(present(path)){
        const auto doc=read(path);
        check_document(doc,lock);
        owners=doc.at("owners");
    }
    Json previous=nullptr;
    if(owners.contains(owner))previous=owners.at(owner).at("revision");
    if(previous!=expected)throw std::runtime_error("Live settings conflict: author proposal changed");
    if(!edits.is_object() || edits.empty())throw std::runtime_error("Empty live settings change");
    Json merged=owners.contains(owner)?owners.at(owner).at("edits"):Json::object();
    for(const auto& [key,value]:edits.items())merged[key]=value;
    const auto revision=token();
    owners[owner]={{"digest",lock.at("packages").at(owner).at("digest")},{"edits",merged},{"revision",revision}};
    const auto checked=plan_all(library,lock,profile,owners);
    Json doc={{"schema",1},{"lock",lock},{"owners",owners},{"revision",token()}};
    publish(path,doc);
    return {{"revision",revision},{"values",checked.at("lock").at("settings").at(owner)}};
}
}
