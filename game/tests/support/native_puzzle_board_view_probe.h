#pragma once
#include "ui/game/native_puzzle_board.h"
#include "ui/game/native_ui_text_image_overlay.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/game/draw_overlay_view.h"
#include <iostream>
#include <fstream>
namespace pal4::test {
// Same shared rule consumers, independent original resource/draw oracle.
// Does not open PuzzleWindow or advance a script/game result.
inline void VerifyNativePuzzleBoardView(NativeCeguiUiSession& ui,const NativeGameDatabase& db,
    const std::filesystem::path& root,const std::filesystem::path& output,
    const std::function<void(const std::filesystem::path&,const std::function<void()>&)>& capture){
    const auto check=[](bool v,const char* m){if(!v)throw std::runtime_error(m);};
    check(ui.UiPresentation()&&ui.UiPresentation()->DrawOverlay(),"puzzle board requires ordinary draw port");
    check(ui.LoadImageset(root,"gamedata\\ui\\imagesets\\youshang_0.imageset"),"puzzle oracle source atlas");
    NativeUiTextImageOverlay resources(nullptr,800,600,ui.UiPresentation()->DrawOverlay());
    NativePuzzleBoard original(GetModuleHandleW(L"CEGUIBase.dll"),db),modern(resources,db);
    const bool queued=ui.OverlayQueueEnabled();ui.SetOverlayQueueEnabled(true);
    struct Restore{NativeCeguiUiSession& ui;bool queued;~Restore(){ui.ClearQueuedOverlays();ui.SetOverlayQueueEnabled(queued);}} restore{ui,queued};
    std::filesystem::create_directories(output);unsigned rows{},steps{};
    const auto source=ui.ReadUiResource("imagesets/youshang0.png");check(source&&!source->empty(),"original puzzle alpha evidence");
    {std::ofstream file(output/"source-atlas.png",std::ios::binary);file.write(reinterpret_cast<const char*>(source->data()),source->size());check(bool(file),"puzzle source atlas evidence write");}

    const auto compare=[&]{
        const auto a=original.Elements(),b=modern.Elements();check(a.size()==b.size(),"puzzle element count differs");
        check(original.TitleUtf8()==modern.TitleUtf8()&&original.Counter()==modern.Counter()&&original.UsesMoveBudget()==modern.UsesMoveBudget()&&original.HasActiveSelection()==modern.HasActiveSelection()&&original.Complete()==modern.Complete(),"puzzle original rule state differs");
        check(original.OwnedStrings()==modern.OwnedStrings(),"puzzle live element text ownership differs");
        for(unsigned i=0;i<a.size();++i){check(a[i].property==b[i].property&&a[i].origin==b[i].origin&&a[i].extent==b[i].extent,"puzzle original placement geometry differs");++rows;}
    };
    for(int type=0;type<18;++type){
        original.Initialize(type);modern.Initialize(type);compare();
        for(const bool replacement:{false,true}){
            auto& board=replacement?modern:original;const auto before=ui.QuadCalls();
            capture(output/(std::to_string(type)+(replacement?"-rmlui.rgba":"-original.rgba")),[&]{board.Render({160.f,80.f},.01f);});
            check(replacement?ui.QuadCalls()==before:ui.QuadCalls()>before,"puzzle modern/oracle submission boundary");
        }
        original.Confirm();modern.Confirm();compare();
        for(const auto direction:{JigsawDirection::Left,JigsawDirection::Right,JigsawDirection::Up,JigsawDirection::Down}){check(original.Move(direction)==modern.Move(direction),"puzzle original navigation result differs");compare();++steps;}
        original.ResetSelection();modern.ResetSelection();compare();
        check(original.Pointer({160,80},{165,85})==modern.Pointer({160,80},{165,85}),"puzzle pointer rule result differs");compare();
    }
    check(!resources.TemporaryStrings()&&!resources.OwnedTexts(),"puzzle resource temporary owners leak");
    std::cout<<"Native puzzle board view: layouts=18 GPU_pairs=18 rule_steps="<<steps<<" element_checks="<<rows<<" no_DLL_resource_module=1 no_DLL_submission=1 temporary_cleanup=1 actual_window=0\n";
}
}
