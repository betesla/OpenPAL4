#include "core/effects/effect_range_random.h"
#include "core/effects/effect_random.h"
#include <array>
#include <ctime>
#include <ostream>
#include <stdexcept>
namespace pal4::portable {
struct EffectRangeRandom::Impl final:pal4::IEffectRandomRuntime {
    static constexpr unsigned object=0x1000;
    std::array<unsigned,2> words{};unsigned singleton{},seed{};std::uint64_t draws{};TimeSource time;
    Impl(unsigned initial,TimeSource clock):time(std::move(clock)){
        if(!time)time=[]{return static_cast<std::uint32_t>(std::time(nullptr));};
        (void)pal4::EffectRandom::Construct(object,initial,*this);seed=words[1];
    }
    ~Impl(){(void)pal4::EffectRandom::Destruct(object,*this);}
    unsigned ReadWord(unsigned address)override{if(address!=object&&address!=object+4)throw std::logic_error("effect random foreign state read");return words[(address-object)/4];}
    void WriteWord(unsigned address,unsigned value)override{if(address!=object&&address!=object+4)throw std::logic_error("effect random foreign state write");words[(address-object)/4]=value;}
    unsigned Singleton()override{return singleton;}
    void SetSingleton(unsigned value)override{if(value&&value!=object)throw std::logic_error("effect random foreign singleton");singleton=value;}
    unsigned CurrentTime()override{return time();}
    void FreeObject(unsigned)override{throw std::logic_error("effect random has a unique C++ owner");}
};
EffectRangeRandom::EffectRangeRandom(unsigned seed,TimeSource clock):impl_(std::make_unique<Impl>(seed,std::move(clock))){}
EffectRangeRandom::~EffectRangeRandom()=default;
double EffectRangeRandom::NextRange(float a,float b){const auto value=pal4::EffectRandom::NextRange(Impl::object,a,b,*impl_);++impl_->draws;return value;}
std::uint32_t EffectRangeRandom::State()const{return impl_->words[1];}
std::uint64_t EffectRangeRandom::Draws()const{return impl_->draws;}
void EffectRangeRandom::WriteReport(std::ostream& out)const{out<<"{\"generator\":\"original_effect_random\",\"seed\":"<<impl_->seed<<",\"state\":"<<State()<<",\"draws\":"<<Draws()<<'}';}
}
