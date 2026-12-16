#include "core/effects/effect_billboard.h"
#include "core/effects/effect_playback.h"
#include "core/effects/effect_transform.h"
#include "core/scene/arena_source.h"
#include "core/resources/game_path.h"
#include "core/resources/package.h"
#include <bit>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <limits>
#ifdef PAL4_BILLBOARD_GPU
#ifdef PAL4_BILLBOARD_HOST
#include "../../../tools/portable/librw_host_probe/native_host_fixture.h"
#else
#include "render/librw/librw_backend.h"
#endif
#endif
using namespace pal4;using namespace pal4::portable;
namespace {
void Check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class F>void Reject(F f){bool rejected{};try{f();}catch(const std::exception&){rejected=true;}Check(rejected,"invalid billboard input accepted");}
struct Random final:ParticleRandom {unsigned value=1;unsigned Time()override{return 1;}void Seed(unsigned seed)override{value=seed;}int Next15()override{value=value*214013+2531011;return int((value>>16)&32767);}};
std::vector<std::uint8_t> Png(){const std::string h="89504e470d0a1a0a0000000d49484452000000010000000108060000001f15c4890000000d49444154789c63f8ffffff7f0009fb03fd2a86e38a0000000049454e44ae426082";std::vector<std::uint8_t> b;for(unsigned i=0;i<h.size();i+=2)b.push_back(static_cast<std::uint8_t>(std::stoul(h.substr(i,2),nullptr,16)));return b;}
BinaryXmlNode Fixture(bool axis=false){BinaryXmlNode n;n.name="BillBordObject";n.attributes={
 {"Attr_Class_Name",3,n.name},{"Attr_BillBord_Texture",3,std::string("test.png")},
 {"Attr_BillBord_Width",2,4.f},{"Attr_BillBord_Height",2,6.f},
 {"Attr_BillBord_AxisBillbord",1,std::int32_t(axis)},
 {"Attr_BillBord_Color_Red",1,std::int32_t(200)},{"Attr_BillBord_Color_Alpha",1,std::int32_t(255)}};return n;}
RenderCamera Camera(){RenderCamera c;c.eye={0,0,-20};return c;}
void Synthetic(){
 EffectTextures textures([](auto p)->std::optional<std::vector<std::uint8_t>>{if(p=="tex\\test.dds")return {};Check(p=="tex\\test.png","unexpected billboard texture lookup");return Png();});EffectObjectCounts counts;
 for(bool axis:{false,true}){
  auto early=Fixture(axis);
  early.attributes.push_back({"Attr_Render_Last",1,std::int32_t(0)});
  {EffectBillboard light(early,textures,counts);Check(!light.RenderLast(),"early billboard layer");}
  EffectBillboard b(Fixture(axis),textures,counts);Check(b.RenderLast(),"default billboard layer");Check(counts.cylinders==1&&!b.Visible()&&b.Mesh().vertices.size()==6,"billboard create/lifetime");
  Check(b.Color()==std::array<std::uint8_t,4>{200,255,255,254},"original billboard color clamp");
  b.Show(true);Reject([&]{b.Advance(0);}); // A camera-facing frame cannot silently use an identity camera.
  b.SetSceneCamera(Camera());b.Advance(0);for(float f:b.Transform())Check(std::isfinite(f),"nonfinite camera-facing transform");
  Check(b.TaskFacet(0x50000,"RotateTask")==0x5002c,"billboard rotate facet");b.SetRotation({30,8,9});Check(b.Rotation()==std::array<float,3>{30,0,0},"billboard rotation value");b.SetRotation({-30,0,0},true);Check(b.Rotation()==std::array<float,3>{0,0,0},"billboard relative rotation");
  b.SetScale({2,3,99});Check(b.Scale()==std::array<float,3>{2,3,0},"original billboard scale facet");
  b.SetScale({1,2,0},true);Check(b.Scale()==std::array<float,3>{3,5,0},"relative billboard scale");
  b.SetPosition({4,5,6});b.Advance(0);Check(b.Transform()[12]==4&&b.Transform()[13]==5&&b.Transform()[14]==6,"billboard actual transform position");
  auto parent=IdentityEffectMatrix();parent[12]=20;b.SetParentTransform(parent);b.Advance(0);Check(b.Transform()[12]==24,"billboard parent lost");
  const auto simulated=b.Transform();
  auto cut=Camera();cut.eye={5,7,10};
  const auto facing=b.DrawTransform(cut);
  Check(b.Transform()==simulated && b.DrawTransform(Camera())==simulated,"camera cut changed the simulated plane");
  b.SetSceneCamera(cut);b.Advance(0);
  Check(facing==b.Transform() && facing!=simulated,"billboard still faces the previous camera after a cut");
  b.SetTimedMode(true);b.Advance(.1);Check(b.Color()[3]<254,"billboard original timed fade");
  b.Show(false);const auto hidden=b.Color();b.Advance(.2);Check(!b.Visible()&&b.Color()==hidden,"hidden billboard still faded");
  b.Reset();Check(b.Scale()==std::array<float,3>{1,1,0}&&b.Color()[3]==254,"billboard cached reset");
  Reject([&]{b.SetScale({std::numeric_limits<float>::infinity(),0,0});});
 }
 Check(counts.cylinders==0,"billboard instance count leak");
 auto invalid=Fixture();
 invalid.attributes[2].value=std::numeric_limits<float>::infinity();Reject([&]{EffectBillboard b(invalid,textures,counts);});Check(counts.cylinders==0,"billboard failed-construction count leak");
}
void Original(const std::filesystem::path& data,const std::filesystem::path& out){
 Check(std::filesystem::create_directory(out),"fresh billboard output required");ArenaSource source(data);auto bytes=source.Read("arena/M01/1/GameObjs.gob");std::istringstream stream(std::string(reinterpret_cast<const char*>(bytes.data()),bytes.size()));
 std::optional<GobEffectParameters> selected;for(const auto& gob:ReadSceneGobs(stream))if(gob.name=="Jeffect001")selected=ReadGobEffectParameters(gob.config);Check(selected.has_value(),"Jeffect001 missing");
 std::ifstream archive(ResolveOriginalPath(data/"effect.cpk"),std::ios::binary);PackageReader package(archive);
 EffectMemberReader read=[&](auto p)->std::optional<std::vector<std::uint8_t>>{if(!package.Find(p))return {};return package.Read(p);};
 EffectDocuments documents(read);EffectTextures textures(read);auto document=documents.Load(selected->name);auto plan=ReadEffectPlan(*document);
 EffectObjectCounts counts;ParticleCounts particles;Random random;
 EffectPlayback preflight([&](std::string_view){return plan;},textures,random,particles,counts);
 const auto issue=preflight.SupportIssue(selected->name);
 Check(issue.empty(),"unexpected full H_081 preflight boundary");
 {std::ofstream report(out/"full-effect-boundary.json");report<<"{\"supported\":true,\"scope\":\"factory preflight only; isolated Billboard contract does not accept full H_081 playback\"}";}
#ifdef PAL4_BILLBOARD_GPU
 std::string error;
#ifdef PAL4_BILLBOARD_HOST
 pal4::graphics::test::Host native(true,30);auto backend=pal4::graphics::CreateLibrwHostBackend(pal4::graphics::test::Descriptor(native),error);
#else
 auto backend=pal4::graphics::CreateOffscreenLibrwBackend(error,{false});
#endif
 Check(bool(backend),error.c_str());auto& device=backend->device();Check(device.setCamera(Camera(),error),error.c_str());
#endif
 unsigned captured{};
 for(const auto& id:plan.object_ids){const auto& node=plan.templates.at(id);if(node.name!="BillBordObject")continue;
  EffectBillboard b(node,textures,counts);b.SetSceneCamera(Camera());b.Show(true);b.Advance(0);
  std::ofstream(out/("billboard-"+std::to_string(captured)+".json"))<<[&]{std::ostringstream s;b.WriteReport(s);return s.str();}();
  std::ofstream mesh(out/("billboard-"+std::to_string(captured)+".vertices"),std::ios::binary);for(const auto& v:b.Mesh().vertices){for(float f:v.position){const auto word=std::bit_cast<unsigned>(f);mesh.write(reinterpret_cast<const char*>(&word),4);}for(float f:v.uv0){const auto word=std::bit_cast<unsigned>(f);mesh.write(reinterpret_cast<const char*>(&word),4);}}
#ifdef PAL4_BILLBOARD_GPU
  auto renderer=backend->createEffect();renderer->Build(b.Mesh().textures);std::vector<std::uint8_t> shown,hidden;
  for(bool visible:{true,false}){b.Show(visible);Check(device.beginFrame({0,0,0,255},error),error.c_str());const auto triangles=renderer->Render(b.Mesh().vertices,b.Mesh().draws,b.Transform(),b.RenderState(),b.Appearance());Check(triangles==(visible?2u:0u),"billboard GPU visibility");Check(device.captureRgba(visible?shown:hidden,error),error.c_str());Check(device.endFrame(error)&&device.present(error),error.c_str());}
  unsigned changed{};for(unsigned p=0;p<shown.size();p+=4)if(shown[p]!=hidden[p]||shown[p+1]!=hidden[p+1]||shown[p+2]!=hidden[p+2])++changed;
  Check(changed>0,"original billboard produced no pixels");for(auto item:{std::pair{"shown",&shown},std::pair{"hidden",&hidden}}){std::ofstream file(out/("billboard-"+std::to_string(captured)+"-"+item.first+".rgba"),std::ios::binary);file.write(reinterpret_cast<const char*>(item.second->data()),item.second->size());}
  std::ofstream(out/("billboard-"+std::to_string(captured)+"-gpu.json"))<<"{\"changed_pixels\":"<<changed<<",\"scope\":\"isolated original H_081 billboard, not original-PC parity\"}";
#endif
  ++captured;
 }
 Check(captured>0&&counts.cylinders==0,"original billboard was not exercised or leaked");
 unsigned original_particles{};
 for(const auto& id:plan.object_ids){const auto& node=plan.templates.at(id);if(node.name!="RtkPrtStdAtomicObject")continue;
  EffectParticle p(node,textures,random,particles);p.Show(true);
  for(unsigned frame=0;frame<180;++frame)p.Advance(1.f/60);
  for(const auto& v:p.Snapshot()){for(float f:v.position)Check(std::isfinite(f),"H_081 particle position is nonfinite");for(float f:v.size)Check(std::isfinite(f),"H_081 particle size is nonfinite");}
  std::ofstream report(out/("particle-"+std::to_string(original_particles++)+".json"));p.WriteReport(report);
 }
 Check(original_particles>0&&particles.instances==0,"original H_081 particles were not exercised or leaked");
 std::cout<<"original Jeffect001="<<selected->name<<" isolated_billboards="<<captured<<" full_effect_issue="<<issue<<'\n';
}
}
int main(int argc,char** argv)try{Synthetic();if(argc==3)Original(argv[1],argv[2]);else Check(argc==1,"usage: billboard-tests [gamedata fresh-output]");std::cout<<"billboard shared config/frame/camera/mesh/lifetime passed\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
