#include "core/resources/dff_collision.h"
#include <algorithm>
#include <fstream>
#include <iterator>
#include <map>
#include <stdexcept>
#include <string_view>
#include <vector>
#include <iostream>
#include <cstring>
using namespace pal4::portable;
std::vector<std::uint8_t> snapshot;template<class T>void W(T v){const auto* p=reinterpret_cast<const std::uint8_t*>(&v);snapshot.insert(snapshot.end(),p,p+sizeof(v));}
void V(const Point3& v){for(auto x:v)W(x);}
int main(int argc,char** argv)try{
 if(argc==3 && std::string_view(argv[1])=="--m06-gob"){
  std::ifstream in(argv[2],std::ios::binary);if(!in)throw std::runtime_error("M06/4 E.dff fixture unavailable");
  const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(in),{}};
  // Match the native camera's retained-source query, not the movement-only import.
  bool rejected=false;
  try{(void)ReadDffObjectCollision(bytes,true);}
  catch(const std::exception& error){
   if(std::string_view(error.what())!="skinned DFF collision unsupported")throw;
   rejected=true;
  }
  if(!rejected)throw std::runtime_error("M06/4 default multi-morph skin policy must reject");
  const auto geometry=ReadDffObjectCollision(bytes,true,ObjectMorphPolicy::base_target);
  constexpr unsigned expected[]={8,8,64,8,8,8,8,8,4,4,4,8,912};
  if(geometry.atomics.size()!=std::size(expected))throw std::runtime_error("M06/4 Atomic count");
  for(std::size_t i=0;i<geometry.atomics.size();++i){
   const auto& a=geometry.atomics[i];
   if(a.triangles.size()!=expected[i] || !a.source || !a.source->geometry ||
      a.source->stream_atomic!=std::size(expected)-1-i || a.source->geometry->morph_target_count!=101 ||
      a.source->geometry->triangles.size()!=expected[i])
    throw std::runtime_error("M06/4 flower collision metadata");
  }
  // Stream Atomic 12, vertex 0 differs in target 1 (51.05508,141.22046,-50.02296).
  const auto& vertices=geometry.atomics.front().source->geometry->local_vertices;
  if(vertices.size()!=16 || vertices.front()!=Point3{50.964954f,141.16675f,-49.890293f})
   throw std::runtime_error("M06/4 flower query did not retain target 0");
  std::cout<<"M06/4 flower base-target collision: 13 atomics, 1052 triangles, 101 morph targets, default rejection preserved\n";return 0;
 }
 if(argc==3 && std::string_view(argv[1])=="--q04c-gob"){
  std::ifstream in(argv[2],std::ios::binary);if(!in)throw std::runtime_error("Q04C G.dff fixture unavailable");
  const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(in),{}};
  bool rejected=false;try{(void)ReadDffObjectCollision(bytes);}catch(const std::exception&){rejected=true;}
  if(!rejected)throw std::runtime_error("default multi-morph skin policy must reject");
  const auto geometry=ReadDffObjectCollision(bytes,true,ObjectMorphPolicy::base_target);
  if(geometry.atomics.size()!=3)throw std::runtime_error("Q04C Atomic count");
  const unsigned expected[]={122,268,44};
  for(unsigned i=0;i<3;++i){const auto& a=geometry.atomics[i];
   if(a.triangles.size()!=expected[i] || !a.source || !a.source->geometry || a.source->geometry->morph_target_count!=201)
    throw std::runtime_error("Q04C base-target collision metadata");
  }
  std::cout<<"Q04C GOB base-target collision: 3 atomics, 434 triangles, default rejection preserved\n";return 0;
 }
 if(argc!=3)return 2;
 std::vector<CollisionTriangle> triangles;
 {std::ifstream in(argv[1],std::ios::binary);std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(in),{}};triangles=ReadDffCollision(bytes);}
 std::map<unsigned,std::shared_ptr<const CollisionAtomicSource>,std::greater<unsigned>> sources;
 for(const auto& t:triangles){if(!t.source)throw std::runtime_error("missing original collision source");sources.emplace(t.source->stream_atomic,t.source);}
 W(unsigned(sources.size()));
 for(const auto& [id,source]:sources){(void)id;const auto& g=*source->geometry;W(source->flags);W(unsigned(g.local_vertices.size()));W(unsigned(g.triangles.size()));W(g.flags&0xffffu);W(g.morph_target_count);for(float x:g.local_sphere)W(x);for(float x:source->local_to_world)W(x);for(const auto& v:g.local_vertices)V(v);for(const auto& t:g.triangles){for(auto x:t.vertices)W(x);W(t.material);}W(unsigned(g.tree.has_value()));if(g.tree){const auto& t=*g.tree;V(t.minimum);V(t.maximum);W(unsigned(t.entry_count));W(unsigned(t.splits.size()));W(unsigned(t.entry_map.size()));for(const auto& split:t.splits)for(const auto& sec:{split.left,split.right}){W(sec.type);W(sec.contents);W(sec.index);W(sec.value);}for(auto v:t.entry_map)W(v);}}
 std::ifstream expected_file(argv[2],std::ios::binary);
 std::vector<std::uint8_t> expected{std::istreambuf_iterator<char>(expected_file),{}};
 if(expected.empty() || snapshot!=expected)throw std::runtime_error("original DFF source differs from SDK snapshot");
 std::cout<<"original DFF source atomics="<<sources.size()<<" triangles="<<triangles.size()<<" snapshot_bytes="<<snapshot.size()<<" bitwise_equal=1\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
