#pragma once
#include "ui/game/dialog_assets.h"
#include "core/resources/original_database.h"
#include <cstdint>
#include <memory>
#include <string>
namespace Rml {class Context;}
namespace pal4::sdl_game {
class RmlPictureGallery final {
public:
 RmlPictureGallery(Rml::Context&,std::string assets,portable::UiReader,const portable::OriginalDatabaseCatalogs&);
 ~RmlPictureGallery();
 struct Snapshot {bool visible{},viewing{};int selected{},full_index{};bool first_enabled{},full_document_open{};std::string image;};
 void Open();void Close();bool Visible()const noexcept;Snapshot Inspect()const;
 void Draw(float);bool Key(std::uint32_t);void PointerMove(float,float);void PointerDown();void PointerUp();void PointerCancel();
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
