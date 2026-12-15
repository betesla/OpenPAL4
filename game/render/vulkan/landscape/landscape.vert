#version 450
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
#include "sun.glsl"
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 uv;
layout(location=3) in vec4 tint;
layout(location=4) in vec4 light;
layout(location=0) out vec3 world;
layout(location=1) out vec3 N;
layout(location=2) out vec2 st;
layout(location=3) out vec4 color;
layout(location=4) out vec2 visibility;
layout(location=5) out vec3 indirect;

void main(){
    if(f.flags.y>2.5 && f.flags.y!=6. && f.flags.y!=9.){
        st=vec2((gl_VertexIndex<<1)&2,gl_VertexIndex&2);
        gl_Position=vec4(st*2.-1.,0.,1.);
        if(f.flags.y>=3. && f.flags.y<=5.){
            vec4 point=inverse(f.vp)*vec4(gl_Position.xy,.5,1.);
            world=point.xyz/point.w-f.eyeTime.xyz;
            if(f.flags.y>4.5)world.z=-world.z;
        }
        return;
    }
    world=position;
    float t=f.eyeTime.w;
    int kind=int(f.material.x);
    if(kind==4){
        float wave=sin(.79*t+position.y*.97+position.x*.37)+.43*sin(1.94*t+position.z*1.67);
        // Sedge UV.y measures distance along the blade: the root stays
        // planted even when the tuft grows on a raised shelf.
        float bend=f.material.w==5.?uv.y*uv.y:smoothstep(.12,2.,position.z);
        world.xy+=vec2(.014,.006)*wave*bend;
    }else if(kind==6){
        world.z+=.006*sin(6.3*position.y+3.2*t+position.x)*sin(5.7*position.x-1.7*t);
    }else if(kind==7){
        world.x+=.021*sin(5.*position.z+4.*t+2.5*position.x);
    }else if(kind==9){
        // Move each spray bead as a unit as it descends.
        float phase=dot(floor(position.xy*4.),vec2(.304,.914));
        world.z+=.14*sin(4.3*t+phase);
        world.x+=.064*cos(3.8*t+phase);
    }
    N=normal;st=uv;color=tint;visibility=light.xy;
    indirect=vec3(0.);
    if(f.options.x>.5 && kind<6){
        visibility.y=tint.a;
        indirect=light.yzw*light.yzw;
    }
    if(f.flags.y==9.){
        gl_Position=vec4(2.*canopyUV(world.xy)-1.,.5-world.z/lightDepth,1.);
    }else if(f.flags.y==2.){
        vec3 lightPos=lightSpace(world);
        gl_Position=vec4(lightPos.xy*2.-1.,lightPos.z,1.);
    }else{
        vec3 p=world;
        if(f.flags.y==1.)p.z=-p.z;
        gl_Position=f.vp*vec4(p,1.);
    }
}
