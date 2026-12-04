#include "app/sdl/vulkan_player_options.h"
#include "core/effects/dialog_manager_settings.h"
#include "core/saves/native_dialog_settings_snapshot.h"
#include "core/session/game_session.h"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <stdexcept>

using namespace pal4;
using namespace pal4::portable;
using namespace pal4::sdl_game;
namespace {
void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
PlayerSettingOption& Row(std::vector<PlayerSettingOption>& rows,const char* id){
    const auto it=std::find_if(rows.begin(),rows.end(),[&](const auto& row){return row.id==id;});
    if(it==rows.end())throw std::runtime_error("missing settings row");return *it;
}
}
int main(){
    const auto stamp=std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path=std::filesystem::temp_directory_path()/("pal4-vulkan-options-"+std::to_string(stamp)+".set");
    ChapterHost host;DialogManagerState state{};NativeDialogSettingsSnapshot snapshot;snapshot.Reset(state);
    snapshot.SetAudioLevel(0,.8f);snapshot.SetAudioLevel(1,.6f);snapshot.SetAudioLevel(2,.6f);
    host.global_settings=&state;host.global_snapshot=&snapshot;
    host.settings_store=std::make_unique<FileSettingsStore>(path);
    int saves=0,audio_calls=0;float music=0,sound=0;
    host.save_global_settings=[&]{++saves;};
    VulkanPlayerOptions options(host,[&](float m,float s){++audio_calls;music=m;sound=s;},"SDL");
    auto rows=options.Read();
    Check(Row(rows,"MusicVolume").value==80 && Row(rows,"SoundVolume").value==60,"saved levels");
    Check(!Row(rows,"Tutorial").enabled && !Row(rows,"LeftDeadzone").enabled,"unsupported options disabled");
    Row(rows,"MusicVolume").value=25;Row(rows,"SoundVolume").value=40;Row(rows,"VoiceEnabled").value=0;
    Row(rows,"ClipDistance").value=1-Row(rows,"ClipDistance").value;
    const auto expectedClip=Row(rows,"ClipDistance").value;
    options.Apply(rows);
    Check(saves==1 && audio_calls==1 && music==.25f && sound==.4f,"live mixer and save");
    Check(snapshot.AudioLevel(0)==.25f && snapshot.AudioLevel(1)==.4f && snapshot.AudioLevel(2)==.4f,"native levels");
    Check(!host.settings.dialogue_voice_enabled && !host.settings_store->Load().dialogue_voice_enabled && !state.Byte(20u),"voice persistent");
    Check(state.Word(12u)==static_cast<std::uint32_t>(expectedClip),"distance setting persisted to original owner");
    auto invalid=options.Read();Row(invalid,"Tutorial").value=1-Row(invalid,"Tutorial").value;
    bool rejected=false;try{options.Apply(invalid);}catch(const std::invalid_argument&){rejected=true;}
    Check(rejected && saves==1 && audio_calls==1,"unsupported edit rejected before side effects");
    invalid=options.Read();invalid.pop_back();rejected=false;
    try{options.Apply(invalid);}catch(const std::invalid_argument&){rejected=true;}
    Check(rejected && saves==1,"incomplete request rejected");
    std::filesystem::remove(path);
}
