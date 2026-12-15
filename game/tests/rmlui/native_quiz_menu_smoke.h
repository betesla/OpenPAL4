#pragma once
#include "native_smoke_observation.h"
#include "native_smoke_pointer.h"
#include "ui/game/control_page_view.h"
#include <fstream>
#include <iterator>
#include <cstring>

namespace pal4::rmlui::test {
// Drives the real menu through ordinary messages. Source questions, settings,
// result requests and active members are observed without mutating their owners.
class NativeQuizMenuSmoke final {
    unsigned stage_{},due_{},baseline_{},index_{},run_{},selected_{},answers_{},post_{},tutorial_shown_{};
    std::array<unsigned,3> initial_flags_{};
    std::string settings_before_;
    static void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
    static void Click(HWND window,const std::array<float,4>& r,bool cancel=false){
        const auto p=SmokeSourcePoint(window,r[0]+r[2]/2,r[1]+r[3]/2);
        Check(PostMessageW(window,WM_MOUSEMOVE,0,p)&&PostMessageW(window,WM_LBUTTONDOWN,MK_LBUTTON,p),"quiz pointer press");
        if(cancel)Check(PostMessageW(window,WM_CANCELMODE,0,0),"quiz pointer cancel");
        Check(PostMessageW(window,WM_LBUTTONUP,0,p),"quiz pointer release");
    }
    static std::string Settings(const NativeSmokeObservation& o){std::ifstream f(o.quiz_settings_path,std::ios::binary);Check(bool(f),"quiz private settings file");return {std::istreambuf_iterator<char>(f),{}};}
    static unsigned Word(const std::string& bytes,unsigned offset){Check(bytes.size()>=offset+4,"quiz serialized settings range");unsigned value{};std::memcpy(&value,bytes.data()+offset,4);return value;}
    const NativeSmokeObservation::QuizQuestion& Question(const NativeSmokeObservation& o,unsigned category,unsigned index)const{
        for(const auto& q:o.quiz_questions)if(q.category==category+1){if(!index--)return q;}
        throw std::runtime_error("quiz missing actual source question");
    }
    void Record(const NativeSmokeObservation& o,const std::shared_ptr<portable::ControlPageView>& view,unsigned category,unsigned index)const{
        Check(view&&view->Presented()&&view->IsVisible("PanelQuestion"),"quiz question panel visible");
        const auto& q=Question(o,category,index);const auto snapshot=view->Snapshot();
        const char* names[]{"EditQuestion","StaticAnswer1","StaticAnswer2","StaticAnswer3"};
        for(unsigned i=0;i<4;++i)Check(snapshot.controls.at(names[i]).text==std::optional{q.texts[i]},"quiz displays actual ordered database question/answers");
        const char* cats[]{"BtnHistory","BtnStory","BtnWorld"};
        for(unsigned i=0;i<3;++i)Check(view->IsEnabled(cats[i])==(i!=category),"quiz selected category availability");
    }
    static void Selection(const std::shared_ptr<portable::ControlPageView>& view,unsigned selected){
        for(unsigned i=0;i<3;++i)Check(view->IsSelected("StaticAnswer"+std::to_string(i+1))==(i==selected),"quiz exact single selected answer");
    }
public:
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::filesystem::path& output,
                 const std::function<void(const std::filesystem::path&)>& capture){
        const auto view=o.presentation->Quiz();const bool shown=view&&view->Presented();
        {std::ofstream f(output/"quiz-progress.json");f<<"{\"stage\":"<<stage_<<",\"frame\":"<<frame<<",\"run\":"<<run_<<",\"index\":"<<index_<<",\"results\":"<<o.quiz_results<<",\"saves\":"<<o.quiz_saves<<",\"activity\":"<<o.cast_activity_count<<",\"tutorial\":"<<o.tutorial<<'}';}
        if(shown)Check(o.game_state==0&&!o.bink&&!o.scene,"quiz retains Logo game state");
        if(frame<due_)return false;due_=frame+2;
        if(o.tutorial){++tutorial_shown_;capture(output/"quiz-tutorial.rgba");QueueSmokeKey(o.window,VK_RETURN,28);return false;}
        const char* cats[]{"BtnHistory","BtnStory","BtnWorld"};
        if(stage_==0&&o.menu&&!o.loading){
            Check(o.quiz_questions.size()==30,"quiz original thirty questions");
            for(unsigned c=0;c<3;++c){unsigned count{};for(const auto& q:o.quiz_questions)if(q.category==c+1){++count;Check(q.answer>=1&&q.answer<=3,"quiz valid original answer");}Check(count==10,"quiz ten original questions per category");}
            baseline_=o.cast_activity_count;initial_flags_=o.quiz_flags;
            for(unsigned i=0;i<6;++i)QueueSmokeKey(o.window,VK_DOWN,208);
            QueueSmokeKey(o.window,VK_RETURN,28);stage_=1;
        }else if(stage_==1&&shown){
            Record(o,view,0,0);Selection(view,0);Check(!o.menu&&o.cast_activity_count==baseline_+2&&o.quiz_tutorials==1,"quiz source page activities and tutorial request");
            settings_before_=Settings(o);capture(output/"quiz-question.rgba");
            for(unsigned i=0;i<4;++i)QueueSmokeKey(o.window,VK_DOWN,208);stage_=2;
        }else if(stage_==2){Record(o,view,0,0);Selection(view,2);for(unsigned i=0;i<4;++i)QueueSmokeKey(o.window,VK_UP,200);stage_=3;
        }else if(stage_==3){Record(o,view,0,0);Selection(view,0);Click(o.window,view->Rectangle("BtnStory"),true);stage_=4;
        }else if(stage_==4){Record(o,view,0,0);Click(o.window,view->Rectangle("StaticAnswer2"));stage_=5;
        }else if(stage_==5){Record(o,view,0,0);Selection(view,1);Click(o.window,view->Rectangle("BtnOk"),true);stage_=6;
        }else if(stage_==6){Record(o,view,0,0);Selection(view,1);QueueSmokeKey(o.window,VK_ESCAPE,1);stage_=7;
        }else if(stage_==7){Check(shown&&!view->IsVisible("PanelQuestion")&&o.cast_activity_count==baseline_+1,"quiz first Escape only resets questions");Click(o.window,view->Rectangle("BtnStory"));stage_=8;
        }else if(stage_==8){Record(o,view,1,0);QueueSmokeKey(o.window,VK_ESCAPE,1);stage_=9;
        }else if(stage_==9){QueueSmokeKey(o.window,VK_RIGHT,205);QueueSmokeKey(o.window,VK_RETURN,28);stage_=20;
        }else if(stage_==20){Record(o,view,2,0);QueueSmokeKey(o.window,VK_ESCAPE,1);stage_=21;
        }else if(stage_==21){Check(o.quiz_flags==initial_flags_&&!o.quiz_saves&&!o.quiz_results,"quiz cancel preserves business state");Click(o.window,view->Rectangle("BtnHistory"));stage_=10;
        }else if(stage_==10){
            const unsigned category=run_?run_-1:0;Record(o,view,category,index_);Selection(view,0);
            const auto& q=Question(o,category,index_);selected_=q.answer-1;
            if(!run_&&!index_)selected_=(selected_+1)%3;
            if(index_%2)Click(o.window,view->Rectangle("StaticAnswer"+std::to_string(selected_+1)));
            else for(unsigned i=0;i<selected_;++i)QueueSmokeKey(o.window,VK_DOWN,208);
            stage_=11;
        }else if(stage_==11){
            Record(o,view,run_?run_-1:0,index_);Selection(view,selected_);
            if(index_%2)QueueSmokeKey(o.window,VK_RETURN,28);else Click(o.window,view->Rectangle("BtnOk"));
            ++answers_;if(++index_<10)stage_=10;else stage_=12;
        }else if(stage_==12){
            Check(o.quiz_result_visible&&!view->IsVisible("PanelQuestion")&&o.quiz_results==run_+1,"quiz real result modal and reset");
            Check(o.quiz_result_text==o.quiz_result_sources.at(run_?215u:216u),"quiz original pass/fail result text");
            auto expected=initial_flags_;for(unsigned i=0;i<run_;++i)expected[i]=1;
            Check(o.quiz_flags==expected&&o.quiz_saves==run_&&o.quiz_sounds==run_,"quiz original grade controls settings and one success sound");
            const auto bytes=Settings(o);Check(Word(bytes,0)==5,"quiz settings format");
            for(unsigned i=0;i<3;++i)Check(Word(bytes,4+i*4)==expected[i],"quiz original settings writer persisted completion flags");
            if(!run_)Check(bytes==settings_before_,"failed quiz must not rewrite settings");
            capture(output/(run_?"quiz-success-"+std::to_string(run_)+".rgba":"quiz-failure.rgba"));
            QueueSmokeKey(o.window,VK_RETURN,28);stage_=13;
        }else if(stage_==13){
            Check(!o.quiz_result_visible&&o.cast_activity_count==baseline_+1,"quiz dismiss restores category activity");
            if(run_<3){++run_;index_=0;Click(o.window,view->Rectangle(cats[run_-1]));stage_=10;}
            else {Click(o.window,view->Rectangle("BtnClose"));stage_=14;}
        }else if(stage_==14&&o.menu){
            Check(!shown&&!view->Snapshot().document_open&&o.cast_activity_count==baseline_,"quiz close releases document and activities");
            capture(output/"quiz-menu-return.rgba");QueueSmokeKey(o.window,VK_RETURN,28);stage_=15;
        }else if(stage_==15&&shown){Record(o,view,0,0);Selection(view,0);Check(o.quiz_tutorials==2,"quiz reopen retains tutorial service");QueueSmokeKey(o.window,VK_ESCAPE,1);QueueSmokeKey(o.window,VK_ESCAPE,1);stage_=16;
        }else if(stage_==16&&o.menu){
            Check(!shown&&!view->Snapshot().document_open&&o.cast_activity_count==baseline_,"quiz layered Escape and reopen release");
            if(++post_<10)return false;
            // Preserve exact bytes read from the actual writer for comparison
            // with the installation file after normal process exit.
            const auto committed=Settings(o);
            {std::ofstream saved(output/"quiz-persisted.set",std::ios::binary);saved.write(committed.data(),committed.size());saved.close();Check(bool(saved),"quiz persisted settings evidence");}
            std::ofstream f(output/"gameplay.json");f<<"{\"status\":\"passed\",\"scope\":\"actual title quiz, original grading and private settings persistence\",\"menu_backend\":\"rmlui\",\"quiz_backend\":\"rmlui\",\"source_questions\":30,\"answered_questions\":"<<answers_<<",\"successful_categories\":3,\"failed_categories\":1,\"settings_saves\":"<<o.quiz_saves<<",\"success_sounds\":"<<o.quiz_sounds<<",\"tutorial_requests\":"<<o.quiz_tutorials<<",\"tutorial_shown\":"<<tutorial_shown_<<",\"ordinary_input\":true,\"source_texts_and_order\":true,\"source_answer_navigation\":true,\"selection_does_not_confirm\":true,\"pointer_cancel\":true,\"failure_preserves_settings\":true,\"real_result_modal\":true,\"actual_settings_persisted\":true,\"menu_return_and_reopen\":true,\"documents_released\":true,\"activities_restored\":true,\"frames\":"<<frame<<",\"all_ui_migrated\":false,\"full_game_teardown\":false}";f.close();Check(bool(f),"quiz receipt");return true;
        }
        return false;
    }
};
}
