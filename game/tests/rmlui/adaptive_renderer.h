#pragma once
#include <RmlUi/Core.h>

struct AdaptiveRenderer final : Rml::RenderInterface {
    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex>,Rml::Span<const int>) override{return 1;}
    void RenderGeometry(Rml::CompiledGeometryHandle,Rml::Vector2f,Rml::TextureHandle) override{}
    void ReleaseGeometry(Rml::CompiledGeometryHandle) override{}
    Rml::TextureHandle LoadTexture(Rml::Vector2i& size,const Rml::String&) override{size={1,1};return 1;}
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte>,Rml::Vector2i) override{return 1;}
    void ReleaseTexture(Rml::TextureHandle) override{}
    void EnableScissorRegion(bool) override{}
    void SetScissorRegion(Rml::Rectanglei) override{}
};
