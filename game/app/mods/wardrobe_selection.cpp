#include "wardrobe_layers.h"
#include "app/mods/wardrobe_selection.h"
#include "core/mods/wardrobe.h"
#include <algorithm>
#include <fstream>
#include <random>
#include <set>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif
namespace pal4::mods::wardrobe {
namespace {
namespace fs=std::filesystem;
class WriterLock final {
#ifdef _WIN32
 HANDLE file_{INVALID_HANDLE_VALUE};OVERLAPPED overlap_{};
#else
 int file_{-1};
#endif
public:
 explicit WriterLock(const fs::path& root){
#ifdef _WIN32
  const auto path=root/"wardrobe"/".writer.lock";
  file_=CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
  if(file_==INVALID_HANDLE_VALUE)throw std::runtime_error("Cannot open wardrobe writer lock");
  BY_HANDLE_FILE_INFORMATION info{};
  if(!GetFileInformationByHandle(file_,&info) || (info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT) ||
     !LockFileEx(file_,LOCKFILE_EXCLUSIVE_LOCK|LOCKFILE_FAIL_IMMEDIATELY,0,1,0,&overlap_)){
   CloseHandle(file_);file_=INVALID_HANDLE_VALUE;throw std::runtime_error("Wardrobe writer busy");}
#else
  const auto path=root.parent_path()/".install.lock";
  file_=::open(path.c_str(),O_CREAT|O_RDWR|O_NOFOLLOW|O_CLOEXEC,0600);
  if(file_<0)throw std::runtime_error("Cannot open wardrobe writer lock");
  struct flock lock{};lock.l_type=F_WRLCK;lock.l_whence=SEEK_SET;lock.l_start=0;lock.l_len=0;
  if(::fcntl(file_,F_SETLK,&lock)<0){::close(file_);file_=-1;throw std::runtime_error("Wardrobe writer busy");}
#endif
 }
 ~WriterLock(){
#ifdef _WIN32
  if(file_!=INVALID_HANDLE_VALUE){UnlockFileEx(file_,0,1,0,&overlap_);CloseHandle(file_);}
#else
  if(file_>=0){struct flock lock{};lock.l_type=F_UNLCK;lock.l_whence=SEEK_SET;lock.l_start=0;lock.l_len=0;::fcntl(file_,F_SETLK,&lock);::close(file_);}
#endif
 }
 WriterLock(const WriterLock&)=delete;WriterLock& operator=(const WriterLock&)=delete;
};
void check(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
bool hex(std::string_view s,std::size_t n){return s.size()==n&&s.find_first_not_of("0123456789abcdef")==s.npos;}
void dir(const fs::path& p){check(fs::is_directory(fs::symlink_status(p)),"Invalid wardrobe directory");}
void regular(const fs::path& p){check(fs::is_regular_file(fs::symlink_status(p)),"Invalid wardrobe file");}
Json read(const fs::path& p,std::uintmax_t max=1024*1024){regular(p);const auto n=fs::file_size(p);check(n>0&&n<=max,"Invalid JSON size");std::ifstream in(p,std::ios::binary);std::string s(static_cast<std::size_t>(n),'\0');check(bool(in.read(s.data(),static_cast<std::streamsize>(n)))&&in.peek()==std::char_traits<char>::eof(),"JSON read failed");return Json::parse(s);}
std::string token(){std::random_device r;return sha256(std::to_string(r())+":"+std::to_string(r())+":"+std::to_string(r())+":"+std::to_string(r())).substr(0,32);}
void writeNew(const fs::path& p,const Json& value){check(!fs::exists(fs::symlink_status(p)),"Destination already exists");std::ofstream out(p,std::ios::binary|std::ios::trunc);out.exceptions(std::ios::badbit|std::ios::failbit);out<<value.dump();out.flush();out.close();}
void replace(const fs::path& file,const Json& value){
 const auto temp=file.parent_path()/(".active-"+token()+".tmp");writeNew(temp,value);
 try {
#ifdef _WIN32
  if(!MoveFileExW(temp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw std::runtime_error("Cannot atomically publish wardrobe");
#else
  fs::rename(temp,file);
#endif
 }catch(...){std::error_code ignored;fs::remove(temp,ignored);throw;}
}
std::optional<std::string> active(const fs::path& base){
 const auto path=base/"active.json";if(!fs::exists(fs::symlink_status(path)))return {};
 const auto value=read(path,8192);check(value.value("schema",0)==1 && value.contains("revision"),"Invalid active marker");
 if(value.at("revision").is_null())return {};auto rev=value.at("revision").get<std::string>();check(hex(rev,32),"Invalid active revision");return rev;
}
void mark(const fs::path& base,const std::optional<std::string>& rev){Json marker={{"schema",1}};marker["revision"]=rev?Json(*rev):Json(nullptr);replace(base/"active.json",marker);}
bool same(const PanelCandidate& c,const Json& row){return row.at("package")==c.package && row.at("actor")==c.actor && row.at("digest")==c.digest && row.at("signer")==c.signer && row.at("keys")==c.keys;}
void validSelection(const PanelCandidate& c){
 check(portable_path(c.package)&&c.package.find('/')==c.package.npos&&portable_path(c.actor)&&c.actor.find('/')==c.actor.npos&&fold(c.actor)==c.actor&&hex(c.digest,64)&&hex(c.signer,64),"Invalid candidate identity");
 const auto prefix="actors/palactor/"+c.actor+"/";std::set<std::string> seen;
 check(!c.keys.empty()&&c.keys.size()<=256,"Invalid candidate resources");
 for(const auto& k:c.keys)check(portable_path(k)&&fold(k)==k&&k.starts_with(prefix)&&k.find('/',prefix.size())==k.npos&&
   (k==prefix+c.actor+".dff"||k.ends_with(".png")||k.ends_with(".dds"))&&seen.insert(k).second,"Invalid candidate resource");
}
}
SelectionTransaction::SelectionTransaction(fs::path runtime):root_(std::move(runtime)){
 dir(root_);const auto base=root_/"wardrobe";dir(base);WriterLock lock(root_);
 const auto pending=base/"preview-pending.json";
 if(fs::exists(fs::symlink_status(pending))){
  const auto journal=read(pending,8192);check(journal.value("schema",0)==1,"Invalid preview recovery");
  const auto current=active(base);const auto expected=journal.at("from");const auto to=journal.at("to").get<std::string>();
  check(hex(to,32) && (expected.is_null() || (expected.is_string()&&hex(expected.get<std::string>(),32))),"Invalid preview recovery identity");
  const auto previous=expected.is_null()?std::optional<std::string>{}:std::optional<std::string>{expected.get<std::string>()};
  const auto target=journal.at("anchor");check(target.is_null() || (target.is_string()&&hex(target.get<std::string>(),32)),"Invalid preview recovery anchor");
  bool committed=false;const auto confirm=base/"confirmed.json";
  if(fs::exists(fs::symlink_status(confirm))){const auto saved=read(confirm,8192);const auto catalog=read(base/"candidates.json",8192);
   committed=saved.value("schema",0)==1 && saved.value("candidates",std::string{})==catalog.value("revision",std::string{}) &&
       saved.contains("revision") && saved.at("revision").is_string() && current && saved.at("revision")==*current;}
  if(!committed && (current==previous || (current && *current==to))){
   const auto catalog=read(base/"candidates.json",8192);const bool authorized=catalog.value("revision",std::string{})==journal.at("candidates").get<std::string>();
   mark(base,authorized && target.is_string()?std::optional<std::string>{target.get<std::string>()}:std::optional<std::string>{});
  }
  std::error_code ec;fs::remove(pending,ec);check(!ec,"Cannot clear preview recovery");
 }
 const auto confirmed=base/"confirmed.json",catalogFile=base/"candidates.json";
 if(fs::exists(fs::symlink_status(confirmed)) && fs::exists(fs::symlink_status(catalogFile))){
  const auto saved=read(confirmed,8192),catalog=read(catalogFile,8192);
  if(saved.value("schema",0)==1 && catalog.value("schema",0)==1 && saved.contains("revision") &&
     saved.value("candidates",std::string{})==catalog.value("revision",std::string{})){
   std::optional<std::string> committed;
   if(!saved.at("revision").is_null()){
    committed=saved.at("revision").get<std::string>();check(hex(*committed,32),"Invalid confirmed revision");
    dir(base/"revisions"/ *committed);
   }
   if(active(base)!=committed)mark(base,committed);
  }
 }
}
void SelectionTransaction::Preview(const PanelEvent& event){
 const bool layer=event.action==PanelAction::layer,remove=event.action==PanelAction::remove_part;
 WriterLock lock(root_);check((event.action==PanelAction::try_on || layer || remove)&&hex(event.revision,32),"Not a candidate selection");validSelection(event.candidate);
 const auto base=root_/"wardrobe",candidateDir=base/"candidate-revisions"/event.revision;
 dir(base/"candidate-revisions");dir(candidateDir);dir(candidateDir/"library");
 const auto marker=read(base/"candidates.json",8192);check(marker.value("schema",0)==1&&marker.value("revision",std::string{})==event.revision,"Candidate changed");
 const auto catalog=read(candidateDir/"catalog.json");check(catalog.value("schema",0)==1&&catalog.at("candidates").is_array()&&catalog.at("candidates").size()<=256,"Invalid candidate catalog");
 std::size_t matches=0;for(const auto& row:catalog.at("candidates"))if(same(event.candidate,row))++matches;check(matches==1,"Candidate no longer authorized");
 const auto sourceTrust=read(candidateDir/"trust.json");check(sourceTrust.at(event.candidate.package)==event.candidate.signer,"Candidate signer mismatch");
 const auto source=candidateDir/"library"/(event.candidate.package+".p4mod");regular(source);
 auto package=read_package(source,sourceTrust);
 check(package.manifest.at("id")==event.candidate.package && package.manifest.at("digest")==event.candidate.digest && package.verified_signer==event.candidate.signer,"Candidate signature mismatch");
 Grant grant{event.candidate.package,event.candidate.digest,event.candidate.signer,{event.candidate.keys.begin(),event.candidate.keys.end()}};
 const Library candidateLibrary{{event.candidate.package,package}};
 for(const auto& key:event.candidate.keys)(void)::pal4::mods::wardrobe::read(candidateLibrary,grant,key);
 std::string slot="body";
 if(layer)slot=layers::rule(candidateLibrary,components_,event.candidate.package,event.candidate.actor).at("slot").get<std::string>();
 bool removed=false;
 const auto previous=active(base);if(previewing_)check(previous && *previous==current_,"Active wardrobe changed during preview");
 Json selections=Json::array(),grants=Json::array(),trust=Json::object();std::map<std::string,fs::path> archives;
 if(previous){
  const auto old=base/"revisions"/ *previous;dir(base/"revisions");dir(old);dir(old/"library");
  const auto oldTrust=read(old/"trust.json"),spec=read(old/"grant.json");check(spec.at("schema")==1,"Invalid old wardrobe schema");
  auto oldLibrary=discover(old/"library",oldTrust);
  for(const auto& row:spec.at("grants")){
   Grant oldGrant{row.at("owner").get<std::string>(),row.at("digest").get<std::string>(),row.at("signer").get<std::string>(),{}};
   for(const auto& k:row.at("keys"))oldGrant.keys.insert(k.get<std::string>());
   (void)checked(oldLibrary,oldGrant);
   for(const auto& item:spec.at("selections"))if(item.at("package")==oldGrant.owner)(void)restore(oldLibrary,{oldGrant},item);
  }
  for(auto item:spec.at("selections")){
   if(item.at("actor")==event.candidate.actor){
    const auto owner=item.at("package").get<std::string>();
    if(remove){
     if(owner==event.candidate.package){
      check(item.at("digest")==event.candidate.digest && item.at("signer")==event.candidate.signer,"Stale wardrobe component");
      removed=true;continue;
     }
    }else if(layer){
     // Upgrade a legacy single selection only when an exact component
     // declaration exists. Never silently combine two unknown full models.
     const auto oldSlot=layers::rule(oldLibrary,components_,owner,event.candidate.actor).at("slot").get<std::string>();
     if(oldSlot==slot)continue;
     item["layer"]=oldSlot;
    }else continue; // normal try-on is still a whole-actor selection
   }
   if(item.contains("layer")){
    const auto valid=std::any_of(catalog.at("candidates").begin(),catalog.at("candidates").end(),[&](const auto& c){
     const auto& allowed=c.at("keys");
     return c.at("actor")==item.at("actor") && c.at("package")==item.at("package") &&
       c.at("digest")==item.at("digest") && c.at("signer")==item.at("signer") &&
       std::find(allowed.begin(),allowed.end(),item.at("resource"))!=allowed.end();
    });
    check(valid,"Layer authorization changed");
   }
   selections.push_back(std::move(item));
  }
  std::set<std::string> keep;for(const auto& item:selections)keep.insert(item.at("package").get<std::string>());
  for(const auto& row:spec.at("grants"))if(keep.contains(row.at("owner").get<std::string>())){
   const auto owner=row.at("owner").get<std::string>();
   check(owner!=event.candidate.package || (row.at("digest")==event.candidate.digest && row.at("signer")==event.candidate.signer),"Cannot mix versions of one package");
   grants.push_back(row);trust[owner]=row.at("signer");archives[owner]=old/"library"/(owner+".p4mod");
  }
 }
 if(remove)check(removed,"Selected component is not worn");
 else {
 Json* existing=nullptr;for(auto& row:grants)if(row.at("owner")==event.candidate.package)existing=&row;
 if(!existing){grants.push_back({{"owner",event.candidate.package},{"digest",event.candidate.digest},{"signer",event.candidate.signer},{"keys",Json::array()}});existing=&grants.back();}
 std::set<std::string> keys;for(const auto& key:existing->at("keys"))keys.insert(key.get<std::string>());
 for(const auto& key:event.candidate.keys){
  keys.insert(key);auto selected=selection(grant,event.candidate.actor,"body",key);
  if(layer)selected["layer"]=slot;
  selections.push_back(std::move(selected));
 }
 (*existing)["keys"]=keys;trust[event.candidate.package]=event.candidate.signer;archives[event.candidate.package]=source;
 }
 const auto revisions=base/"revisions";if(!fs::exists(fs::symlink_status(revisions)))fs::create_directory(revisions);dir(revisions);
 const auto id=token();const auto stage=revisions/("stage-"+id),dest=revisions/id;check(!fs::exists(fs::symlink_status(stage))&&!fs::exists(fs::symlink_status(dest)),"Revision collision");fs::create_directory(stage);
 try {
  fs::create_directory(stage/"library");for(const auto& [owner,path]:archives){regular(path);fs::copy_file(path,stage/"library"/(owner+".p4mod"));}
  writeNew(stage/"trust.json",trust);writeNew(stage/"grant.json",{{"schema",1},{"grants",grants},{"selections",selections}});
  auto verify=discover(stage/"library",trust);
  for(const auto& item:selections){auto owner=item.at("package").get<std::string>();auto found=std::find_if(grants.begin(),grants.end(),[&](const auto& r){return r.at("owner")==owner;});check(found!=grants.end(),"Missing grant");
   Grant g{owner,found->at("digest").get<std::string>(),found->at("signer").get<std::string>(),{}};for(const auto& k:found->at("keys"))g.keys.insert(k.get<std::string>());(void)restore(verify,{g},item);}
  (void)layers::plan(verify,selections,components_);
  check(read(base/"candidates.json",8192)==marker && active(base)==previous,"Wardrobe changed during publication");
  fs::rename(stage,dest);
  const auto rollback=previewing_?anchor_:previous;
  Json journal={{"schema",1},{"to",id},{"candidates",event.revision}};
  journal["from"]=previous?Json(*previous):Json(nullptr);journal["anchor"]=rollback?Json(*rollback):Json(nullptr);
  replace(base/"preview-pending.json",journal);mark(base,id);
 }catch(...){std::error_code ignored;fs::remove_all(stage,ignored);throw;}
 if(!previewing_)anchor_=previous;current_=id;candidates_=event.revision;previewing_=true;
}
void SelectionTransaction::Handle(const PanelEvent& event){
 switch(event.action){
  case PanelAction::none:return;
  case PanelAction::layer:
  case PanelAction::remove_part:
  case PanelAction::try_on:Preview(event);return;
  case PanelAction::save:Save();return;
  case PanelAction::restore:Restore();return;
  case PanelAction::close:Close();return;
 }
}
void SelectionTransaction::Save(){
 WriterLock lock(root_);const auto base=root_/"wardrobe";check(previewing_&&active(base)==std::optional<std::string>(current_),"Preview changed");
 const auto marker=read(base/"candidates.json",8192);check(marker.value("schema",0)==1&&marker.value("revision",std::string{})==candidates_,"Candidate authorization changed");
 replace(base/"confirmed.json",{{"schema",1},{"revision",current_},{"candidates",candidates_}});
 anchor_.reset();previewing_=false;std::error_code ec;fs::remove(base/"preview-pending.json",ec);check(!ec,"Cannot clear preview recovery");
}
void SelectionTransaction::Cancel(){if(!previewing_)return;WriterLock lock(root_);check(active(root_/"wardrobe")==std::optional<std::string>(current_),"Preview changed");mark(root_/"wardrobe",anchor_);current_=anchor_.value_or("");anchor_.reset();previewing_=false;
 std::error_code ec;fs::remove(root_/"wardrobe"/"preview-pending.json",ec);check(!ec,"Cannot clear preview recovery");}
void SelectionTransaction::Restore(){
 WriterLock lock(root_);const auto base=root_/"wardrobe";
 if(previewing_){check(active(base)==std::optional<std::string>(current_),"Preview changed");mark(base,anchor_);
  current_=anchor_.value_or("");anchor_.reset();previewing_=false;
  std::error_code ec;fs::remove(base/"preview-pending.json",ec);check(!ec,"Cannot clear preview recovery");}
 const auto marker=read(base/"candidates.json",8192);const auto candidate=marker.at("revision").get<std::string>();
 check(marker.value("schema",0)==1&&hex(candidate,32),"Invalid candidate authorization");
 const auto old=active(base);mark(base,{});
 try{replace(base/"confirmed.json",{{"schema",1},{"revision",nullptr},{"candidates",candidate}});}
 catch(...){mark(base,old);throw;}
 current_.clear();candidates_=candidate;
}
void SelectionTransaction::Close(){Cancel();}
}
