#include "core/effects/effect_strip.h"
#include "core/effects/effect_dynamic_strip.h"
#include "core/effects/effect_transform.h"
#include "core/effects/effect_playback.h"
#include "core/scene/arena_source.h"
#include "core/resources/package.h"
#include "core/resources/game_path.h"
#include <filesystem>
#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>
#include <bit>
#include <limits>
#ifdef PAL4_STRIP_GPU
#ifdef PAL4_STRIP_HOST
#include "../../../tools/portable/librw_host_probe/native_host_fixture.h"
#else
#include "render/librw/librw_backend.h"
#endif
#endif
using namespace pal4;using namespace pal4::portable;
namespace {
void Check(bool v,const char* why){if(!v)throw std::runtime_error(why);}
template<class F>void Reject(F f){bool rejected{};try{f();}catch(const std::exception&){rejected=true;}Check(rejected,"invalid strip accepted");}
std::vector<std::uint8_t> Png(){const std::string h="89504e470d0a1a0a0000000d49484452000000010000000108060000001f15c4890000000d49444154789c63f8ffffff7f0009fb03fd2a86e38a0000000049454e44ae426082";std::vector<std::uint8_t> b;for(unsigned i=0;i<h.size();i+=2)b.push_back(static_cast<std::uint8_t>(std::stoul(h.substr(i,2),nullptr,16)));return b;}
BinaryXmlNode Fixture(bool cylinder){BinaryXmlNode n;n.name="StripObject";n.attributes={
 {"Attr_Strip_Texture",3,std::string("test.png")},{"Attr_Strip_Wdith",2,8.f},{"Attr_Strip_Height",2,4.f},
 {"Attr_Strip_Cylinder_Creator",1,std::int32_t(cylinder)},{"Attr_Strip_Straight_Creator",1,std::int32_t(!cylinder)},
 {"Attr_Strip_Cylinder_Border_Numb",1,std::int32_t(4)},{"Attr_Strip_Cylinder_Loop_Numb",1,std::int32_t(1)},
 {"Attr_Strip_Scale_x",2,1.f},{"Attr_Strip_Scale_y",2,1.f},{"Attr_Strip_Scale_z",2,1.f},
 {"Attr_Strip_Vertex_Col_Red",1,std::int32_t(251)},{"Attr_Strip_Vertex_Col_Green",1,std::int32_t(120)},
 {"Attr_Strip_Vertex_Col_Blue",1,std::int32_t(7)},{"Attr_Strip_Vertex_Col_Alpha",1,std::int32_t(255)}};return n;}
void Synthetic(){
 EffectTextures textures([](auto p)->std::optional<std::vector<std::uint8_t>>{if(p=="tex\\test.dds")return {};Check(p=="tex\\test.png","texture path differs");return Png();});EffectObjectCounts counts;
 for(bool cylinder:{false,true}){
  EffectStrip strip(Fixture(cylinder),textures,counts);Check(counts.cylinders==1&&!strip.Visible(),"strip construction lifetime/visibility");
  Check(strip.Color()==std::array<std::uint8_t,4>{251,120,7,254},"original alpha clamp differs");
  Check(strip.Mesh().vertices.size()==(cylinder?18u:6u),"original mesh cardinality differs");
  strip.Reset();strip.Show(true);Check(strip.Visible(),"strip show failed");
  Check(strip.TaskFacet(0x1000u,"RotateTask")==0x101cu && strip.TaskFacet(0x1000u,"PositionTask")==0x1020u,"strip original transform facets differ");
  strip.SetPosition({4,0,0});strip.ApplyRevolution({0,0,0},{0,0,0,1,0,0});
  Check(std::abs(strip.Position()[0]-3.f)<.001f,"strip revolution center step");strip.SetPosition({0,0,0});
  {
   BinaryXmlNode rotate;rotate.attributes={{"Attr_Class_Name",3,std::string("RotateTask")},{"Attr_Task_Wait_Mode",1,std::int32_t(2)},{"Attr_Task_Expect_Time",2,1.f},{"Attr_Task_Rotate_Result",1,std::int32_t(1)},{"Attr_Task_Rotate_x",2,90.f}};
   BinaryXmlNode position;position.attributes={{"Attr_Class_Name",3,std::string("PositionTask")},{"Attr_Task_Wait_Mode",1,std::int32_t(2)},{"Attr_Task_Expect_Time",2,1.f},{"Attr_Task_Position_Result",1,std::int32_t(1)},{"Attr_Task_Position_x",2,10.f}};
   const auto before_rotation=strip.Rotation(),before_position=strip.Position();
   EffectTasks tasks({{rotate,&strip,false,nullptr,&strip,&strip},{position,&strip,false,nullptr,&strip,&strip}},[]{return 0;},true,[](float,float){return 0.;});
   for(unsigned frame=0;frame<30;++frame)tasks.Advance(1.f/60.f);
   Check(strip.Rotation()!=before_rotation && strip.Position()!=before_position,"strip transform tasks did not update real facets");
  }
  strip.Reset();strip.Show(true);
  strip.SetScale({2,3,4});Check(strip.Scale()==std::array<float,3>{2,3,4},"strip scale facet differs");
  strip.SetColor({20,30,40,255});Check(strip.Color()[3]==254,"strip runtime alpha clamp differs");
  strip.SetTimedMode(true);strip.Advance(.1);Check(strip.Color()[3]<254,"strip timed alpha did not advance");
  strip.Show(false);const auto hidden=strip.Color();strip.Advance(.1);Check(!strip.Visible()&&strip.Color()==hidden,"hidden strip updated playback");
  strip.Reset();Check(strip.Scale()==std::array<float,3>{1,1,1}&&strip.Color()==std::array<std::uint8_t,4>{251,120,7,254},"strip reset did not restore configuration");
  auto parent=IdentityEffectMatrix();parent[12]=20;strip.SetParentTransform(parent);Check(strip.Transform()[12]==20,"strip parent transform lost");
  Reject([&]{strip.SetPosition({0,std::numeric_limits<float>::infinity(),0});});
 }
 Check(counts.cylinders==0,"strip resources leaked");
 // The preflight must admit the same implemented class as the real factory.
 // Keep other H_081 classes rejected until their actual owners are connected.
 {
  auto node=Fixture(false);node.attributes.push_back({"Attr_Class_Name",3,std::string("StripObject")});
  EffectPlan plan;plan.camera_start=1;plan.object_ids={"strip"};plan.templates.emplace("strip",node);
  struct PreflightRandom final:ParticleRandom {
   unsigned Time()override{throw std::logic_error("preflight consumed time");}
   void Seed(unsigned)override{throw std::logic_error("preflight reseeded gameplay");}
   int Next15()override{throw std::logic_error("preflight consumed gameplay random");}
  } random;
  ParticleCounts particles;
  EffectPlayback playback([&](std::string_view){return plan;},textures,random,particles,counts);
  Check(playback.SupportIssue("STRIP").empty(),"preflight rejects implemented StripObject");
  for(const auto* task:{"PositionTask","RotateTask"}){BinaryXmlNode parameter;parameter.attributes.push_back({"Attr_Class_Name",3,std::string(task)});plan.task_ids={0};plan.task_parameters={parameter};Check(playback.SupportIssue("STRIP").empty(),"preflight rejects StripObject transform facet");}
  plan.task_ids.clear();plan.task_parameters.clear();
  plan.templates.at("strip").attributes.back().value=std::string("DynamicStripObject");
  Check(playback.SupportIssue("DYNAMIC").empty(),"preflight rejects DynamicStripObject");
  plan.templates.at("strip").name="DynamicStripObject";
  for(const auto* task:{"PositionTask","RotateTask","RevoluteTask"}){BinaryXmlNode parameter;parameter.attributes.push_back({"Attr_Class_Name",3,std::string(task)});plan.task_ids={0};plan.task_parameters={parameter};Check(playback.SupportIssue("DYNAMIC").empty(),"preflight rejects DynamicStrip task facet");}
 }
 {
  BinaryXmlNode node;node.name="DynamicStripObject";node.attributes={{"Attr_StripSystem_Texture",3,std::string("test.png")},{"Attr_StripSystem_Width",2,8.f},{"Attr_StripSystem_Life",2,2.f},{"Attr_StripSystem_Color_Alpha",1,std::int32_t(255)}};
  EffectDynamicStrip strip(node,textures,counts);strip.Reset();strip.Show(true);strip.Advance(.1);
  Check(strip.Visible() && strip.Mesh().vertices.empty(),"DynamicStrip first segment must not form a triangle");
  strip.SetPosition({0,4,0});strip.Advance(.1);const auto mesh=strip.Mesh();
  Check(mesh.vertices.size()==6u && mesh.draws.size()==1u && mesh.textures.size()==1u,"DynamicStrip moving segment geometry");
  Check(mesh.vertices[0].position[1]==4.f && mesh.vertices[1].position[1]==0.f,"DynamicStrip segment order");
  strip.ApplyRevolution({0,100,0},{0,0,0,0,8,3});Check(strip.Position()==std::array<float,3>{0,12,0},"DynamicStrip revolution moves toward original pivot");
  strip.SetTimedMode(true);strip.Advance(3.0);Check(strip.Mesh().vertices.empty(),"DynamicStrip segments did not expire");
  strip.Reset();strip.Show(false);Check(!strip.Visible(),"DynamicStrip hide");
 }
 Check(counts.cylinders==0,"DynamicStrip resources leaked");
 auto sequence=Fixture(false);sequence.attributes.push_back({"Attr_Strip_Straight_Sequence",2,1.f});sequence.attributes.push_back({"Attr_Strip_Straight_Seq_Width",2,.5f});sequence.attributes.push_back({"Attr_Strip_Straight_Seq_Height",2,.5f});sequence.attributes.push_back({"Attr_Strip_Straight_Seq_Fps",2,10.f});
 {EffectStrip strip(sequence,textures,counts);const auto uv=[&]{const auto& v=strip.Mesh().vertices[0];return std::array<float,2>{v.uv0[0],v.uv0[1]};};strip.Show(true);Check(uv()==std::array<float,2>{0,.5f},"initial sequence tile differs");strip.Advance(.11);Check(uv()==std::array<float,2>{.5f,.5f},"original sequence UV did not update actual mesh");strip.Reset();Check(uv()==std::array<float,2>{0,.5f},"sequence reset UV differs");}
 auto invalid=Fixture(true);
 for(auto& a:invalid.attributes)if(a.name=="Attr_Strip_Cylinder_Loop_Numb")a.value=std::int32_t(0);
 Reject([&]{EffectStrip strip(invalid,textures,counts);});Check(counts.cylinders==0,"failed strip construction leaked original instance count");
}
void Original(const std::filesystem::path& data,const std::filesystem::path& out){
 Check(std::filesystem::create_directory(out),"fresh strip evidence directory required");ArenaSource source(data);
 const auto bytes=source.Read("arena/M01/1/GameObjs.gob");std::istringstream input(std::string(reinterpret_cast<const char*>(bytes.data()),bytes.size()));const auto gobs=ReadSceneGobs(input);
 std::optional<GobEffectParameters> selected;for(const auto& gob:gobs)if(gob.name=="Jeffect001")selected=ReadGobEffectParameters(gob.config);Check(selected.has_value(),"original Jeffect001 config missing");
 std::ifstream archive(ResolveOriginalPath(data/"effect.cpk"),std::ios::binary);PackageReader package(archive);
 const EffectMemberReader read=[&](auto member)->std::optional<std::vector<std::uint8_t>>{if(!package.Find(member))return {};return package.Read(member);};
 EffectDocuments documents(read);EffectTextures textures(read);const auto document=documents.Load(selected->name);const auto plan=ReadEffectPlan(*document);
 {std::ofstream report(out/"document.json");WriteEffectDocumentReport(report,*document);}
 EffectObjectCounts counts;unsigned strips{};
#ifdef PAL4_STRIP_GPU
 std::string error;
#ifdef PAL4_STRIP_HOST
 pal4::graphics::test::Host native(true,30);auto backend=pal4::graphics::CreateLibrwHostBackend(pal4::graphics::test::Descriptor(native),error);
#else
 auto backend=pal4::graphics::CreateOffscreenLibrwBackend(error,{false});
#endif
 Check(bool(backend),error.c_str());auto& device=backend->device();RenderCamera camera;
 camera.eye={0,20,0};camera.up={0,0,1};camera.at={0,-1,0};Check(device.setCamera(camera,error),error.c_str());
#endif
 for(const auto& id:plan.object_ids){const auto& node=plan.templates.at(id);const auto* a=node.FindAttribute("Attr_Class_Name");if(!a||!std::holds_alternative<std::string>(a->value)||std::get<std::string>(a->value)!="StripObject")continue;
  EffectStrip strip(node,textures,counts);strip.Reset();strip.Show(true);for(unsigned i=0;i<60;++i)strip.Advance(.017);
#ifdef PAL4_STRIP_GPU
  auto gpu=backend->createEffect();gpu->Build(strip.Mesh().textures);std::vector<std::uint8_t> shown,hidden;
  for(bool visible:{true,false}){
   strip.Show(visible);Check(device.beginFrame({0,0,0,255},error),error.c_str());
   const auto triangles=gpu->Render(strip.Mesh().vertices,strip.Mesh().draws,strip.Transform(),strip.RenderState(),strip.Appearance());
   Check(triangles==(visible?strip.Mesh().vertices.size()/3:0),"strip GPU visibility submission differs");
   Check(device.captureRgba(visible?shown:hidden,error),error.c_str());Check(device.endFrame(error)&&device.present(error),error.c_str());
  }
  Check(shown.size()==800*600*4&&shown.size()==hidden.size(),"strip GPU readback dimensions differ");unsigned changed{};
  for(std::size_t i=0;i<shown.size();i+=4)changed+=shown[i]!=hidden[i]||shown[i+1]!=hidden[i+1]||shown[i+2]!=hidden[i+2];
  Check(changed>0,"original strip produced no GPU pixels");
  for(const auto& item:{std::pair{"shown",&shown},std::pair{"hidden",&hidden}}){std::ofstream image(out/("strip-"+std::to_string(strips)+"-"+item.first+".rgba"),std::ios::binary);image.write(reinterpret_cast<const char*>(item.second->data()),item.second->size());Check(bool(image),"strip GPU image write failed");}
  std::ofstream(out/("strip-"+std::to_string(strips)+"-gpu.json"))<<"{\"changed_rgb_pixels\":"<<changed<<",\"triangles\":"<<strip.Mesh().vertices.size()/3<<",\"scope\":\"isolated original H_081 strip; not complete Jeffect001 or original-PC frame equivalence\"}";
  strip.Show(true);
#endif
  std::ofstream report(out/("strip-"+std::to_string(strips)+".json"));strip.WriteReport(report);
  std::ofstream mesh(out/("strip-"+std::to_string(strips)+".vertices"),std::ios::binary);
  for(const auto& v:strip.Mesh().vertices){for(float f:v.position){const auto word=std::bit_cast<std::uint32_t>(f);mesh.write(reinterpret_cast<const char*>(&word),4);}for(float f:v.uv0){const auto word=std::bit_cast<std::uint32_t>(f);mesh.write(reinterpret_cast<const char*>(&word),4);}}
  Check(bool(report)&&bool(mesh),"strip evidence write failed");++strips;
 }
 Check(strips>0&&counts.cylinders==0,"original strip fixture did not exercise/release strip owners");std::cout<<"original Jeffect001="<<selected->name<<" strip_objects="<<strips<<'\n';
}
}
int main(int argc,char** argv)try{Synthetic();if(argc==3)Original(argv[1],argv[2]);else Check(argc==1,"usage: effect-strip-tests [original-gamedata fresh-output]");std::cout<<"strip configuration/mesh/task facets/UV/lifetime passed\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
