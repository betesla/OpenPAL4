#pragma once
#include <GLES3/gl3.h>
#include "core/base/diagnostic_snapshots.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace pal4::android {
namespace vertex_probe {
inline void Require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct State {
    GLint program{},vao{},array{},feedback{},feedbackBuffer{},uniformBuffer{},skinSlot{-1},oldSkinBuffer{};GLboolean discard{};
    GLuint probe{},vertex{},fragment{},probeVao{},probeFeedback{},output{},syntheticSkin{},syntheticInput{};
    State(){glGetIntegerv(GL_CURRENT_PROGRAM,&program);glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&vao);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&array);glGetIntegerv(GL_TRANSFORM_FEEDBACK_BINDING,&feedback);
        glGetIntegerv(GL_TRANSFORM_FEEDBACK_BUFFER_BINDING,&feedbackBuffer);glGetIntegerv(GL_UNIFORM_BUFFER_BINDING,&uniformBuffer);discard=glIsEnabled(GL_RASTERIZER_DISCARD);}
    ~State(){glUseProgram(program);glBindVertexArray(vao);glBindBuffer(GL_ARRAY_BUFFER,array);
        glBindTransformFeedback(GL_TRANSFORM_FEEDBACK,feedback);glBindBuffer(GL_TRANSFORM_FEEDBACK_BUFFER,feedbackBuffer);
        // The actual librw Skin uploader binds its whole buffer with Base.
        if(skinSlot>=0)glBindBufferBase(GL_UNIFORM_BUFFER,skinSlot,oldSkinBuffer);
        glBindBuffer(GL_UNIFORM_BUFFER,uniformBuffer);
        if(discard)glEnable(GL_RASTERIZER_DISCARD);else glDisable(GL_RASTERIZER_DISCARD);
        if(output)glDeleteBuffers(1,&output);
        if(probeFeedback)glDeleteTransformFeedbacks(1,&probeFeedback);
        if(probeVao)glDeleteVertexArrays(1,&probeVao);
        if(syntheticSkin)glDeleteBuffers(1,&syntheticSkin);
        if(syntheticInput)glDeleteBuffers(1,&syntheticInput);
        if(probe)glDeleteProgram(probe);
        if(vertex)glDeleteShader(vertex);
        if(fragment)glDeleteShader(fragment);}
};
inline GLuint Compile(GLenum type,const std::string& source){
    const auto shader=glCreateShader(type);const char* text=source.c_str();glShaderSource(shader,1,&text,nullptr);glCompileShader(shader);
    GLint status{};glGetShaderiv(shader,GL_COMPILE_STATUS,&status);
    if(!status){char log[4096]{};glGetShaderInfoLog(shader,sizeof(log),nullptr,log);glDeleteShader(shader);throw std::runtime_error(log);}
    return shader;
}
}
// Clone the actual attached vertex source and expose only its computed
// SkinVertex through transform feedback. This does not replace the game shader
// or write any captured result back. The extra varying can change optimization,
// so this is explicitly an instrumented-source probe, not the original draw.
inline std::string ProbeSkinVertices(GLuint program,const std::string& original,bool legacy=false,bool synthetic=false){
    using namespace vertex_probe;
    try{
        GLboolean active{};glGetBooleanv(GL_TRANSFORM_FEEDBACK_ACTIVE,&active);Require(!active,"transform feedback is already active");
        std::string source=original;
        if(legacy){
            const std::string old="mat4 bone = mat4(transpose(u_boneRows[int(in_indices[i])]));\n\t\tSkinVertex += (bone * vec4(in_pos, 1.0)).xyz * in_weights[i];\n\t\tSkinNormal += (mat3(bone) * in_normal) * in_weights[i];";
            const std::string flat="int row = int(in_indices[i]) * 3;\n\t\tmat4 bone = mat4(\n\t\t\tvec4(u_boneRows[row].x, u_boneRows[row + 1].x, u_boneRows[row + 2].x, 0.0),\n\t\t\tvec4(u_boneRows[row].y, u_boneRows[row + 1].y, u_boneRows[row + 2].y, 0.0),\n\t\t\tvec4(u_boneRows[row].z, u_boneRows[row + 1].z, u_boneRows[row + 2].z, 0.0),\n\t\t\tvec4(u_boneRows[row].w, u_boneRows[row + 1].w, u_boneRows[row + 2].w, 1.0));\n\t\tSkinVertex += (bone * vec4(in_pos, 1.0)).xyz * in_weights[i];\n\t\tSkinNormal += (mat3(bone) * in_normal) * in_weights[i];";
            if(const auto at=source.find(flat);at!=source.npos)source.replace(at,flat.size(),old);
            else Require(source.find(old)!=source.npos,"actual skin expression differs from the reviewed regression");
            const std::string matrixDeclaration="mat3x4 u_boneRows[64];",flatDeclaration="vec4 u_boneRows[192];";
            if(const auto at=source.find(flatDeclaration);at!=source.npos)source.replace(at,flatDeclaration.size(),matrixDeclaration);
        }
        const std::string main="void\nmain(void)",position="vec4 Vertex = u_world * vec4(SkinVertex, 1.0);";
        auto offset=source.find(main);Require(offset!=source.npos,"actual skin main source differs");
        source.insert(offset,"out highp vec4 pal4_probe_skin;\n");
        offset=source.find(position);Require(offset!=source.npos,"actual skin position expression differs");
        source.insert(offset,"pal4_probe_skin = vec4(SkinVertex, 1.0);\n\t");
        State state;state.vertex=Compile(GL_VERTEX_SHADER,source);
        const char* version=source.starts_with("#version 310 es")?"#version 310 es\n":"#version 300 es\n";
        state.fragment=Compile(GL_FRAGMENT_SHADER,std::string(version)+"precision highp float;out vec4 c;void main(){c=vec4(0.0);}\n");
        state.probe=glCreateProgram();glAttachShader(state.probe,state.vertex);glAttachShader(state.probe,state.fragment);
        const char* varying="pal4_probe_skin";glTransformFeedbackVaryings(state.probe,1,&varying,GL_INTERLEAVED_ATTRIBS);glLinkProgram(state.probe);
        GLint linked{};glGetProgramiv(state.probe,GL_LINK_STATUS,&linked);
        if(!linked){char log[4096]{};glGetProgramInfoLog(state.probe,sizeof(log),nullptr,log);throw std::runtime_error(log);}
        const auto originalBlock=glGetUniformBlockIndex(program,"Skin"),probeBlock=glGetUniformBlockIndex(state.probe,"Skin");
        Require(originalBlock!=GL_INVALID_INDEX&&probeBlock!=GL_INVALID_INDEX,"instrumented UBO Skin block is absent");
        GLint slot{};glGetActiveUniformBlockiv(program,originalBlock,GL_UNIFORM_BLOCK_BINDING,&slot);glUniformBlockBinding(state.probe,probeBlock,slot);
        if(synthetic){
            state.skinSlot=slot;glGetIntegeri_v(GL_UNIFORM_BUFFER_BINDING,slot,&state.oldSkinBuffer);
            std::array<float,64*12> skin{};
            for(unsigned bone=0;bone<64;++bone)for(unsigned i=0;i<12;++i)skin[bone*12+i]=float(i+1+bone*16);
            glGenBuffers(1,&state.syntheticSkin);glBindBuffer(GL_UNIFORM_BUFFER,state.syntheticSkin);glBufferData(GL_UNIFORM_BUFFER,sizeof(skin),skin.data(),GL_STATIC_DRAW);glBindBufferBase(GL_UNIFORM_BUFFER,slot,state.syntheticSkin);
            std::array<float,64*11> input{};
            for(unsigned bone=0;bone<64;++bone){input[bone*11]=1;input[bone*11+1]=2;input[bone*11+2]=3;input[bone*11+3]=1;input[bone*11+7]=float(bone);}
            glGenBuffers(1,&state.syntheticInput);glBindBuffer(GL_ARRAY_BUFFER,state.syntheticInput);glBufferData(GL_ARRAY_BUFFER,sizeof(input),input.data(),GL_STATIC_DRAW);
        }
        glGenVertexArrays(1,&state.probeVao);
        unsigned count=16;
        struct Attribute{GLint target{},size{},type{},normalized{},stride{},buffer{};void* pointer{};};std::vector<Attribute> attributes;
        unsigned inputIndex{};for(const char* name:{"in_pos","in_weights","in_indices"}){
            const auto from=glGetAttribLocation(program,name),to=glGetAttribLocation(state.probe,name);Require(from>=0&&to>=0,"instrumented skin input is absent");
            if(synthetic){Attribute a;a.target=to;a.size=inputIndex==0?3:4;a.type=GL_FLOAT;a.stride=44;a.buffer=state.syntheticInput;a.pointer=reinterpret_cast<void*>(std::uintptr_t(inputIndex==0?0u:inputIndex==1?12u:28u));attributes.push_back(a);++inputIndex;count=64;continue;}
            Attribute a;a.target=to;glGetVertexAttribiv(from,GL_VERTEX_ATTRIB_ARRAY_SIZE,&a.size);glGetVertexAttribiv(from,GL_VERTEX_ATTRIB_ARRAY_TYPE,&a.type);
            glGetVertexAttribiv(from,GL_VERTEX_ATTRIB_ARRAY_NORMALIZED,&a.normalized);glGetVertexAttribiv(from,GL_VERTEX_ATTRIB_ARRAY_STRIDE,&a.stride);
            glGetVertexAttribiv(from,GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING,&a.buffer);glGetVertexAttribPointerv(from,GL_VERTEX_ATTRIB_ARRAY_POINTER,&a.pointer);
            Require(a.buffer&&a.stride>0&&(a.type==GL_FLOAT||a.type==GL_UNSIGNED_BYTE),"unsupported actual skin input");
            glBindBuffer(GL_ARRAY_BUFFER,a.buffer);GLint bytes{};glGetBufferParameteriv(GL_ARRAY_BUFFER,GL_BUFFER_SIZE,&bytes);
            const auto first=reinterpret_cast<std::uintptr_t>(a.pointer),element=std::size_t(a.size)*(a.type==GL_FLOAT?4u:1u);
            Require(bytes>0&&first+element<=unsigned(bytes),"truncated actual skin vertex buffer");
            count=std::min(count,static_cast<unsigned>((bytes-first-element)/a.stride+1));attributes.push_back(a);
        }
        Require(count>0,"no actual skin vertex");glBindVertexArray(state.probeVao);
        for(const auto& a:attributes){glBindBuffer(GL_ARRAY_BUFFER,a.buffer);glVertexAttribPointer(a.target,a.size,a.type,a.normalized,a.stride,a.pointer);glEnableVertexAttribArray(a.target);}
        glGenTransformFeedbacks(1,&state.probeFeedback);glBindTransformFeedback(GL_TRANSFORM_FEEDBACK,state.probeFeedback);
        glGenBuffers(1,&state.output);glBindBuffer(GL_TRANSFORM_FEEDBACK_BUFFER,state.output);glBufferData(GL_TRANSFORM_FEEDBACK_BUFFER,count*16,nullptr,GL_STREAM_READ);
        glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER,0,state.output);glUseProgram(state.probe);glEnable(GL_RASTERIZER_DISCARD);
        glBeginTransformFeedback(GL_POINTS);glDrawArrays(GL_POINTS,0,count);glEndTransformFeedback();
        std::vector<std::uint32_t> words(count*4);
        const auto* mapped=glMapBufferRange(GL_TRANSFORM_FEEDBACK_BUFFER,0,words.size()*4,GL_MAP_READ_BIT);Require(mapped,"instrumented transform feedback read failed");
        std::memcpy(words.data(),mapped,words.size()*4);Require(glUnmapBuffer(GL_TRANSFORM_FEEDBACK_BUFFER)==GL_TRUE,"instrumented transform feedback contents lost");
        std::ostringstream out;out<<"{\"instrumented_source\":true,\"synthetic\":"<<(synthetic?"true":"false")<<",\"legacy_expression\":"<<(legacy?"true":"false")<<",\"vertices\":"<<count<<",\"words\":[";
        for(unsigned i=0;i<words.size();++i){if(i)out<<',';out<<words[i];}out<<"],\"gl_error\":"<<glGetError()<<'}';return out.str();
    }catch(const std::exception& error){return "{\"instrumented_source\":true,\"error\":"+portable::JsonText(error.what())+"}";}
}
}
