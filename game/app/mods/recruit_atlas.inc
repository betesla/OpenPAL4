    Rml::CallbackTexture art;
    std::string atlasKey;
    Rml::Vector2i atlasSize{};
    void releaseArt(){art=Rml::CallbackTexture{};atlasKey.clear();}
    bool drawAtlas(const Surface& s,const Companion& c,const PartyCharacter& a){
        const auto& f=c.field;
        if(f.atlas.empty())return false;
        auto& manager=context.GetRenderManager();
        if(atlasKey!=f.atlas){
            releaseArt();atlasKey=f.atlas;
            try{
                auto member=portable::gameResources.open(f.atlas);
                if(!member)throw std::runtime_error("unmounted companion art");
                auto pixels=member.bytes(18u+(16u<<20));
                if(pixels.size()<18 || pixels[0] || pixels[1] || pixels[2]!=2 ||
                   pixels[16]!=32 || pixels[17]!=40)throw std::runtime_error("expected top-left BGRA");
                atlasSize={int(pixels[12]+256*pixels[13]),int(pixels[14]+256*pixels[15])};
                if(!atlasSize.x || !atlasSize.y || atlasSize.x>4096 || atlasSize.y>4096 ||
                   pixels.size()!=18u+std::size_t(atlasSize.x)*atlasSize.y*4)throw std::runtime_error("bad BGRA size");
                for(auto& r:f.crops)if(r[0]+r[2]>atlasSize.x || r[1]+r[3]>atlasSize.y)
                    throw std::runtime_error("crop outside companion art");
                pixels.erase(pixels.begin(),pixels.begin()+18);
                for(std::size_t n=0;n<pixels.size();n+=4){
                    std::swap(pixels[n],pixels[n+2]);
                    for(int k=0;k<3;++k)pixels[n+k]=std::uint8_t((pixels[n+k]*pixels[n+3]+127)/255);
                }
                art=manager.MakeCallbackTexture([pixels=std::move(pixels),size=atlasSize](const Rml::CallbackTextureInterface& t){
                    return t.GenerateTexture(pixels,size);
                });
            }catch(const std::exception& e){log<<"companion art unavailable "<<e.what()<<std::endl;}
        }
        if(!art)return false;
        manager.PrepareRender(context.GetDimensions());
        struct Reset{Rml::RenderManager& rm;~Reset(){rm.ResetState();}} reset{manager};
        const auto sprite=[&](int i,Box b){
            const auto d=s.rect(b);const auto& r=f.crops[i];
            Rml::Mesh mesh;
            Rml::MeshUtilities::GenerateQuad(mesh,{d[0],d[1]},{d[2]-d[0],d[3]-d[1]},Rml::ColourbPremultiplied{255,255,255,255},
                {float(r[0])/atlasSize.x,float(r[1])/atlasSize.y},
                {float(r[0]+r[2])/atlasSize.x,float(r[1]+r[3])/atlasSize.y});
            auto geometry=manager.MakeGeometry(std::move(mesh));geometry.Render({},art);
        };
        sprite(expanded?2:1,{603,129,192,28});
        if(!wardrobe && c.leading && a.hp>0)sprite(casting?4:3,skillIcon);
        if(expanded){
            sprite(0,{99,107,168,330});
            const auto meter=[&](float y,float fraction,Rml::ColourbPremultiplied colour){
                const auto r=s.rect({133,y,109*std::clamp(fraction,0.f,1.f),5});
                if(r[2]<=r[0])return;
                Rml::Mesh mesh;Rml::MeshUtilities::GenerateQuad(mesh,{r[0],r[1]},{r[2]-r[0],r[3]-r[1]},colour,{0,0},{1,1});
                auto geo=manager.MakeGeometry(std::move(mesh));geo.Render({});
            };
            meter(363,float(a.hp)/a.max_hp,Rml::ColourbPremultiplied{201,56,38,255});
            meter(389,float(c.rage)/100.f,Rml::ColourbPremultiplied{22,174,154,255});
            meter(415,float(a.mp)/std::max(1,a.max_mp),Rml::ColourbPremultiplied{44,107,213,255});
        }
        return true;
    }
