#include "audio_bindings.h"
#include "core/base/frame_profile.h"
#include "core/resources/game_path.h"
#include "core/resources/read_reserve.h"
#include "core/resources/mounted_resource.h"
#include "core/scene/game_scene_renderer.h"
#include "media.h"
#include "core/extensions/presentation/pack.h"
#include <array>
#include "sdl_clock.h"
#include "media/audio/audio.h"
#include "media/video/movie_player.h"
#include <SDL_mixer.h>
#if defined(PAL4_SDL_MIXER_EXPECT_POSITION) && !SDL_MIXER_VERSION_ATLEAST(2,6,0)
#error "SDL_mixer headers do not match the configured position-capable library"
#endif
#include <algorithm>
#include <fstream>
#include <stdexcept>
namespace pal4::sdl_game {
using namespace portable;
namespace pp=pal4::presentation::pack;
#if (defined(__ANDROID__) && !defined(PAL4_ANDROID_MODS)) || defined(PAL4_IOS)
static constexpr bool allowMp4=false;
#else
static constexpr bool allowMp4=true;
#endif
#ifdef PAL4_MOD_COMBAT
static constexpr bool hasMusicMounts=true;
#else
static constexpr bool hasMusicMounts=false;
#endif
Media::Media(ChapterHost& host,std::string audio_backend):host_(host),audio_backend_(std::move(audio_backend)){
    if(host_.game_media){bound_media_services_=host_.game_media.get();bound_media_generation_=host_.game_media->Generation();
#if SDL_MIXER_VERSION_ATLEAST(2,6,0) || defined(__SWITCH__)
        bound_media_services_->BindMusicStopTransport(this,[this]{
            return audio_ ? audio_->CaptureFieldMusic() : MusicBookmark{};
        },SDL_MIXER_VERSION_ATLEAST(2,6,0));
#endif
    }
}
void Media::RestoreGraphics(){
#ifdef PAL4_SDL_VULKAN
    return; // software mpv does not mutate Vulkan state.
#else
    if(!host_.scene_renderer)return; // Legacy GLES path has no librw state cache.
    std::string error;
    if(!host_.scene_renderer->Backend().device().restoreAfterExternalRenderer(error))
        throw std::runtime_error("movie graphics handoff: "+error);
#endif
}
void Media::ResetMovie(){
    const bool hadMovie=bool(movie_);
    movie_.reset();
    next_source_=0;from_pack_=false;
    title_movie_=false;title_movie_member_.clear();
    if(audio_)audio_->MuteForMovie(false);
    if(hadMovie)RestoreGraphics();
}
Media::~Media(){
    try{ResetMovie();}catch(const std::exception& error){host_.trace<<"movie graphics cleanup failed: "<<error.what()<<'\n';}
#if SDL_MIXER_VERSION_ATLEAST(2,6,0) || defined(__SWITCH__)
    if(bound_media_services_ && host_.game_media.get()==bound_media_services_ &&
       host_.game_media->Generation()==bound_media_generation_)
        bound_media_services_->UnbindMusicStopTransport(this);
#endif
}
void Media::RecordMovieEvent(MovieEventKind kind,std::string detail){
    if(!pending_ || pending_->kind!=MediaKind::movie)throw std::logic_error("movie event has no operation");
    movie_events_.push_back({static_cast<std::uint64_t>(movie_events_.size())+1,pending_->generation,pending_->id,kind,pending_->movie,std::move(detail)});
}
void Media::FinishMedia(bool success,std::string error){if(!pending_||!host_.game_media||!host_.game)throw std::logic_error("media completion has no script owner");const auto detail=error;const auto completion=host_.game_media->Complete(pending_->generation,pending_->id,success,std::move(error));if(!completion||!host_.game->Complete(completion->token,completion->error))throw std::logic_error("media completion lost script wait");if(pending_->kind==MediaKind::movie)RecordMovieEvent(success?MovieEventKind::completed:MovieEventKind::failed,detail);host_.trace<<"SDL media completed id="<<pending_->id<<" success="<<success<<std::endl;pending_.reset();}
void Media::EnsureAudioOutput(){
    if(movie_ || (pending_ && pending_->kind==MediaKind::movie))
        throw std::logic_error("SDL audio output cannot open during a movie");
    if(!audio_)audio_=std::make_unique<Audio>(MakeAudioBindings(host_));
}
void Media::StartMovie(std::string_view name){
    const auto start=Ticks();
    for(const auto folder:{std::string_view{"VideoA"},std::string_view{"VideoB"}}){
        const auto packagePath=ResolveOriginalPath(host_.game_data+"/"+std::string(folder)+".cpk").string();
        std::ifstream input(packagePath,std::ios::binary);
        if(!input)continue;
        PackageReader package(input);
        std::string member(name);
        if(!package.Find(member))member=std::string(folder)+"\\"+member;
        const auto info=package.Find(member);
        if(!info)continue;
        if(audio_)audio_->MuteForMovie(true);
        from_pack_=false;
        if(const auto& pack=pp::active;pack && !pack->movies.empty()){
            const auto key=pp::fold(std::string(name.substr(name.find_last_of("/\\")+1)));
            const auto it=pack->movies.find(key);
            if(it!=pack->movies.end())while(next_source_<it->second.size()){
                const auto& source=it->second[next_source_++];
                if(source.codec=="mp4" && !allowMp4){
                    host_.trace<<"presentation movie unsupported codec=mp4 member="<<source.member<<std::endl;
                    continue;
                }
                try{
                    ResourceRegistry::ReadScope generation(gameResources);
                    const auto file=gameResources.open(source.member);
                    std::array<std::uint8_t,16> header{};
                    if(!file || !pp::movieMagic(source,{reinterpret_cast<const char*>(header.data()),file.read(0,header)}))
                        throw std::runtime_error("missing or invalid movie source");
                    movie_=OpenMoviePlayer(packagePath,source.member,true,{},audio_backend_);
                    from_pack_=true;
                    host_.trace<<"presentation movie stock="<<key<<" codec="<<source.codec
                               <<" member="<<source.member<<" bytes="<<file.size<<std::endl;
                    break;
                }catch(const std::exception& e){
                    host_.trace<<"presentation movie rejected member="<<source.member<<" reason="<<e.what()<<std::endl;
                }
            }
        }
        if(!from_pack_){
        const bool direct=info->codec==1 && !info->encryption;
        std::vector<std::uint8_t> bytes;
#if !defined(__ANDROID__) && !defined(PAL4_IOS)
        if(!direct)bytes=package.Read(member,512u*1024u*1024u);
#endif
        movie_=OpenMoviePlayer(packagePath,member,direct,std::move(bytes),audio_backend_);
        }
#if defined(__ANDROID__) || defined(__APPLE__)
        // Media lifetimes can restart between title and chapter playback; a
        // delayed touch must never be accepted by a different movie.
        static std::uint64_t nextMovieId{};
        movie_playback_id_=++nextMovieId;
#endif
        if(!from_pack_)host_.trace<<"original movie archive="<<folder<<" member="<<member<<" bytes="<<info->decoded_bytes<<" prepare_ms="<<Ticks()-start<<std::endl;
        RestoreGraphics();
        if(movie_speed_!=1.0)movie_->SetSpeed(movie_speed_);
        return;
    }
    throw std::runtime_error("original movie member is missing from VideoA and VideoB: "+std::string(name));
}
std::vector<std::uint8_t> Media::ReadMusic(const std::string& member){
    if(hasMusicMounts && member.size()>4 && member.size()<=128 &&
       member.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-")==std::string::npos){
        auto name=member;
        for(char& c:name)if(c>='A' && c<='Z')c=static_cast<char>(c-'A'+'a');
        if(name.ends_with(".mp3"))
            if(auto file=gameResources.open("palmusic/"+name))return file.bytes(64u<<20);
    }
    const auto path=ResolveOriginalPath(host_.game_data+"/Music/"+member.substr(0,member.size()-4)+".smp");
    std::error_code ec;
    const auto modified=std::filesystem::last_write_time(path,ec);
    const auto fileSize=ec?0:std::filesystem::file_size(path,ec);
    if(!ec){
        for(auto it=tracks_.begin();it!=tracks_.end();++it){
            if(it->archive!=path || it->member!=member)continue;
            if(it->modified!=modified || it->file_size!=fileSize){
                tracks_.erase(it);
                break;
            }
            tracks_.splice(tracks_.begin(),tracks_,it);
            try{return tracks_.front().bytes;}
            catch(const std::bad_alloc&){
                if(!pal4::portable::reserve::Bank::current)throw;
                auto bytes=std::move(tracks_.front().bytes);
                tracks_.clear();
                return bytes;
            }
        }
    }
    std::ifstream input(path,std::ios::binary);
    if(!input)throw std::runtime_error("original music package is missing");
    PackageReader package(input);
    const auto* bank=pal4::portable::reserve::Bank::current;
    const auto donations=bank?bank->donated:0;
    auto bytes=package.Read(member);
    if(bank && bank->donated!=donations){
        // Do not duplicate a last-resort allocation for the cache.
        tracks_.clear();return bytes;
    }
    // Field -> battle -> victory -> field. Bound both size and track count.
    constexpr std::size_t budget=12u*1024*1024;
    if(!ec && bytes.size()<=budget){
        auto used=bytes.size();
        for(const auto& track:tracks_)used+=track.bytes.size();
        while(tracks_.size()>=3 || used>budget){
            used-=tracks_.back().bytes.size();
            tracks_.pop_back();
        }
        try{tracks_.push_front({path,modified,fileSize,member,bytes});}
        catch(const std::bad_alloc&){
            if(!bank)throw;
            tracks_.clear();
        }
    }
    return bytes;
}
void Media::StartMusic(const MediaCommand& command){
    auto bytes=ReadMusic(command.music.member);
    if(!audio_)audio_=std::make_unique<Audio>(MakeAudioBindings(host_));
    audio_->PlayMusic(std::move(bytes),command.music,command.id);
}
void Media::Poll(){profile::Scope profile_scope("media.poll");
    if(host_.media_cancel_pending){if(pending_ && pending_->kind==MediaKind::movie)RecordMovieEvent(MovieEventKind::cancelled);ResetMovie();audio_.reset();pending_.reset();host_.media_cancel_pending=false;}
    if(movie_)movie_->Poll(host_.trace);
    // Asynchronous decoder failures before frame zero can retry without
    // replacing the script operation or completing it twice.
    if(movie_ && from_pack_ && movie_->ended && !movie_->frames && !movie_->Error().empty() &&
       (pending_ || title_movie_)){
        host_.trace<<"presentation movie decode fallback error="<<movie_->Error()<<std::endl;
        movie_.reset();
        try{
            RestoreGraphics();
            StartMovie(title_movie_?title_movie_member_:pending_->movie);
            if(paused_)movie_->Pause(true);
        }catch(const std::exception& e){
            if(!title_movie_)FinishMedia(false,e.what());
            ResetMovie();
        }
    }
    if(movie_){if(movie_->loaded && !movie_started_){movie_started_=true;if(!title_movie_)RecordMovieEvent(MovieEventKind::started);}if(movie_->ended&&(pending_ || title_movie_)){auto error=movie_->Error();host_.trace<<"movie ended position="<<movie_->position<<" frames="<<movie_->frames<<" error="<<error<<std::endl;if(!title_movie_){const bool success=error.empty();FinishMedia(success,std::move(error));}ResetMovie();}}
    if(audio_){audio_->Poll();if(pending_ && pending_->kind==MediaKind::play_music && audio_->MusicPlaying())FinishMedia(true);}
    if(!pending_&&!movie_&&host_.game_media){while(const auto command=host_.game_media->TakeCommand()){
        if(command->kind==MediaKind::stop_music){
            if(command->requires_completion)throw std::logic_error("music control must not own a script wait");
            const bool applied=audio_&&audio_->ApplyScriptMusicStop(command->target_music_operation,command->music_stop_mode,command->music_stop_seconds,command->music_stop_threshold_bits);
            host_.trace<<"SDL music stop control id="<<command->id<<" target="<<command->target_music_operation<<" mode="<<command->music_stop_mode<<" applied="<<applied<<std::endl;
            continue;
        }
        if(!command->requires_completion && command->kind==MediaKind::play_music){
            try{
                StartMusic(*command);
                host_.game_media->CompleteBackgroundMusic(command->generation,command->id,true);
            }catch(const std::exception& error){
                host_.game_media->CompleteBackgroundMusic(command->generation,command->id,false);
                host_.trace<<"SDL scene music error member="<<command->music.member<<" error="<<error.what()<<std::endl;
            }
            continue;
        }
        if(!command->requires_completion)throw std::logic_error("non-waiting media command has unsupported kind");
        pending_=*command;if(command->kind==MediaKind::movie){movie_started_=false;RecordMovieEvent(MovieEventKind::requested);}try{
        if(command->kind==MediaKind::movie)StartMovie(command->movie);
        else if(command->kind==MediaKind::play_music)StartMusic(*command);
        else if(command->kind==MediaKind::pause_music || command->kind==MediaKind::resume_music){if(audio_)audio_->PauseMusic(command->kind==MediaKind::pause_music);FinishMedia(true);}
        else throw std::logic_error("unsupported SDL media command kind");
        }catch(const std::exception& error){host_.trace<<"SDL media error="<<error.what()<<std::endl;FinishMedia(false,error.what());ResetMovie();}
        if(pending_)break;
    }}
    if(host_.sound_services){while(const auto command=host_.sound_services->TakeCommand()){
        if(command->kind==SoundCommandKind::stop){if(audio_)audio_->StopSound(command->handle);continue;}
        if(command->kind==SoundCommandKind::pause || command->kind==SoundCommandKind::resume){if(audio_)audio_->PauseSound(command->handle,command->kind==SoundCommandKind::pause);continue;}
        try{if(movie_)throw std::runtime_error("sound during movie audio handoff is not bound");if(!audio_)audio_=std::make_unique<Audio>(MakeAudioBindings(host_));audio_->PlaySound(*command);}
        catch(const std::exception& error){host_.trace<<"audio mixer sound failed="<<error.what()<<std::endl;host_.sound_services->Event(command->generation,command->handle,"failed",error.what());}
    }}
}
void Media::PlayTitleMovie(std::string_view name){
    if(movie_ || pending_)throw std::logic_error("media is busy");
    if(name.size()<5 || name.size()>128 || name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-")!=name.npos || name.find("..")!=name.npos || name.front()=='.')throw std::invalid_argument("invalid title movie member");
    auto ext=std::string(name.substr(name.size()-4));for(auto& c:ext)if(c>='A' && c<='Z')c=static_cast<char>(c+('a'-'A'));
    if(ext!=".bik")throw std::invalid_argument("unsupported title movie extension");
    title_movie_=true;title_movie_member_=name;movie_started_=false;
    try{StartMovie(name);}catch(...){ResetMovie();throw;}
}
bool Media::PlayingMovie() const{return bool(movie_);}
bool Media::MovieLoaded() const noexcept{return movie_ && movie_->loaded;}
std::uint64_t Media::MovieFrames() const noexcept{return movie_?movie_->frames:0u;}
bool Media::SkipMovie(std::string_view source){
    if(movie_ && title_movie_){host_.trace<<"title movie skipped source="<<source<<std::endl;ResetMovie();return true;}
    if(!movie_ || !pending_ || pending_->kind!=MediaKind::movie)return false;
    host_.trace<<"movie user_skip id="<<pending_->id<<" member="<<pending_->movie<<" position="<<movie_->position<<" frames="<<movie_->frames<<" source="<<source<<std::endl;
    ResetMovie(); // 停止解码和音频、恢复渲染状态后，只完成此视频拥有的脚本等待。
    const auto completion=host_.game_media->SkipMovie(pending_->generation,pending_->id);
    if(!completion || !host_.game->Complete(completion->token,completion->error))throw std::logic_error("movie skip lost script wait");
    RecordMovieEvent(MovieEventKind::skipped,std::string(source));pending_.reset();return true;
}
void Media::DrawMovie(int width,int height){profile::Scope profile_scope("media.draw");if(!movie_)return;
    movie_->Draw(width,height,movieFrameSink_);
#ifndef PAL4_SDL_VULKAN
    RestoreGraphics();
#endif
}
void Media::Pause(bool paused){if(paused_==paused)return;paused_=paused;if(movie_)movie_->Pause(paused);if(audio_)audio_->Pause(paused);}
void Media::SetMovieSpeed(double speed){
    if(movie_speed_==speed)return;
    if(movie_)movie_->SetSpeed(speed);
    movie_speed_=speed;
}
}
