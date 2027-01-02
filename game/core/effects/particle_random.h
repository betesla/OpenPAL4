#pragma once
namespace pal4::portable {
class ParticleRandom {
public:
    virtual ~ParticleRandom()=default;
    // True only if drawing cannot re-enter an emitter or inspect its in-flight streams.
    virtual bool IsolatedDraws() const noexcept {return false;}
    virtual unsigned Time()=0;
    virtual void Seed(unsigned)=0;
    virtual int Next15()=0;
};
}
