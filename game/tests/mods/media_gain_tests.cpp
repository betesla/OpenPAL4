#include "media/audio/dialogue_gain.h"
#include <array>
#include <stdexcept>
void test_media_gain(){
    std::array<std::int16_t,5> samples{12000,-12000,32767,-32768,0};
    pal4::portable::ApplyDialogueGain(samples.data(),samples.size()*sizeof(samples[0]),300);
    if(samples!=std::array<std::int16_t,5>{32767,-32768,32767,-32768,0})throw std::runtime_error("dialogue gain clipping");
    const auto before=samples;
    pal4::portable::ApplyDialogueGain(samples.data(),samples.size()*sizeof(samples[0]),100);
    if(samples!=before)throw std::runtime_error("unity gain changed samples");
    pal4::portable::ApplyDialogueGain(samples.data(),samples.size()*sizeof(samples[0]),0);
    if(samples!=std::array<std::int16_t,5>{})throw std::runtime_error("mute changed samples");
}
