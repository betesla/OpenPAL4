#include "rmlui_picture_gallery.h"
#include "ui/rmlui/views/control_page_view.h"
#include "ui/game/control_page_view.h"
#include <algorithm>
#include <stdexcept>
#include <utility>
namespace pal4::sdl_game {
using namespace portable;
struct RmlPictureGallery::Impl {
 DialogAssets assets;std::shared_ptr<ControlPageView> preview,full;std::vector<OriginalPicture> records;int selected{},maskParent{-1},fullIndex{},navigation{1};bool visible{},viewing{};
 Impl(Rml::Context& context,std::string root,UiReader reader,const OriginalDatabaseCatalogs& data)
  :assets(reader),preview(rmlui::CreateControlPageView(context,root,reader,"picturePreviewWindow")),full(rmlui::CreateControlPageView(context,root,reader,"PictureViewWindow")) {
  for(const auto& p:data.pictures)if(static_cast<std::int32_t>(p.id)>=100)records.push_back(p);
  preview->BindInput([this](const ControlPointerEvent& e){
   if(e.kind==ControlPointerEvent::Kind::activate && e.control=="BtnClose"){Close();return;}
   for(int i=0;i<10;++i)if(e.control=="Img"+std::to_string(i+1)){
    if(e.kind==ControlPointerEvent::Kind::move)Select(i);
    if(e.kind==ControlPointerEvent::Kind::activate){Select(i);Show();}return;}
  });
  full->BindInput([this](const ControlPointerEvent& e){
   if(e.kind==ControlPointerEvent::Kind::move && (e.control=="BtnLeft" || e.control=="BtnRight")){navigation=e.control=="BtnLeft"?0:1;return;}
   if(e.kind!=ControlPointerEvent::Kind::activate)return;
   if(e.control=="BtnClose")Back();else if(e.control=="BtnLeft"){navigation=0;Move(-1);}else if(e.control=="BtnRight"){navigation=1;Move(1);}});
  full->SetImageFormatting("Image",2,2);
 }
 ~Impl(){preview->BindInput({});full->BindInput({});Close();}
 const OriginalPicture* Thumbnail(int i)const {const auto id=unsigned(100+i);const auto it=std::find_if(records.begin(),records.end(),[&](const auto& p){return p.id==id;});return it==records.end()?nullptr:&*it;}
 void Select(int i){if(i<0||i>=10)return;selected=i;const auto* item=Thumbnail(i);
  if(maskParent!=i){preview->ReparentControl("ImgSelectMask","Img"+std::to_string(i+1));maskParent=i;}preview->SetPosition("ImgSelectMask",{0,0});
  const auto size=preview->ParentSize("ImgSelectMask");preview->SetSize("ImgSelectMask",size);preview->SetVisible("ImgSelectMask",true);if(item)preview->SetText("StaticInfo",item->description);
 }
 void UpdateImage(){if(fullIndex<0||fullIndex>=int(records.size()))throw std::logic_error("picture selection missing");const auto* item=&records[fullIndex];auto file=item->file;std::replace(file.begin(),file.end(),'\\','/');if(file.empty()||file.find('/')!=file.npos||file.find("..")!=file.npos)throw std::invalid_argument("invalid original picture file");full->SetFileImage("Image",std::string("picture/")+file);full->SetEnabled("BtnLeft",fullIndex>0);full->SetEnabled("BtnRight",fullIndex+1<int(records.size()));}
 void Show(){const auto* item=Thumbnail(selected);if(!item)return;fullIndex=int(item-records.data());navigation=fullIndex+1<int(records.size())?1:0;preview->SetPresented(false);viewing=true;full->SetPresented(true);UpdateImage();}
 void Back(){if(!viewing)return;full->SetPresented(false);full->SetFileImage("Image",{});viewing=false;preview->SetPresented(true);Select(fullIndex);}
 void Move(int n){const int next=fullIndex+n;if(next>=0&&next<int(records.size())){fullIndex=next;UpdateImage();}}
 void Open(){if(visible)return;visible=true;viewing=false;preview->SetPresented(true);const auto fallback=assets.Image("imagesets/biaoti2_0.imageset","01");for(int i=0;i<10;++i){auto name="Img"+std::to_string(i+1);const auto* p=Thumbnail(i);preview->SetImage(name,p?assets.Image("imagesets/biaoti2_0.imageset",p->preview):fallback);preview->SetEnabled(name,p!=nullptr);preview->SetInputBlocker(name,true);preview->SetAlwaysOnTop(name,true);}Select(0);}
 void Close(){if(!visible)return;preview->PointerCancel();full->PointerCancel();preview->SetPresented(false);full->SetPresented(false);full->SetFileImage("Image",{});visible=false;viewing=false;maskParent=-1;}
};
RmlPictureGallery::RmlPictureGallery(Rml::Context& c,std::string root,UiReader reader,const OriginalDatabaseCatalogs& data):impl_(std::make_unique<Impl>(c,std::move(root),std::move(reader),data)){}
RmlPictureGallery::~RmlPictureGallery()=default;
void RmlPictureGallery::Open(){impl_->Open();}void RmlPictureGallery::Close(){impl_->Close();}bool RmlPictureGallery::Visible()const noexcept{return impl_->visible;}
RmlPictureGallery::Snapshot RmlPictureGallery::Inspect()const{
 const auto& p=*impl_;const auto full=p.full->Snapshot();Snapshot result{p.visible,p.viewing,p.selected,p.fullIndex};
 result.first_enabled=p.visible && !p.viewing && p.preview->IsEnabled("Img1");result.full_document_open=full.document_open;
 if(const auto found=full.controls.find("Image");found!=full.controls.end() && found->second.image)result.image=*found->second.image;
 return result;
}
void RmlPictureGallery::Draw(float dt){if(impl_->visible)(impl_->viewing?impl_->full:impl_->preview)->Draw(dt);}
bool RmlPictureGallery::Key(std::uint32_t key){auto& p=*impl_;if(!p.visible)return false;if(key==1){if(p.viewing)p.Back();else p.Close();return true;}if(p.viewing){if(key==203){if(p.fullIndex>0)p.navigation=0;}else if(key==205){if(p.fullIndex+1<int(p.records.size()))p.navigation=1;}else if(key==28)p.Move(p.navigation?1:-1);else return false;return true;}int n=p.selected;if(key==203)--n;else if(key==205)++n;else if(key==200)n-=5;else if(key==208)n+=5;else if(key==28){p.Show();return true;}else return false;p.Select(n);return true;}
void RmlPictureGallery::PointerMove(float x,float y){if(impl_->visible)(impl_->viewing?impl_->full:impl_->preview)->PointerMove(x,y);}void RmlPictureGallery::PointerDown(){if(impl_->visible)(impl_->viewing?impl_->full:impl_->preview)->PointerDown();}void RmlPictureGallery::PointerUp(){if(impl_->visible)(impl_->viewing?impl_->full:impl_->preview)->PointerUp();}void RmlPictureGallery::PointerCancel(){if(impl_->visible){impl_->preview->PointerCancel();impl_->full->PointerCancel();}}
}
