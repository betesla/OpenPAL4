#pragma once
#include <RmlUi/Core/EventListener.h>
#include <RmlUi/Core/Types.h>
#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace Rml { class Context; class Element; class ElementDocument; }
namespace pal4::portable { struct SourceFontMetrics;class UiSequencePlayback;struct UiSequenceFrame; }
namespace pal4::rmlui {

struct UiEvent {
    std::string layout, control, type, value;
    int row{-1};
};
struct ListRow { std::string key; std::vector<std::string> cells; bool enabled{true}; };

// Game-thread-only. The game owns RmlUi global startup, context, file/render
// interfaces and simulation time. A session owns its documents and listeners.
// No Win32/SDL/CEGUI types cross the game-facing interface.
class Session final : private Rml::EventListener {
public:
    explicit Session(Rml::Context& context, std::string asset_root = {});
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;
    void Open(std::string key, const std::string& document_path);
    void OpenHidden(std::string key, const std::string& document_path);
    void Close(std::string_view key);
    void CloseAll();
    void Resize(int width, int height);
    void SetPageVisible(std::string_view page, bool visible);
    void SetVisible(std::string_view page, std::string_view control, bool visible);
    void SetEnabled(std::string_view page, std::string_view control, bool enabled);
    void SetText(std::string_view page, std::string_view control, std::string_view utf8);
    void SetVariant(std::string_view page, std::string_view control, unsigned value);
    void SetValue(std::string_view page, std::string_view control, std::string_view value);
    std::string GetValue(std::string_view page, std::string_view control);
    void SetOptions(std::string_view page, std::string_view control, const std::vector<ListRow>& options);
    void SetImage(std::string_view page, std::string_view control, std::string_view path);
    void SetProgress(std::string_view page, std::string_view control, float progress);
    void SetOpacity(std::string_view page, std::string_view control, float opacity);
    void SetRectangle(std::string_view page, std::string_view control, std::array<float,4> box);
    void SetRows(std::string_view page, std::string_view control, const std::vector<ListRow>& rows);
    void SelectRow(std::string_view page, std::string_view control, int row);
    void Focus(std::string_view page, std::string_view control);
    void AdvanceTime(float seconds);
    // Original frame metadata for alpha-tested input, independent of the
    // authored replacement skin. Uses the same shared clock as rendering;
    // the returned metadata is borrowed until this Session is destroyed.
    const portable::UiSequenceFrame* HoverSequenceFrame(std::string_view page,std::string_view control)const;
    // Drain outside RmlUi dispatch, so callbacks can safely open/close pages.
    std::vector<UiEvent> DrainEvents();
    std::size_t ControlCount(std::string_view page) const;
    Rml::Element& Element(std::string_view page, std::string_view control);
    // Keep source attributes/geometry while replacing a generic form control
    // with a container for an original game skin and input adapter.
    Rml::Element& UseManualControl(std::string_view page,std::string_view control);
    // Copy one source widget and its skin/content, excluding child widgets.
    // Names belong to the page; no game record or legacy pointer is stored.
    Rml::Element& CopyControl(std::string_view page,std::string_view source,std::string_view name,std::string_view parent);
    void ReparentControl(std::string_view page,std::string_view name,std::string_view parent);

    Rml::ElementDocument& Document(std::string_view page);
    std::shared_ptr<const portable::SourceFontMetrics> SourceMetrics(std::string_view name,int size)const;
private:
    void LoadPage(std::string key, const std::string& document_path, bool show);
    struct Page {
        Rml::ElementDocument* document{};
        std::unordered_map<std::string,Rml::Element*> controls;
    };
    Rml::Context& context_;
    std::unordered_map<std::string,Page> pages_;
    std::vector<UiEvent> events_;
    int width_{800}, height_{600};
    std::string asset_root_;
    std::unordered_map<std::string,std::string> sprites_;
    std::unordered_map<std::string,std::shared_ptr<portable::UiSequencePlayback>> sequences_;
    void ProcessEvent(Rml::Event& event) override;
    void Layout(Page& page);
};
std::string EscapeText(std::string_view value);
} // namespace pal4::rmlui
