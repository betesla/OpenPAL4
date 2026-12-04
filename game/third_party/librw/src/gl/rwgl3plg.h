namespace rw {
namespace gl3 {

void initMatFX(void);
ObjPipeline *makeMatFXPipeline(void);
void matfxRenderCB(Atomic *atomic, InstanceDataHeader *header);

void initSkin(void);
ObjPipeline *makeSkinPipeline(void);
void skinInstanceCB(Geometry *geo, InstanceDataHeader *header, bool32 reinstance);
void skinRenderCB(Atomic *atomic, InstanceDataHeader *header);
// Draw with the stock skin pipeline's directional lighting attenuated by
// the comparison map bound to tex3. Returns whether sampling was enabled.
struct SkinWetMaterial {
    float eye[3];
    float direction[3];
    float color[3];
    float amount;
    float skin;
    float ambient;
};
bool skinRenderDirectionalShadow(Atomic *atomic, InstanceDataHeader *header,
                                 const float *worldToClip, const float *sampling,
                                 const float *bias,const SkinWetMaterial *wet=nullptr);
extern const char *const directionalShadowFragment;
void uploadSkinMatrices(Atomic *atomic);


}
}
