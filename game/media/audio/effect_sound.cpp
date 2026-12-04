#include "media/audio/effect_sound.h"
#include "core/effects/effect_transform.h"
#include "core/compat/rw_math_compat.h"
#include "media/audio/sound3d_configuration.h"
#include "media/audio/sound3d_control.h"
#include "media/audio/sound3d_playback_facet.h"
#include "core/effects/effect_base_access.h"
#include "core/resources/xml_float_to_int.h"
#include <rw.h>
#include <bit>
#include <cmath>
#include <iomanip>
#include <stdexcept>
namespace pal4::portable {
namespace {
void Require(bool ok,const char* why){if(!ok)throw std::logic_error(why);}
rw::CombineOp Combine(unsigned mode){Require(mode<=2,"invalid effect sound matrix combine");return static_cast<rw::CombineOp>(mode);}
rw::V3d Vector(const std::array<float,3>& v){for(float f:v)Require(std::isfinite(f),"nonfinite effect sound vector");return {v[0],v[1],v[2]};}
}
struct EffectSound::Impl final:pal4::ISound3DObjectRuntime,pal4::ISound3DConfigurationRuntime,
    pal4::ISound3DControlRuntime,pal4::ISound3DPlaybackRuntime {
    static constexpr unsigned system=0x1000,frame=0x2000,matrix=0x3000,text=0x4000;
    pal4::Sound3DObjectState state{};BinaryXmlNode document;std::uint32_t& instances;pal4::INativeEffectSound* audio;
    std::string path;bool frame_owned{};rw::Matrix local{},parent{};EffectMatrix world=IdentityEffectMatrix();
    Impl(std::uint32_t& c,pal4::INativeEffectSound* a):instances(c),audio(a){local.setIdentity();parent.setIdentity();pal4::Sound3DObject::Construct(state,*this);state.words[4]=system;}
    ~Impl(){if(frame_owned)DestroyFrame(frame);pal4::Sound3DObject::Destroy(state,*this);}
    pal4::INativeEffectSound& Audio(){Require(audio!=nullptr,"effect sound audio service is not bound");return *audio;}
    unsigned SystemInstance()override{return system;}
    unsigned ReadWord(unsigned a)override{Require(a==system+164,"effect sound foreign counter read");return instances;}
    void WriteWord(unsigned a,unsigned v)override{Require(a==system+164,"effect sound foreign counter write");instances=v;}
    std::uint8_t ConstructorStackByte()override{return 0;}
    std::uint8_t ReadByte(unsigned)override{throw std::logic_error("effect sound path is host-owned");}
    void WriteByte(unsigned,std::uint8_t)override{throw std::logic_error("effect sound path is host-owned");}
    void FreeText(unsigned)override{throw std::logic_error("effect sound path has no legacy allocation");}
    void ReleaseSoundPath(pal4::Sound3DObjectState& s)override{path.clear();s.words[17]=s.words[18]=s.words[19]=0;}
    void FreeObject(pal4::Sound3DObjectState&)override{throw std::logic_error("effect sound owner cannot self-delete");}
    std::uint8_t StartPlayback(pal4::Sound3DObjectState& s,unsigned offset)override{Require(offset==28,"wrong effect sound playback facet");return pal4::Sound3DPlaybackFacet::Play(s,1,*this);}
    const BinaryXmlAttribute* Attribute(unsigned d,std::string_view key){Require(d==1,"foreign effect sound document");return document.FindAttribute(key);}
    float ReadFloat(unsigned d,std::string_view key,float fallback)override{const auto* a=Attribute(d,key);if(!a)return fallback;Require(!std::holds_alternative<std::string>(a->value),"effect sound text-number conversion is not bound");return a->ToFloat(fallback);}
    int ReadInt(unsigned d,std::string_view key,int fallback)override{const auto* a=Attribute(d,key);if(!a)return fallback;if(const auto* f=std::get_if<float>(&a->value))return pal4::XmlFloatToInt(std::bit_cast<unsigned>(*f));Require(!std::holds_alternative<std::string>(a->value),"effect sound text-number conversion is not bound");return std::bit_cast<int>(a->ToInt(std::bit_cast<unsigned>(fallback)));}
    std::string ReadString(unsigned d,std::string_view key)override{const auto* a=Attribute(d,key);if(!a)return {};const auto* value=std::get_if<std::string>(&a->value);Require(value!=nullptr,"effect sound filename is not text");return *value;}
    void UpdatePath(pal4::Sound3DObjectState& s){s.words[17]=text;s.words[18]=static_cast<unsigned>(path.size());s.words[19]=static_cast<unsigned>(path.capacity());}
    void InitializeSoundPath(pal4::Sound3DObjectState& s,std::string_view prefix)override{path=prefix;UpdatePath(s);}
    void AppendSoundFile(pal4::Sound3DObjectState& s,std::string_view file)override{path+=file;UpdatePath(s);}
    void CheckFrame(unsigned f){Require(f==frame&&frame_owned,"effect sound frame is not owned");}
    void Refresh(){rw::Matrix result{};rw::Matrix::mult(&result,&local,&parent);world={result.right.x,result.right.y,result.right.z,0,result.up.x,result.up.y,result.up.z,0,result.at.x,result.at.y,result.at.z,0,result.pos.x,result.pos.y,result.pos.z,1};}
    unsigned CreateFrame()override{Require(!frame_owned,"effect sound frame already owned");frame_owned=true;local.setIdentity();Refresh();return frame;}
    void DestroyFrame(unsigned f)override{CheckFrame(f);frame_owned=false;}
    void SetFrameIdentity(unsigned f)override{CheckFrame(f);local.setIdentity();Refresh();}
    void ScaleFrame(unsigned f,const std::array<float,3>& v,unsigned m)override{CheckFrame(f);const auto value=Vector(v);local.scale(&value,Combine(m));Refresh();}
    void RotateFrame(unsigned f,const std::array<float,3>& v,float angle,unsigned m)override{CheckFrame(f);Require(std::isfinite(angle),"nonfinite effect sound angle");const auto value=Vector(v);local.rotate(&value,angle,Combine(m));Refresh();}
    void TranslateFrame(unsigned f,const std::array<float,3>& v,unsigned m)override{CheckFrame(f);const auto value=Vector(v);local.translate(&value,Combine(m));Refresh();}
    bool AudioFacetActive(pal4::Sound3DObjectState& s,unsigned offset)override{Require(offset==60,"wrong effect sound handle facet");return s.words[15]&&Audio().Exists(s.words[15]);}
    void HandleActiveAudio(pal4::Sound3DObjectState& s,unsigned offset)override{Require(offset==60,"wrong effect sound stop facet");(void)Audio().Stop(s.words[15]);}
    void ProcessEvent(unsigned,pal4::Sound3DObjectState&)override{throw std::logic_error("effect sound queue retirement belongs to Dialog");}
    unsigned DeleteObject(pal4::Sound3DObjectState&,unsigned)override{throw std::logic_error("effect sound deletion belongs to Sequence");}
    unsigned ObjectTransform(unsigned f)override{CheckFrame(f);Refresh();return matrix;}
    std::array<float,3> Position(unsigned p){Require(p==matrix+48,"foreign effect sound position");return {world[12],world[13],world[14]};}
    std::uint8_t SetAudioPosition(pal4::Sound3DObjectState& s,unsigned offset,unsigned p)override{Require(offset==60,"wrong effect sound position facet");return Audio().SetPosition(s.words[15],Position(p));}
    bool AudioManagerInitialized()override{return audio!=nullptr;}
    void InitializeAudioManager(unsigned)override{(void)Audio();}
    std::string_view ReadSoundPath(unsigned p)override{Require(p==text,"foreign effect sound path");return path;}
    unsigned PlayMusic(std::string_view p,std::uint8_t once)override{return Audio().Play(p,false,once!=0,{},600,300);}
    unsigned Play3DSound(std::string_view p,unsigned position,std::uint8_t once,float maximum,float minimum)override{return Audio().Play(p,true,once!=0,Position(position),maximum,minimum);}
    bool AudioActive(unsigned h)override{return h&&Audio().Exists(h);}
    std::uint8_t IsPlaying(unsigned h)override{return Audio().Playing(h);}
    std::uint8_t PlayExisting(unsigned h)override{return Audio().Stop(h);} // Original617C30 calls StopAndRemove.
};
EffectSound::EffectSound(const BinaryXmlNode& n,std::uint32_t& count,pal4::INativeEffectSound* audio):impl_(std::make_unique<Impl>(count,audio)){Require(n.name=="Sound3DObject","wrong sound effect class");impl_->document=n;Require(pal4::Sound3DConfiguration::Load(impl_->state,1,*impl_)!=0,"effect sound configuration failed");}
EffectSound::~EffectSound()=default;
void EffectSound::PlaySound(bool once){(void)pal4::Sound3DPlaybackFacet::Play(impl_->state,once,*impl_);}
void EffectSound::StopSound(){(void)pal4::Sound3DPlaybackFacet::Stop(impl_->state,*impl_);}
void EffectSound::Reset(){(void)pal4::Sound3DControl::Reset(impl_->state,*impl_);}
void EffectSound::SetTimedMode(bool enabled){(void)pal4::Sound3DObject::SetEnabled(impl_->state,enabled,*impl_);}
void EffectSound::Advance(double dt){Require(std::isfinite(dt)&&dt>=0,"invalid effect sound delta");(void)pal4::Sound3DControl::UpdateAudioPosition(impl_->state,0,0,*impl_);}
void EffectSound::SetParentTransform(const std::array<float,16>& p){ValidateEffectMatrix(p);auto& m=impl_->parent;m.right={p[0],p[1],p[2]};m.up={p[4],p[5],p[6]};m.at={p[8],p[9],p[10]};m.pos={p[12],p[13],p[14]};m.flags=rw_math::FrameMatrixFlags(p);impl_->Refresh();}
const std::array<float,16>& EffectSound::Transform()const{return impl_->world;}
double EffectSound::Duration()const{return pal4::EffectBaseAccess::DefaultFactor();}
void EffectSound::WriteReport(std::ostream& out)const{const auto& r=*impl_;out<<std::setprecision(9)<<"{\"class\":\"Sound3DObject\",\"path\":"<<std::quoted(r.path)<<",\"spatial\":"<<((r.state.words[14]&255)?"true":"false")<<",\"handle\":"<<r.state.words[15]<<",\"playing_latch\":"<<((r.state.words[14]>>8)&255)<<",\"position\":["<<r.world[12]<<','<<r.world[13]<<','<<r.world[14]<<"]}";}
}
