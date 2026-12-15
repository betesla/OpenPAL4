#pragma once
#include <GLES3/gl3.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <sstream>
#include <vector>
#include "core/base/diagnostic_snapshots.h"
#include "skin_vertex_probe.h"

namespace pal4::android {
// Called after an actual skin draw, only for an explicitly requested frame.
// Read mapping preserves all buffer contents and restores generic bindings.
inline std::string CaptureSkinDraw(std::size_t atomic,bool captureShader=false){
    std::ostringstream out;GLint program{};glGetIntegerv(GL_CURRENT_PROGRAM,&program);
    out<<"{\"atomic\":"<<atomic<<",\"program\":"<<program<<",\"blocks\":[";
    bool first=true;
    for(const char* name:{"Skin","Object","Scene"}){
        const auto index=glGetUniformBlockIndex(program,name);if(index==GL_INVALID_INDEX)continue;
        GLint slot{},size{},buffer{},previous{};
        glGetActiveUniformBlockiv(program,index,GL_UNIFORM_BLOCK_BINDING,&slot);
        glGetActiveUniformBlockiv(program,index,GL_UNIFORM_BLOCK_DATA_SIZE,&size);
        glGetIntegeri_v(GL_UNIFORM_BUFFER_BINDING,slot,&buffer);glGetIntegerv(GL_UNIFORM_BUFFER_BINDING,&previous);
        if(!first)out<<',';
        first=false;
        out<<"{\"name\":\""<<name<<"\",\"binding\":"<<slot<<",\"buffer\":"<<buffer<<",\"bytes\":"<<size<<",\"words\":[";
        if(buffer&&size>0&&size<=65536&&size%4==0){
            glBindBuffer(GL_UNIFORM_BUFFER,buffer);
            if(const auto* data=static_cast<const std::uint8_t*>(glMapBufferRange(GL_UNIFORM_BUFFER,0,size,GL_MAP_READ_BIT))){
                for(int i=0;i<size/4;++i){std::uint32_t word{};std::memcpy(&word,data+i*4,4);if(i)out<<',';out<<word;}
                glUnmapBuffer(GL_UNIFORM_BUFFER);
            }
            glBindBuffer(GL_UNIFORM_BUFFER,previous);
        }
        out<<"]}";
    }
    out<<"],\"attributes\":[";first=true;
    for(const char* name:{"in_pos","in_weights","in_indices"}){
        const auto location=glGetAttribLocation(program,name);if(location<0)continue;
        GLint size{},type{},stride{},buffer{},previous{},normalized{},integer{},divisor{};void* pointer{};
        glGetVertexAttribiv(location,GL_VERTEX_ATTRIB_ARRAY_SIZE,&size);glGetVertexAttribiv(location,GL_VERTEX_ATTRIB_ARRAY_TYPE,&type);
        glGetVertexAttribiv(location,GL_VERTEX_ATTRIB_ARRAY_STRIDE,&stride);glGetVertexAttribiv(location,GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING,&buffer);
        glGetVertexAttribPointerv(location,GL_VERTEX_ATTRIB_ARRAY_POINTER,&pointer);glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&previous);
        glGetVertexAttribiv(location,GL_VERTEX_ATTRIB_ARRAY_NORMALIZED,&normalized);
        glGetVertexAttribiv(location,GL_VERTEX_ATTRIB_ARRAY_INTEGER,&integer);
        glGetVertexAttribiv(location,GL_VERTEX_ATTRIB_ARRAY_DIVISOR,&divisor);
        const auto offset=reinterpret_cast<std::uintptr_t>(pointer);if(!first)out<<',';first=false;
        out<<"{\"name\":\""<<name<<"\",\"location\":"<<location<<",\"normalized\":"<<normalized<<",\"integer\":"<<integer<<",\"divisor\":"<<divisor<<",\"buffer\":"<<buffer<<",\"offset\":"<<offset<<",\"size\":"<<size<<",\"type\":"<<type<<",\"stride\":"<<stride<<",\"vertex_bytes\":[";
        if(buffer&&size>0&&size<=4&&stride>0&&stride<4096&&offset<4096&&(type==GL_FLOAT||type==GL_UNSIGNED_BYTE)){
            glBindBuffer(GL_ARRAY_BUFFER,buffer);GLint bytes{};glGetBufferParameteriv(GL_ARRAY_BUFFER,GL_BUFFER_SIZE,&bytes);
            const auto element=unsigned(size)*(type==GL_FLOAT?4u:1u);
            if(bytes>0&&bytes<=64*1024*1024&&offset+element<=unsigned(bytes)){
                const auto length=static_cast<std::size_t>(bytes);
                if(const auto* data=static_cast<const std::uint8_t*>(glMapBufferRange(GL_ARRAY_BUFFER,0,length,GL_MAP_READ_BIT))){
                    bool comma=false;for(unsigned vertex=0;offset+vertex*stride+element<=length;++vertex){
                        if(comma)out<<',';
                        comma=true;out<<'[';
                        for(unsigned i=0;i<element;++i){if(i)out<<',';out<<unsigned(data[offset+vertex*stride+i]);}out<<']';}
                    glUnmapBuffer(GL_ARRAY_BUFFER);
                }
            }
            glBindBuffer(GL_ARRAY_BUFFER,previous);
        }
        out<<"]}";
    }
    out<<"],\"index_bytes\":[";
    GLint ibo{},iboSize{};glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING,&ibo);
    if(ibo){glGetBufferParameteriv(GL_ELEMENT_ARRAY_BUFFER,GL_BUFFER_SIZE,&iboSize);
        if(iboSize>0&&iboSize<=64*1024*1024){
            if(const auto* data=static_cast<const std::uint8_t*>(glMapBufferRange(GL_ELEMENT_ARRAY_BUFFER,0,iboSize,GL_MAP_READ_BIT))){
                for(int i=0;i<iboSize;++i){if(i)out<<',';out<<unsigned(data[i]);}glUnmapBuffer(GL_ELEMENT_ARRAY_BUFFER);
            }
        }
    }
    out<<"],\"uniforms\":[";first=true;
    for(const char* name:{"u_world","u_view","u_proj"}){
        const auto location=glGetUniformLocation(program,name);if(location<0)continue;
        float matrix[16]{};glGetUniformfv(program,location,matrix);
        if(!first)out<<',';
        first=false;out<<"{\"name\":\""<<name<<"\",\"words\":[";
        for(unsigned i=0;i<16;++i){std::uint32_t word{};std::memcpy(&word,matrix+i,4);if(i)out<<',';out<<word;}
        out<<"]}";
    }
    out<<']';
    if(captureShader){
        std::string vertexSource;
        GLint count{};glGetProgramiv(program,GL_ATTACHED_SHADERS,&count);
        std::vector<GLuint> shaders(static_cast<unsigned>(std::max(count,0)));glGetAttachedShaders(program,count,nullptr,shaders.data());
        out<<",\"shader_sources\":[";first=true;
        for(auto shader:shaders){GLint type{},length{};glGetShaderiv(shader,GL_SHADER_TYPE,&type);glGetShaderiv(shader,GL_SHADER_SOURCE_LENGTH,&length);
            if(length<=0||length>1024*1024)continue;
            std::string source(static_cast<unsigned>(length),'\0');GLsizei actual{};glGetShaderSource(shader,length,&actual,source.data());source.resize(actual);
            if(type==GL_VERTEX_SHADER)vertexSource=source;
            if(!first)out<<',';
            first=false;out<<"{\"type\":"<<type<<",\"source\":"<<portable::JsonText(source)<<'}';
        }
        out<<']';
        if(!vertexSource.empty()){
            out<<",\"vertex_probe\":"<<ProbeSkinVertices(program,vertexSource);
            out<<",\"vertex_probe_legacy\":"<<ProbeSkinVertices(program,vertexSource,true);
            out<<",\"integer_contract\":"<<ProbeSkinVertices(program,vertexSource,false,true);
            out<<",\"integer_contract_legacy\":"<<ProbeSkinVertices(program,vertexSource,true,true);
        }
    }
    out<<",\"gl_error\":"<<glGetError()<<'}';return out.str();
}
}
