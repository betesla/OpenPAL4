#include "core/objects/object_collision.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <istream>
#include <stdexcept>
namespace pal4::portable {
namespace {
void Require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
std::uint32_t Word(std::istream& in){unsigned char b[4]{};Require(bool(in.read(reinterpret_cast<char*>(b),4)),"truncated object collision cache");return b[0]|(unsigned(b[1])<<8)|(unsigned(b[2])<<16)|(unsigned(b[3])<<24);}
void Finite(float value){Require(std::isfinite(value),"non-finite object collision cache");}
void Affine(const Matrix& m){for(auto v:m)Finite(v);Require(m[3]==0 && m[7]==0 && m[11]==0 && m[15]==1,"object collision transform must be affine");}
float TransformAxis(const Matrix& m,unsigned i,float x,float y,float z){
    const float value=m[i]*x+m[4+i]*y+m[8+i]*z+m[12+i];
    Finite(value);
    return value;
}
Point3 Transform(Point3 p,const Matrix& m){Point3 out{};for(unsigned i=0;i<3;++i)out[i]=TransformAxis(m,i,p[0],p[1],p[2]);return out;}
}
ObjectCollisionGeometry ReadObjectCollision(std::istream& input){
    Require(Word(input)==0x47433450 && Word(input)==1,"unsupported object collision cache");
    const auto count=Word(input);Require(count>0 && count<=8192,"invalid object collision Atomic count");ObjectCollisionGeometry result;result.atomics.resize(count);std::uint64_t total{};
    for(unsigned i=0;i<count;++i){auto& atomic=result.atomics[i];atomic.frame=Word(input);atomic.flags=Word(input);const auto triangles=Word(input);total+=triangles;
        Require(atomic.frame<8192 && total<=1000000,"object collision budget exceeded");atomic.triangles.resize(triangles);
        for(auto& triangle:atomic.triangles){for(auto& point:triangle.points)for(auto& value:point){value=std::bit_cast<float>(Word(input));Finite(value);}
            triangle.atomic=i;triangle.material=Word(input);triangle.triangle=Word(input);Require(triangle.material<65536 && triangle.triangle<1000000,"invalid object collision source index");}
    }
    Require(input.peek()==std::char_traits<char>::eof(),"trailing object collision cache bytes");return result;
}
void ValidateObjectCollision(const ObjectCollisionGeometry& geometry,const Actor& actor){
    Require(actor.render_bindings.has_value(),"object collision requires original Atomic bindings");
    Require(geometry.atomics.size()==actor.atomic_spheres.size() && geometry.atomics.size()==actor.render_bindings->atomics.size(),"object collision Atomic mapping mismatch");
    for(std::size_t i=0;i<geometry.atomics.size();++i){const auto& atomic=geometry.atomics[i];const auto& binding=actor.render_bindings->atomics[i];
        Require(atomic.frame<actor.frames.size() && atomic.frame==actor.atomic_spheres[i].frame && atomic.flags==binding.flags,"object collision source frame/flags mismatch");
        Require(binding.geometry<actor.render_bindings->geometry_materials.size(),"object collision geometry mapping is missing");
        for(const auto& triangle:atomic.triangles)Require(triangle.atomic==i && triangle.material<actor.render_bindings->geometry_materials[binding.geometry].size(),"object collision source material mapping mismatch");
    }
}
ObjectCollisionBounds LocalCollisionBounds(const ObjectCollisionAtomic& atomic){
    Require(!atomic.triangles.empty(),"missing collision bounds");
    auto lo=atomic.triangles.front().points[0],hi=lo;
    for(const auto& triangle:atomic.triangles)for(const auto& p:triangle.points)
        for(unsigned i=0;i<3;++i){lo[i]=std::min(lo[i],p[i]);hi[i]=std::max(hi[i],p[i]);}
    return {lo,hi};
}
ObjectCollisionBounds TransformCollisionBounds(ObjectCollisionBounds box,const Matrix& frame,const Matrix& model){
    // Bound the two transforms separately, with the same operation order as
    // the narrow phase. Negative scales and rotations may swap extrema.
    for(const auto* matrix:{&frame,&model}){
        Affine(*matrix);
        ObjectCollisionBounds world{};
        const auto& m=*matrix;
        for(unsigned i=0;i<3;++i){
            // An affine component is monotone in each coordinate. Select
            // its two extreme corners without reassociating the float sum.
            const unsigned x=(m[i]<0) != (box[0][0]>box[1][0]);
            const unsigned y=(m[4+i]<0) != (box[0][1]>box[1][1]);
            const unsigned z=(m[8+i]<0) != (box[0][2]>box[1][2]);
            world[0][i]=TransformAxis(m,i,box[x][0],box[y][1],box[z][2]);
            world[1][i]=TransformAxis(m,i,box[1-x][0],box[1-y][1],box[1-z][2]);
            // Equal zeros retain the first corner's sign in min/max.
            if(world[0][i]==0 || world[1][i]==0){
                for(unsigned k=0;k<8;++k){
                    const auto value=TransformAxis(m,i,box[k&1][0],box[(k>>1)&1][1],box[k>>2][2]);
                    if(value!=0)continue;
                    if(world[0][i]==0)world[0][i]=value;
                    if(world[1][i]==0)world[1][i]=value;
                    break;
                }
            }
        }
        box=world;
    }
    return box;
}
static void TransformPoseInto(const ObjectCollisionAtomic& atomic,const Matrix& frame,const Matrix& model,
                              std::vector<CollisionTriangle>& result){
    Affine(frame);Affine(model);
    Require(&result!=&atomic.triangles,"collision output aliases its source");
    result=atomic.triangles;
    for(auto& triangle:result)for(auto& p:triangle.points)p=Transform(Transform(p,frame),model);
}
std::vector<CollisionTriangle> TransformCollisionPose(const ObjectCollisionAtomic& atomic,const Matrix& frame,const Matrix& model){
    std::vector<CollisionTriangle> result;
    TransformPoseInto(atomic,frame,model,result);
    return result;
}
void TransformObjectCollisionInto(const ObjectCollisionAtomic& atomic,std::span<const Matrix> frames,const Matrix& model,
                                  std::vector<CollisionTriangle>& output){
    Require(atomic.frame<frames.size(),"object collision pose frame is missing");
    TransformPoseInto(atomic,frames[atomic.frame],model,output);
}
std::vector<CollisionTriangle> TransformObjectCollision(const ObjectCollisionAtomic& atomic,std::span<const Matrix> frames,const Matrix& model){
    Require(atomic.frame<frames.size(),"object collision pose frame is missing");
    return TransformCollisionPose(atomic,frames[atomic.frame],model);
}
}
