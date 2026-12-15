#pragma once
#include "native_smoke_observation.h"
#include "native_smoke_pointer.h"
#include "ui/game/control_page_view.h"
#include <fstream>
#include <chrono>

namespace pal4::rmlui::test {
// Observes the real menu/media owners. Sends ordinary window messages only;
// never changes unlock flags, decoder clocks, script contexts or completion.
class NativeMovieMenuSmoke final {
    unsigned stage_{}, due_{}, paused_frame_{}, index_{}, opened_{}, max_frame_{}, natural_count_{}, natural_id_{};
    std::map<unsigned,unsigned> counts_;
    std::vector<unsigned> available_;
    std::chrono::steady_clock::time_point started_=std::chrono::steady_clock::now();
    static void Check(bool value, const char* why) { if (!value) throw std::runtime_error(why); }
    static void Click(HWND window, const std::array<float, 4>& r, bool cancel = false) {
        const auto point = SmokeSourcePoint(window,r[0]+r[2]/2,r[1]+r[3]/2);
        Check(PostMessageW(window, WM_MOUSEMOVE, 0, point) && PostMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, point), "movie ordinary pointer down");
        if (cancel) Check(PostMessageW(window, WM_CANCELMODE, 0, 0), "movie pointer cancellation");
        Check(PostMessageW(window, WM_LBUTTONUP, 0, point), "movie ordinary pointer up");
    }
public:
    bool Observe(const NativeSmokeObservation& o, unsigned frame, const std::filesystem::path& output,
                 const std::function<void(const std::filesystem::path&)>& capture) {
        if(std::chrono::steady_clock::now()-started_>std::chrono::seconds(90))throw std::runtime_error("movie production-clock workflow timed out");
        const auto preview = o.presentation->MoviePreview(), play = o.presentation->MoviePlay();
        const bool browsing = preview && preview->Presented(), playing = play && play->Presented();
        { std::ofstream p(output / "movie-progress.json"); p << "{\"stage\":" << stage_ << ",\"frame\":" << frame << ",\"movie_frame\":" << o.title_movie_frame << ",\"movie_count\":" << o.title_movie_count << ",\"unlock_mask\":" << o.title_movie_unlock << ",\"records\":" << o.title_movie_records.size() << ",\"index\":" << index_ << ",\"playing\":" << playing << ",\"preview\":" << browsing << '}'; }
        if (playing) Check(o.game_state == 0 && !o.bink && !o.scene, "title movie must remain in actual Logo without a script state12 wait");
        if(stage_==11 && playing){max_frame_=std::max(max_frame_,o.title_movie_frame);natural_count_=o.title_movie_count;}
        if (frame < due_) return false;
        due_ = frame + 2;
        if (stage_ == 0 && o.menu && !o.loading) {
            Check(o.title_movie_unlock != 0, "movie smoke requires actual source unlocked movies");
            for (const auto& [id, name] : o.title_movie_records)
                if (o.title_movie_unlock & (1u << id)) available_.push_back(id);
            if(available_.empty())throw std::runtime_error("no eligible source movie; mask="+std::to_string(o.title_movie_unlock)+" records="+std::to_string(o.title_movie_records.size()));
            for (unsigned i = 0; i < 3; ++i) QueueSmokeKey(o.window, VK_DOWN, 208);
            QueueSmokeKey(o.window, VK_RETURN, 28); stage_ = 1; return false;
        }
        if (stage_ == 1 && browsing) {
            Check(!playing && !o.menu && !o.title_movie_active, "movie preview replaces title menu");
            for (unsigned id = 0; id < 13; ++id)
                Check(preview->IsEnabled("Img" + std::to_string(id + 1)) == bool(o.title_movie_records.contains(id) && (o.title_movie_unlock & (1u << id))), "movie thumbnail must match actual source unlock mask");
            capture(output / "movie-preview.rgba");
            // Exercise a genuinely locked thumbnail when the source provides one.
            for (unsigned id = 0; id < 13; ++id) if (!(o.title_movie_unlock & (1u << id))) {
                Click(o.window, preview->Rectangle("Img" + std::to_string(id + 1))); stage_ = 2; return false;
            }
            stage_ = 2; return false;
        }
        if (stage_ == 2) {
            Check(browsing && !playing && !o.title_movie_active, "locked movie must not start playback");
            Click(o.window, preview->Rectangle("Img"+std::to_string(available_.front()+1)), true); stage_ = 3; return false;
        }
        if (stage_ == 3) {
            Check(browsing && !playing && !o.title_movie_active, "cancelled movie thumbnail must not activate");
            // Original Enter activates the source-selected first thumbnail.
            QueueSmokeKey(o.window, VK_RETURN, 28); stage_ = 4; return false;
        }
        if (stage_ == 4 && playing && o.title_movie_frame >= 5) {
            Check(!browsing && !o.menu && o.title_movie_active && o.title_movie_ready && o.title_movie_name == o.title_movie_records.at(available_.front()), "first title movie must decode the actual source record");
            counts_[available_.front()]=o.title_movie_count;
            capture(output / "movie-play.rgba");
            Click(o.window, play->Rectangle("BtnPause")); stage_ = 5; return false;
        }
        if (stage_ == 5 && o.title_movie_paused) {
            paused_frame_ = o.title_movie_frame; due_ = frame + 12; stage_ = 6; return false;
        }
        if (stage_ == 6) {
            Check(playing && o.title_movie_paused && o.title_movie_ready && o.title_movie_frame == paused_frame_, "Bink pause must retain frame across ordinary game updates");
            capture(output / "movie-paused.rgba"); Click(o.window, play->Rectangle("BtnPause")); stage_ = 7; return false;
        }
        if (stage_ == 7 && !o.title_movie_paused && o.title_movie_frame > paused_frame_ + 1) {
            paused_frame_ = o.title_movie_frame; Click(o.window, play->Rectangle("BtnPlay")); stage_ = 8; return false;
        }
        if (stage_ == 8 && playing) {
            Check(o.title_movie_active && !o.title_movie_paused && o.title_movie_frame < paused_frame_ && o.title_movie_name == o.title_movie_records.at(available_.front()), "original Play button restarts the selected movie without returning to preview");
            Click(o.window, play->Rectangle("BtnClose")); ++opened_; index_ = 1; stage_ = 9; return false;
        }
        if (stage_ == 9 && browsing) {
            Check(!playing && !o.title_movie_active && !o.title_movie_ready && !play->Snapshot().document_open, "stop must return to preview and release media/page");
            if (index_ < available_.size()) {
                Click(o.window, preview->Rectangle("Img" + std::to_string(available_[index_] + 1))); stage_ = 10;
            } else {
                // Choose a naturally short movie from actual opened metadata;
                // keep its production clock and completion policy intact.
                natural_id_=std::min_element(counts_.begin(),counts_.end(),[](const auto& a,const auto& b){return a.second<b.second;})->first;
                Click(o.window, preview->Rectangle("Img"+std::to_string(natural_id_+1))); stage_ = 11;
            }
            return false;
        }
        if (stage_ == 10 && playing && o.title_movie_ready) {
            Check(!browsing && o.title_movie_active && o.title_movie_name == o.title_movie_records.at(available_.at(index_)), "each unlocked movie must use its actual database filename");
            counts_[available_.at(index_)]=o.title_movie_count;
            ++opened_; ++index_; Click(o.window, play->Rectangle("BtnClose")); stage_ = 9; return false;
        }
        if (stage_ == 11) {
            if (playing) { max_frame_ = std::max(max_frame_, o.title_movie_frame); natural_count_ = o.title_movie_count; return false; }
            if (!browsing) return false;
            Check(natural_count_ > 1 && max_frame_ >= natural_count_ - 1 && !o.title_movie_active && !o.title_movie_ready && !play->Snapshot().document_open, "natural movie completion must return and release resources");
            capture(output / "movie-completed.rgba"); Click(o.window, preview->Rectangle("BtnClose")); stage_ = 12; return false;
        }
        if (stage_ == 12 && o.menu) {
            Check(!browsing && !playing && !preview->Snapshot().document_open && !play->Snapshot().document_open, "movie pages release on menu return");
            capture(output / "movie-menu-return.rgba"); QueueSmokeKey(o.window, VK_RETURN, 28); stage_ = 13; return false;
        }
        if (stage_ == 13 && browsing) { QueueSmokeKey(o.window, VK_ESCAPE, 1); stage_ = 14; return false; }
        if (stage_ == 14 && o.menu) {
            Check(!browsing && !playing && !preview->Snapshot().document_open && !play->Snapshot().document_open && !o.title_movie_active, "movie reopen/Escape must release pages and media");
            std::ofstream r(output / "gameplay.json");
            r << "{\"status\":\"passed\",\"scope\":\"actual title movie preview and playback\",\"menu_backend\":\"rmlui\",\"movie_backend\":\"rmlui\",\"source_unlock_mask\":" << o.title_movie_unlock
              << ",\"eligible_source_movies\":" << available_.size() << ",\"natural_movie_id\":" << natural_id_ << ",\"natural_movie_count\":" << natural_count_ << ",\"unlocked_movies\":" << opened_ << ",\"ordinary_keyboard_input\":true,\"ordinary_pointer_input\":true,\"pointer_cancel\":true,\"source_records\":true,\"source_unlocks\":true,\"pause_resume\":true,\"restart\":true,\"stop_return\":true,\"natural_completion\":true,\"natural_max_frame\":" << max_frame_
              << ",\"logo_state_preserved\":true,\"menu_return_and_reopen\":true,\"documents_released\":true,\"media_released\":true,\"frames\":" << frame << ",\"all_ui_migrated\":false,\"full_game_teardown\":false}";
            r.close(); Check(bool(r), "movie menu receipt"); return true;
        }
        return false;
    }
};
}
