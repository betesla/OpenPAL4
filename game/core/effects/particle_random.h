#pragma once
namespace pal4::portable {
class ParticleRandom {
public:
    virtual ~ParticleRandom()=default;
    virtual unsigned Time()=0;
    virtual void Seed(unsigned)=0;
    virtual int Next15()=0;
};
}
