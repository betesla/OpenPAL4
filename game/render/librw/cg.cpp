#include <rw.h>
#include "render/librw/librw_cg.h"
#include "render/librw/librw_oldtv_pass.h"
#include "core/scene/scene_cg.h"
#include "core/resources/package.h"
#include "core/resources/game_path.h"
#include <algorithm>
#include <array>
#include <fstream>
#include <stdexcept>
#include <string>

namespace pal4::graphics {
namespace {
class Backend final:public portable::ISceneCgBackend {
    LibrwOldTvPass pass_;
    GLuint texture_{};
    int width_{},height_{};
    bool profile_{},program_{};
    void EnsureProgram(){
        if(!profile_)throw std::logic_error("OldTV shader source is not loaded");
        if(!program_){pass_.Initialize();program_=true;}
    }
public:
    bool SupportsOldTv()const override {
        const auto* version=reinterpret_cast<const char*>(glGetString(GL_VERSION));
        if(!version)return false;
        GLint major{},minor{};glGetIntegerv(GL_MAJOR_VERSION,&major);glGetIntegerv(GL_MINOR_VERSION,&minor);
        const bool es=std::string_view(version).find("OpenGL ES")!=std::string_view::npos;
        return es?major>=3:(major>3||(major==3&&minor>=3));
    }
    portable::SceneCgDimensions Dimensions()const override {
        std::array<GLint,4> viewport{};glGetIntegerv(GL_VIEWPORT,viewport.data());
        return {viewport[2],viewport[3]};
    }
    bool LoadOldTv(std::span<const std::uint8_t> bytes,std::uint32_t configuration)override {
        // This translation is for the original user-provided 519-byte effect.
        // Keep unsupported shader variants explicit; do not silently substitute
        // our program for arbitrary FX. SHA-256 and original bytecode are in the
        // OldTV comparison receipt; no original FX asset ships in this runtime.
        std::uint64_t fingerprint=14695981039346656037ull;
        for(auto byte:bytes)fingerprint=(fingerprint^byte)*1099511628211ull;
        if(configuration!=0x105u||bytes.size()!=519u||fingerprint!=0x71f719386e03242cull)
            throw std::runtime_error("unsupported original OldTV FX source profile");
        if(profile_)throw std::logic_error("OldTV backend load without release");
        profile_=true;
        try{EnsureProgram();}catch(...){Release();throw;}
        return true;
    }
    bool CaptureWorld()override {
        EnsureProgram();
        std::array<GLint,4> viewport{};glGetIntegerv(GL_VIEWPORT,viewport.data());
        if(viewport[2]<=0||viewport[3]<=0)return false;
        GLint active{},binding{},unpack{},read{},draw{},read_buffer{};
        glGetIntegerv(GL_ACTIVE_TEXTURE,&active);glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D,&binding);
        glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&unpack);
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);
        glBindFramebuffer(GL_READ_FRAMEBUFFER,static_cast<GLuint>(draw));
        glGetIntegerv(GL_READ_BUFFER,&read_buffer);
        glReadBuffer(draw?GL_COLOR_ATTACHMENT0:GL_BACK);
        if(!texture_)glGenTextures(1,&texture_);
        glBindTexture(GL_TEXTURE_2D,texture_);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
        if(width_!=viewport[2]||height_!=viewport[3]){
            width_=viewport[2];height_=viewport[3];
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,width_,height_,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        }
        glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,viewport[0],viewport[1],width_,height_);
        glReadBuffer(static_cast<GLenum>(read_buffer));
        glBindFramebuffer(GL_READ_FRAMEBUFFER,static_cast<GLuint>(read));
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER,static_cast<GLuint>(unpack));
        glBindTexture(GL_TEXTURE_2D,static_cast<GLuint>(binding));glActiveTexture(static_cast<GLenum>(active));
        return texture_&&glGetError()==GL_NO_ERROR;
    }
    bool DrawOldTv()override {
        if(!texture_)throw std::logic_error("OldTV world has not been captured");
        pass_.Draw(texture_);return glGetError()==GL_NO_ERROR;
    }
    void RetireGraphics(){
        pass_.Release();program_=false;
        if(texture_)glDeleteTextures(1,&texture_);
        texture_=0;width_=height_=0;
    }
    void Release()override {RetireGraphics();profile_=false;}
    void Abandon()override {AbandonGraphics();profile_=false;}
    void AbandonGraphics()noexcept {pass_.Abandon();program_=false;texture_=0;width_=height_=0;}
};

class ChapterCg final:public portable::IChapterCg {
    std::function<std::filesystem::path()> game_data_;
    Backend backend_;
    portable::SceneCg cg_;
    bool Read(std::string_view path,std::vector<std::uint8_t>& output){
        std::string normalized(path);std::replace(normalized.begin(),normalized.end(),'/','\\');
        auto lower=normalized;for(auto& c:lower)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');
        constexpr std::string_view prefix="gamedata\\2d\\";
        if(!lower.starts_with(prefix))throw std::invalid_argument("CG resource is outside original 2d.cpk");
        const auto root=game_data_();
        if(root.empty())throw std::logic_error("CG original game data root is not configured");
        std::ifstream stream(portable::ResolveOriginalPath(root/"2d.cpk"),std::ios::binary);
        if(!stream)throw std::runtime_error("cannot open original CG 2d.cpk");
        portable::PackageReader reader(stream);
        auto bytes=reader.ReadIfPresent(normalized.substr(prefix.size()),1024u*1024u);
        if(!bytes)return false;
        output=std::move(*bytes);return true;
    }
public:
    explicit ChapterCg(std::function<std::filesystem::path()> path):game_data_(std::move(path)),
        cg_([this](std::string_view name,std::vector<std::uint8_t>& out){return Read(name,out);},backend_){
        if(!game_data_)throw std::invalid_argument("CG resource root provider is not bound");
    }
    void Play(std::int32_t index)override {if(!cg_.Play(index))throw std::runtime_error("Scene CG: "+std::string(cg_.Diagnostic()));}
    void Stop()override {cg_.Stop();}
    void Render()override {if(!cg_.Render())throw std::runtime_error("Scene CG: "+std::string(cg_.Diagnostic()));}
    void Reset()override {cg_.Close();}
    void SuspendGraphics()override {backend_.RetireGraphics();}
    void AbandonGraphics()noexcept override {backend_.AbandonGraphics();}
    bool Active()const noexcept override {return cg_.Active();}
    std::string_view Diagnostic()const noexcept override {return cg_.Diagnostic();}
};
}
std::unique_ptr<portable::IChapterCg> CreateLibrwChapterCg(std::filesystem::path game_data){
    return CreateLibrwChapterCg([path=std::move(game_data)]{return path;});
}
std::unique_ptr<portable::IChapterCg> CreateLibrwChapterCg(std::function<std::filesystem::path()> game_data){
    return std::make_unique<ChapterCg>(std::move(game_data));
}
}
