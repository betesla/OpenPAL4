#pragma once
#include "ui/game/ui_text_image_overlay.h"
#include "ui/game/ui_overlay_caption.h"
#include <memory>
#include <windows.h>

namespace pal4 {
namespace portable {class DrawOverlayView;}
// Explicit view uses source values and owner-local resource identities; it
// needs no DLL module. Legacy consumers borrow the live CEGUI DLL/System.
// Text buffers use host strings; no private VC6 allocator is copied.
// Destroy overlays before this runtime and before stopping the UI session.
class NativeUiTextImageOverlay final : public IUiTextImageOverlayRuntime {
public:
    NativeUiTextImageOverlay(HMODULE,std::uint32_t width,std::uint32_t height,std::shared_ptr<portable::DrawOverlayView> view={});
    ~NativeUiTextImageOverlay();
    // Validate four original numeric fonts through the selected resource path.
    // The legacy FontManager remains the owner only for legacy consumers.
    void LoadCombatFonts();
    bool UsesView()const noexcept;
    // Rebind this element to an owner-local semantic resource. Its source
    // image's extent is preserved; no shared image or URI is overridden.
    void SetCaption(std::uint32_t element,UiOverlayCaption);
    std::uint8_t ReadByte(std::uint32_t) override;
    std::uint32_t ReadWord(std::uint32_t) override;
    void WriteByte(std::uint32_t,std::uint8_t) override;
    void WriteWord(std::uint32_t,std::uint32_t) override;
    void CopyText(std::uint32_t,std::string_view) override;
    void SetTextErrorFlag(std::uint32_t,std::uint8_t) override;
    void ReallocateText(std::uint32_t,std::uint32_t) override;
    std::uint32_t CreateCeguiString(std::u32string_view) override;
    std::uint32_t GetFont(std::uint32_t) override;
    std::uint32_t GetImage(std::uint32_t,std::string_view) override;
    void DestroyCeguiString(std::uint32_t) override;
    void CleanupTextBuffer(std::uint32_t) override;
    std::uint32_t FreeTextAllocation(std::uint32_t) override;
    std::uint32_t RenderWidth() override;
    std::uint32_t RenderHeight() override;
    std::string ConvertToUtf8(std::uint32_t) override;
    float FontLineSpacing(std::uint32_t) override;
    std::array<float,2> ImageSize(std::uint32_t) override;
    float MeasureText(std::uint32_t,std::string_view,float) override;
    void DrawImage(std::uint32_t,const UiOverlayRect&,const UiOverlayRect&,float) override;
    void DrawOverlayText(std::uint32_t,std::string_view,const UiOverlayRect&,const UiOverlayRect&,float,float) override;
    [[nodiscard]] std::size_t OwnedTexts() const noexcept;
    [[nodiscard]] std::size_t TemporaryStrings() const noexcept;
private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};
}
