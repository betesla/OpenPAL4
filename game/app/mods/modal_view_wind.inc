// Wind from the source package's filtered noise algorithm, adapted from
// 22.05 kHz waveOut to the game's 48 kHz stereo mixer. No music bus changes.
struct Wind {
    std::array<std::int16_t,2048> silence{};
    Mix_Chunk chunk{};
    int channel{-1};
    std::atomic<float> level{},bank{};
    float volume{},low{},slow{},gust{},amplitude{},pan{};
    std::uint32_t seed{0x6ed6e1u};
    float noise(){
        seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;
        return float(seed&65535)/32767.5f-1.f;
    }
    static void synth(int,void* stream,int length,void* context) noexcept {
        auto& w=*static_cast<Wind*>(context);
        auto* out=static_cast<std::int16_t*>(stream);
        const float target=w.level.load(),turn=w.bank.load();
        for(int i=0;i<length/4;i++){
            w.low+=.02565f*(w.noise()-w.low);
            w.slow+=.00138f*(w.low-w.slow);
            w.gust+=.0000413f*(w.noise()-w.gust);
            w.amplitude+=.000276f*(target-w.amplitude);
            w.pan+=.00046f*(turn-w.pan);
            float a=(w.low-.7f*w.slow)*w.amplitude*(.32f+1.8f*std::abs(w.gust));
            *out++=std::int16_t(std::clamp(a*(1-.35f*w.pan),-1.f,1.f)*32767);
            *out++=std::int16_t(std::clamp(a*(1+.35f*w.pan),-1.f,1.f)*32767);
        }
    }
    void stop(){
        if(channel<0)return;
        if(Mix_QuerySpec(nullptr,nullptr,nullptr)){
            Mix_HaltChannel(channel);
            Mix_UnregisterEffect(channel,synth);
        }
        int expected=channel;
        sceneAudioReservedChannel.compare_exchange_strong(expected,-1);
        channel=-1;
    }
    ~Wind(){stop();}
    void start(float gain){
        volume=gain;
        int hz=0,n=0;
        Uint16 fmt=0;
        if(!gain || !Mix_QuerySpec(&hz,&fmt,&n) || hz!=48000 || n!=2 || fmt!=AUDIO_S16SYS)return;
        for(int i=0;i<Mix_AllocateChannels(-1);++i)if(!Mix_Playing(i)){
            int expected=-1;
            if(!sceneAudioReservedChannel.compare_exchange_strong(expected,i))return;
            channel=i;
            chunk.abuf=reinterpret_cast<Uint8*>(silence.data());
            chunk.alen=sizeof(silence);
            chunk.volume=MIX_MAX_VOLUME;
            if(!Mix_RegisterEffect(channel,synth,nullptr,this) || Mix_PlayChannel(channel,&chunk,-1)<0)stop();
            return;
        }
    }
    void focus(bool active){
        if(channel>=0){if(active)Mix_Resume(channel);else Mix_Pause(channel);}
    }
};
