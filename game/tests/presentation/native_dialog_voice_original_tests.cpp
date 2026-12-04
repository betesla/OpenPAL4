#include "core/effects/native_dialog_voice_playback.h"
#include "ports/windows_rw/bink/native_miles_digital_driver.h"
#include "ports/windows_rw/bink/native_miles_sound_2d_runtime.h"
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace {
void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
}
int main(int argc,char** argv){
    try{
        Check(argc==2,"provide prepared original resource/codec root");
        pal4::NativeMilesDigitalDriver driver(argv[1]);
        Check(driver.Open(),"Miles driver open");
        driver.SetMasterVolume(0.f);
        pal4::NativeMilesSound2dRuntime samples(argv[1],driver);
        pal4::NativeDialogVoicePlayback voice(samples);
        const auto bg=samples.PlayNamedSound("WA22.wav",0);
        const auto h=voice.Play("gamedata\\PALSound\\45259.mp3");
        if(!h)throw std::runtime_error(samples.LastError());
        const auto timing=samples.SampleMilliseconds(h);
        Check(timing[0]>0 && timing[0]<30000,"decoded original voice duration");
        Check(samples.IsPlaying(h) && samples.IsPlaying(bg),"voice coexists with other sound");
        samples.SetVolume(.25f);
        Check(samples.VolumeLevels(h)==std::array<float,2>{.25f,.25f},"voice follows live SFX volume");
        // Keep the dialogue held: observe the actual sample reach its natural
        // end, rather than assuming a successful handle means complete speech.
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(timing[0]+3000);
        while(samples.IsPlaying(h) && std::chrono::steady_clock::now()<deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        const auto final=samples.SampleMilliseconds(h);
        Check(!samples.IsPlaying(h),"voice naturally completes");
        samples.Update();
        Check(!samples.Exists(h) && samples.IsPlaying(bg),"completed voice bytes/sample retired independently");
        voice.Stop();
        Check(voice.Handle()==0 && samples.IsPlaying(bg),"stale completed handle close is safe");
        const auto interrupted=voice.Play("gamedata\\PALSound\\45261.mp3");
        Check(interrupted && samples.IsPlaying(interrupted),"next caption starts its own clip");
        voice.Stop();voice.Stop();
        Check(!samples.Exists(interrupted) && samples.IsPlaying(bg),"close stops only voice and repeated close is safe");
        Check(!voice.Play("gamedata\\PALSound\\PAL4_MISSING_VOICE.mp3") && !voice.Handle(),"missing voice publishes zero");
        Check(!samples.PlayNamedSound("../45259.mp3",1),"voice cannot escape sound directory");
        const auto patch=voice.Play("gamedata\\PALSound\\99001.mp3");
        Check(patch && samples.IsPlaying(patch),"patch-only voice resource resolves");
        voice.Stop();
        std::cout<<"VOICE PASS caption=45259 duration_ms="<<timing[0]<<" final_ms="<<final[1]
                 <<" natural_end=1 close_stop=1 missing_zero=1 patch=99001 muted=1\n";
        samples.StopAll();
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
