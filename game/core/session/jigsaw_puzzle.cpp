#include "core/session/jigsaw_puzzle.h"

#include "core/objects/object_memory.h"
#include "ui/game/jigsaw_window_input.h"
#include "ui/game/ui_property_grid.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <stdexcept>
#include <utility>
#include <vector>

namespace pal4::portable {
namespace {
constexpr std::uint32_t frame=0x1000, event=0x2000, board_widget=0x3000;
constexpr float result_delay=4.f; // Original JigsawWindowResult closeGame timer.
}

struct JigsawPuzzle::Board final:IUiPropertyGridRuntime,IJigsawWindowInputRuntime {
    explicit Board(JigsawPuzzle& puzzle,std::int32_t layout):owner(puzzle),temporary(memory.Allocate(200)),grid(0,0,*this) {
        if(!grid.Dispatch(6+layout,*this) || !grid.Byte(0x4c))
            throw std::logic_error("original Jigsaw move-budget layout unavailable");
    }

    JigsawPuzzle& owner;
    ObjectMemory memory;
    std::uint32_t temporary;
    UiPropertyGrid grid;
    std::vector<std::pair<std::string,std::string>> images;
    const ImageDraw* drawing{};
    Phase phase{Phase::playing};
    float result_elapsed{};
    std::uint32_t scan{};
    std::array<float,2> origin{},point{};

    std::uint32_t Allocate(std::uint32_t bytes) override{return memory.Allocate(bytes);}
    void Free(std::uint32_t address) override{(void)memory.Free(address);}
    std::uint8_t ReadByte(std::uint32_t address) override{
        if(address==frame+0x18c)return phase!=Phase::playing;
        return memory.ReadByte(address);
    }
    std::uint32_t ReadWord(std::uint32_t address) override{
        if(address==frame+0x184)return board_widget;
        if(address==frame+0x6c)return grid.Word(0x40)!=0;
        if(address==event+0x10)return scan;
        if(address==event+0x1c)return 0; // SDL presenter sends only left button release.
        return memory.ReadDword(address);
    }
    void WriteWord(std::uint32_t address,std::uint32_t word) override{memory.WriteDword(address,word);}
    void WriteByte(std::uint32_t address,std::uint8_t byte) override{memory.WriteByte(address,byte);}
    void InvokeCallback(std::uint32_t,UiPropertyGrid&) override{throw std::logic_error("foreign Jigsaw initializer");}
    std::uint32_t LookupFont(const char*) override{return 0;/* image-only layouts do not draw text */}
    std::string LookupGameTextUtf8(std::uint32_t) override{throw std::logic_error("unexpected Jigsaw grid text");}
    std::uint32_t SetCodepointText(std::uint32_t) override{throw std::logic_error("unexpected Jigsaw grid glyph");}
    std::uint32_t LookupImage(const char* set,const char* name) override{
        const std::pair<std::string,std::string> key(set,name);
        const auto it=std::find(images.begin(),images.end(),key);
        if(it!=images.end())return static_cast<std::uint32_t>(it-images.begin()+1);
        images.push_back(key);
        return static_cast<std::uint32_t>(images.size());
    }
    std::array<float,2> ImageDimensions(std::uint32_t image) override{
        const auto& [set,name]=images.at(image-1);
        const auto size=owner.image_size_(set,name);
        if(!std::isfinite(size[0]) || !std::isfinite(size[1]) || size[0]<=0 || size[1]<=0)
            throw std::logic_error("invalid original Jigsaw image dimensions");
        return size;
    }
    std::uint32_t TemporaryElementAddress() override{return temporary;}
    std::uint8_t UnwrittenSequenceMarker() override{return 0;}
    bool CheckPlacementViaAnchor(std::uint32_t anchor,UiPropertyGrid& source,std::uint32_t element,
                                const std::array<std::int32_t,2>& target) override{
        if(ReadWord(anchor)!=UiPlacementSequenceRule::kVtable && ReadWord(anchor)!=UiPropertyGrid::kAnchorVtable)
            throw std::logic_error("foreign Jigsaw placement anchor");
        return UiPlacementRule::BasicCanOccupy(target,element,source.Grid(),*this);
    }
    std::uint32_t GetAnchorProperty(std::uint32_t anchor,UiPropertyGrid& source) override{
        const auto* rule=source.SequenceRule();
        if(ReadWord(anchor)!=UiPlacementSequenceRule::kVtable || !rule)
            throw std::logic_error("missing original Jigsaw completion anchor");
        return rule->MatchesImageLinks(source,*this);
    }
    void DestroyElementString(std::uint32_t) override{} // No strings in these image layouts.
    void DestroyTemporaryElement(std::uint32_t) override{}
    void DrawImage(std::uint32_t image,const UiFloatRect& rect,float) override{
        const auto& [set,name]=images.at(image-1);
        (*drawing)(set,name,rect);
    }

    std::array<float,4> GetBoardRect(std::uint32_t) override{return {origin[1],0.f,origin[0],0.f};}
    std::array<float,2> ReadPoint(std::uint32_t) override{return point;}
    std::uint32_t ProcessMouse(std::uint32_t,const std::array<float,2>& top_left,const std::array<float,2>& cursor) override{
        return static_cast<std::uint32_t>(grid.ProcessPointerEvent(top_left,cursor,*this));
    }
    std::uint32_t ProcessDirection(std::uint32_t,JigsawDirection direction) override{
        switch(direction){
        case JigsawDirection::Left:return static_cast<std::uint32_t>(grid.MoveSelectionLeft(*this));
        case JigsawDirection::Right:return static_cast<std::uint32_t>(grid.MoveSelectionRight(*this));
        case JigsawDirection::Up:return static_cast<std::uint32_t>(grid.MoveSelectionUp(*this));
        case JigsawDirection::Down:return static_cast<std::uint32_t>(grid.MoveSelectionDown(*this));
        }
        throw std::logic_error("invalid Jigsaw direction");
    }
    void ResetSelection(std::uint32_t) override{(void)grid.ClearActiveElement(*this);}
    void ConfirmSelection(std::uint32_t) override{(void)grid.ActivateSelectedElement(*this);}
    void Redraw(std::uint32_t) override{} // The presenter draws directly from the current grid.
    bool IsComplete(std::uint32_t) override{return grid.GetAnchorProperty(*this)!=0;}
    void ShowResult(std::uint32_t,std::uint32_t success) override{
        phase=success?Phase::won:Phase::exhausted;
        owner.result_=success?1:0;
        PlaySound(success?"WA23.wav":"WA24.wav",0);
    }
    std::uint32_t UpdateCounter(std::uint32_t owning_frame) override{
        if(grid.Word(0x48)==0)ShowResult(owning_frame,0);
        return 0;
    }
    void PlaySound(std::string_view file,std::uint32_t) override{if(owner.audio_)owner.audio_(file);}
    std::uint32_t Close(std::uint32_t,std::uint32_t,std::uint32_t) override{phase=Phase::inactive;return 0;}
};

JigsawPuzzle::JigsawPuzzle()=default;
JigsawPuzzle::~JigsawPuzzle()=default;
void JigsawPuzzle::BindAssets(ImageSize image_size){image_size_=std::move(image_size);}
void JigsawPuzzle::BindAudio(Audio audio){audio_=std::move(audio);}
ScriptResponse JigsawPuzzle::Invoke(const ScriptRequest& request){
    const auto& call=request.call;
    if(call.system_id==131 && call.arguments.empty())return {result_,false};
    if(call.system_id!=301 || call.arguments.size()!=1)throw std::invalid_argument("invalid Jigsaw script call");
    const auto layout=std::get<std::int32_t>(call.arguments[0]);
    if(layout<0 || layout>=12)throw std::out_of_range("Jigsaw type outside original layouts");
    if(wait_ || !image_size_)throw std::logic_error("Jigsaw script wait or asset owner unavailable");
    auto board=std::make_unique<Board>(*this,layout);
    board_=std::move(board);
    result_=0;
    wait_=request.token;
    return {{},true};
}
bool JigsawPuzzle::visible() const noexcept{return phase()!=Phase::inactive;}
JigsawPuzzle::Phase JigsawPuzzle::phase() const noexcept{return board_?board_->phase:Phase::inactive;}
int JigsawPuzzle::remaining() const{return board_?std::bit_cast<std::int32_t>(board_->grid.Word(0x48)):0;}
const std::string& JigsawPuzzle::TitleUtf8() const{
    static const std::string empty;
    return board_?board_->grid.TitleUtf8():empty;
}
std::array<float,2> JigsawPuzzle::CellSize() const{
    if(!board_)return {};
    return {std::bit_cast<float>(board_->grid.Word(0x30)),std::bit_cast<float>(board_->grid.Word(0x34))};
}
void JigsawPuzzle::Pointer(std::array<float,2> origin,std::array<float,2> point){
    if(!visible())return;
    board_->origin=origin;board_->point=point;
    (void)JigsawWindowInput::OnMouseButtonUp(frame,event,*board_);
}
void JigsawPuzzle::KeyUp(std::uint32_t native_scan){
    if(!visible())return;
    board_->scan=native_scan;
    (void)JigsawWindowInput::OnKeyUp(frame+0x28,event,*board_);
}
bool JigsawPuzzle::Holding() const {
    return visible() && board_->grid.Word(0x40)!=0;
}
void JigsawPuzzle::Confirm(){
    // Enter activates the focused piece; Esc drops an active one without closing.
    KeyUp(Holding()?1u:28u);
}
void JigsawPuzzle::CycleFocus(bool next){
    if(phase()==Phase::playing)(void)board_->grid.CyclePuzzleFocus(next,*board_);
}
void JigsawPuzzle::Close(){if(visible())(void)JigsawWindowInput::OnCloseClick(frame,*board_);}
void JigsawPuzzle::Draw(std::array<float,2> origin,const ImageDraw& draw){
    if(!visible())return;
    if(!draw)throw std::logic_error("Jigsaw image draw owner unavailable");
    board_->drawing=&draw;
    try{board_->grid.Render(origin,0.f,*board_);}
    catch(...){board_->drawing=nullptr;throw;}
    board_->drawing=nullptr;
}
void JigsawPuzzle::Advance(float elapsed){
    if(!std::isfinite(elapsed) || elapsed<0)throw std::invalid_argument("invalid Jigsaw elapsed time");
    if((phase()==Phase::won || phase()==Phase::exhausted) && (board_->result_elapsed+=elapsed)>=result_delay)
        board_->phase=Phase::inactive;
}
std::optional<ScriptToken> JigsawPuzzle::TakeCompletion() noexcept{
    if(visible())return {};
    board_.reset();
    return std::exchange(wait_,std::nullopt);
}
bool JigsawPuzzle::CancelWait(ScriptToken token) noexcept{
    if(!wait_ || *wait_!=token)return false;
    Reset();
    return true;
}
void JigsawPuzzle::Reset() noexcept{board_.reset();wait_.reset();result_=0;}
} // namespace pal4::portable
