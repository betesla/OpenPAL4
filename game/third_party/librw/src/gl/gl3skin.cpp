#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>

#include "../rwbase.h"
#include "../rwerror.h"
#include "../rwplg.h"
#include "../rwrender.h"
#include "../rwengine.h"
#include "../rwpipeline.h"
#include "../rwobjects.h"
#include "../rwanim.h"
#include "../rwplugins.h"

#include "rwgl3.h"
#include "rwgl3shader.h"
#include "rwgl3plg.h"

#include "rwgl3impl.h"

namespace rw {
namespace gl3 {

#ifdef RW_OPENGL

static Shader *skinShader, *skinShader_noAT;
static Shader *skinShader_fullLight, *skinShader_fullLight_noAT;
struct SkinDirectionalShadowShader {
    Shader *shader;
    GLint clip, sampling, bias, wet, wetEye, wetDirection, wetColor;
    void create(const char **vs, const char **fs)
    {
        shader = Shader::create(vs, fs);
        if(!shader)return;
        clip = glGetUniformLocation(shader->program, "p4_shadow_clip");
        sampling = glGetUniformLocation(shader->program, "p4_shadow_sampling");
        bias = glGetUniformLocation(shader->program, "p4_shadow_bias");
        wet = glGetUniformLocation(shader->program, "p4_actor_wet");
        wetEye = glGetUniformLocation(shader->program, "p4_actor_eye");
        wetDirection = glGetUniformLocation(shader->program, "p4_actor_wet_direction");
        wetColor = glGetUniformLocation(shader->program, "p4_actor_wet_color");
    }
    void destroy()
    {
        if(shader)shader->destroy();
        shader = nil;
    }
};
static SkinDirectionalShadowShader skinShadow[2];
const char *const directionalShadowFragment =
#include "shaders/directional_shadow_fs.inc"
;
static int32 u_boneMatrices;
static int32 u_skinUV;
static bool skinUseBuffer;
static GLuint skinBuffer;
static int32 skinBlock;

// A DFF can retain more hierarchy nodes than the shader palette has slots.
// Compact only the used-bone index space; keep the source Skin/HAnim untouched.
struct SkinPalette {
    int count;
    uint8 source[64];
    uint8 slot[256];
};
static int
skinWeightCount(const Skin *skin, int vertex)
{
    // RwMatrixWeights is a zero-terminated prefix, bounded by the Skin's
    // declared maximum. PAL4's matched two-weight node ignores later words.
    // Keep the source Skin intact: inactive exporter tail data is not a weight.
    int count = 0;
    while(count < skin->numWeights && skin->weights[vertex*4 + count] != 0.0f)
        count++;
    return count;
}
static SkinPalette
skinPalette(const Skin *skin, int vertexCount)
{
    SkinPalette palette = {};
    memset(palette.slot, 0xFF, sizeof(palette.slot));
    palette.count = skin->numBones <= 64 ? skin->numBones : skin->numUsedBones;
    bool valid = palette.count > 0 && palette.count <= 64 && skin->numBones <= 256 &&
                 skin->numWeights > 0 && skin->numWeights <= 4;
    if(valid) for(int i = 0; i < palette.count; i++){
        const int bone = skin->numBones <= 64 ? i : skin->usedBones[i];
        if(bone >= skin->numBones || palette.slot[bone] != 0xFF){valid = false; break;}
        palette.source[i] = bone;
        palette.slot[bone] = i;
    }
    if(valid) for(int vertex = 0; vertex < vertexCount && valid; vertex++){
        const int count = skinWeightCount(skin, vertex);
        for(int influence = 0; influence < count; influence++){
            const int index = vertex*4 + influence;
            if(skin->indices[index] >= skin->numBones || palette.slot[skin->indices[index]] == 0xFF){
                valid = false; break;
            }
        }
    }
    if(!valid){
        fprintf(stderr, "GL3 skin: invalid or oversized used-bone palette (%d bones, %d used)\n",
                skin->numBones, skin->numUsedBones);
        abort();
    }
    return palette;
}

void
skinInstanceCB(Geometry *geo, InstanceDataHeader *header, bool32 reinstance)
{
	AttribDesc *attribs, *a;

	bool isPrelit = !!(geo->flags & Geometry::PRELIT);
	bool hasNormals = !!(geo->flags & Geometry::NORMALS);
	const SkinPalette palette = skinPalette(Skin::get(geo), geo->numVertices);

	if(!reinstance){
		AttribDesc tmpAttribs[14];
		uint32 stride;

		//
		// Create attribute descriptions
		//
		a = tmpAttribs;
		stride = 0;

		// Positions
		a->index = ATTRIB_POS;
		a->size = 3;
		a->type = GL_FLOAT;
		a->normalized = GL_FALSE;
		a->offset = stride;
		stride += 12;
		a++;

		// Normals
		// TODO: compress
		if(hasNormals){
			a->index = ATTRIB_NORMAL;
			a->size = 3;
			a->type = GL_FLOAT;
			a->normalized = GL_FALSE;
			a->offset = stride;
			stride += 12;
			a++;
		}

		// Prelighting
		if(isPrelit){
			a->index = ATTRIB_COLOR;
			a->size = 4;
			a->type = GL_UNSIGNED_BYTE;
			a->normalized = GL_TRUE;
			a->offset = stride;
			stride += 4;
			a++;
		}

		// Texture coordinates
		for(int32 n = 0; n < geo->numTexCoordSets; n++){
			a->index = ATTRIB_TEXCOORDS0+n;
			a->size = 2;
			a->type = GL_FLOAT;
			a->normalized = GL_FALSE;
			a->offset = stride;
			stride += 8;
			a++;
		}

		// Weights
		a->index = ATTRIB_WEIGHTS;
		a->size = 4;
		a->type = GL_FLOAT;
		a->normalized = GL_FALSE;
		a->offset = stride;
		stride += 16;
		a++;

		// Indices
		a->index = ATTRIB_INDICES;
		a->size = 4;
		a->type = GL_UNSIGNED_BYTE;
		a->normalized = GL_FALSE;
		a->offset = stride;
		stride += 4;
		a++;

		header->numAttribs = a - tmpAttribs;
		for(a = tmpAttribs; a != &tmpAttribs[header->numAttribs]; a++)
			a->stride = stride;
		header->attribDesc = rwNewT(AttribDesc, header->numAttribs, MEMDUR_EVENT | ID_GEOMETRY);
		memcpy(header->attribDesc, tmpAttribs,
		       header->numAttribs*sizeof(AttribDesc));

		//
		// Allocate vertex buffer
		//
		header->vertexBuffer = rwNewT(uint8, header->totalNumVertex*stride, MEMDUR_EVENT | ID_GEOMETRY);
		assert(header->vbo == 0);
		glGenBuffers(1, &header->vbo);
	}

	Skin *skin = Skin::get(geo);
	attribs = header->attribDesc;

	//
	// Fill vertex buffer
	//

	uint8 *verts = header->vertexBuffer;

	// Positions
	if(!reinstance || geo->lockedSinceInst&Geometry::LOCKVERTICES){
		for(a = attribs; a->index != ATTRIB_POS; a++)
			;
		instV3d(VERT_FLOAT3, verts + a->offset,
			geo->morphTargets[0].vertices,
			header->totalNumVertex, a->stride);
	}

	// Normals
	if(hasNormals && (!reinstance || geo->lockedSinceInst&Geometry::LOCKNORMALS)){
		for(a = attribs; a->index != ATTRIB_NORMAL; a++)
			;
		instV3d(VERT_FLOAT3, verts + a->offset,
			geo->morphTargets[0].normals,
			header->totalNumVertex, a->stride);
	}

	// Prelighting
	if(isPrelit && (!reinstance || geo->lockedSinceInst&Geometry::LOCKPRELIGHT)){
		for(a = attribs; a->index != ATTRIB_COLOR; a++)
			;
		instColor(VERT_RGBA, verts + a->offset,
			  geo->colors,
			  header->totalNumVertex, a->stride);
	}

	// Texture coordinates
	for(int32 n = 0; n < geo->numTexCoordSets; n++){
		if(!reinstance || geo->lockedSinceInst&(Geometry::LOCKTEXCOORDS<<n)){
			for(a = attribs; a->index != ATTRIB_TEXCOORDS0+n; a++)
				;
			instTexCoords(VERT_FLOAT2, verts + a->offset,
				geo->texCoords[n],
				header->totalNumVertex, a->stride);
		}
	}

	// Weights
	if(!reinstance){
		for(a = attribs; a->index != ATTRIB_WEIGHTS; a++)
			;
		for(uint32 vertex = 0; vertex < header->totalNumVertex; vertex++){
			float weights[4] = {};
			const int count = skinWeightCount(skin, vertex);
			memcpy(weights, skin->weights + vertex*4, count*sizeof(float));
			memcpy(verts + vertex*a->stride + a->offset, weights, sizeof(weights));
		}
	}

	// Indices
	if(!reinstance){
		for(a = attribs; a->index != ATTRIB_INDICES; a++)
			;
		for(uint32 vertex = 0; vertex < header->totalNumVertex; vertex++){
			const int count = skinWeightCount(skin, vertex);
			for(int influence = 0; influence < 4; influence++){
				const uint32 index = vertex*4 + influence;
				verts[vertex*a->stride + a->offset + influence] =
					influence >= count ? 0 : palette.slot[skin->indices[index]];
			}
		}
	}

#ifdef RW_GL_USE_VAOS
	glBindVertexArray(header->vao);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, header->ibo);
#endif
	glBindBuffer(GL_ARRAY_BUFFER, header->vbo);
	glBufferData(GL_ARRAY_BUFFER, header->totalNumVertex*attribs[0].stride,
	             header->vertexBuffer, GL_STATIC_DRAW);
#ifdef RW_GL_USE_VAOS
	setAttribPointers(header->attribDesc, header->numAttribs);
	glBindVertexArray(0);
#endif
}

void
skinUninstanceCB(Geometry *geo, InstanceDataHeader *header)
{
	assert(0 && "can't uninstance");
}

static float skinMatrices[64*16];
// Three affine rows per bone; copy components without changing their precision.
static float skinRows[64*12];

void
uploadSkinMatrices(Atomic *a)
{
	int i;
	Skin *skin = Skin::get(a->geometry);
	Matrix *m = (Matrix*)skinMatrices;
	HAnimHierarchy *hier = Skin::getHierarchy(a);
	const SkinPalette palette = skinPalette(skin, 0);
	for(i = 0; i < 64; i++) ((Matrix*)skinMatrices)[i].setIdentity();

	if(hier){
		Matrix *invMats = (Matrix*)skin->inverseMatrices;
		Matrix tmp;

		if(skin->numBones != hier->numNodes){
			fprintf(stderr, "GL3 skin: Skin/HAnim node count mismatch\n");
			abort();
		}
		if(hier->flags & HAnimHierarchy::LOCALSPACEMATRICES){
			for(i = 0; i < palette.count; i++){
				const int bone = palette.source[i];
				invMats[bone].flags = 0;
				Matrix::mult(m, &invMats[bone], &hier->matrices[bone]);
				m++;
			}
		}else{
			Matrix invAtmMat;
			Matrix::invert(&invAtmMat, a->getFrame()->getLTM());
			for(i = 0; i < palette.count; i++){
				const int bone = palette.source[i];
				invMats[bone].flags = 0;
				Matrix::mult(&tmp, &hier->matrices[bone], &invAtmMat);
				Matrix::mult(m, &invMats[bone], &tmp);
				m++;
			}
		}
	}else{
		for(i = 0; i < palette.count; i++){
			m->setIdentity();
			m++;
		}
	}
	if(skinUseBuffer){
		for(int bone = 0; bone < 64; bone++)
			for(int row = 0; row < 3; row++)
				for(int column = 0; column < 4; column++)
					skinRows[bone*12 + row*4 + column] = skinMatrices[bone*16 + column*4 + row];
		GLint previous;
		glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &previous);
		glBindBufferBase(GL_UNIFORM_BUFFER, skinBlock, skinBuffer);
		glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(skinRows), skinRows);
		glBindBuffer(GL_UNIFORM_BUFFER, previous);
	}else
		setUniform(u_boneMatrices, skinMatrices);
}

static bool
skinRender(Atomic *atomic, InstanceDataHeader *header, const float *worldToClip,
           const float *sampling, const float *bias,const SkinWetMaterial *wet)
{
	Material *m;
	bool uploadedShadow[2] = {};

	uint32 flags = atomic->geometry->flags;
	setWorldMatrix(atomic->getFrame()->getLTM());
	int32 vsBits = lightingCB(atomic);

	setupVertexInput(header);

	InstanceData *inst = header->inst;
	int32 n = header->numMeshes;

	uploadSkinMatrices(atomic);

	while(n--){
		m = inst->material;

		setMaterial(flags, m->color, m->surfaceProps);

		setTexture(0, m->texture);
		// Consume the public MatFX base matrix without rebaking vertex buffers.
		float uvRows[8] = { 1, 0, 0, 0, 0, 1, 0, 0 };
		MatFX *matfx = MatFX::get(m);
		Matrix *base = nil;
		if(matfx && matfx->type == MatFX::UVTRANSFORM)
			matfx->getUVTransformMatrices(&base, nil);
		if(base){
			uvRows[0] = base->right.x;
			uvRows[1] = base->up.x;
			uvRows[2] = base->pos.x;
			uvRows[4] = base->right.y;
			uvRows[5] = base->up.y;
			uvRows[6] = base->pos.y;
			// Identity keeps the preexisting exact shader path.
			uvRows[3] = uvRows[0] != 1 || uvRows[1] != 0 || uvRows[2] != 0 ||
			            uvRows[4] != 0 || uvRows[5] != 1 || uvRows[6] != 0;
		}
		setUniform(u_skinUV, uvRows);

		rw::SetRenderState(VERTEXALPHA, inst->vertexAlpha || m->color.alpha != 0xFF);

		const int alphaTest = getAlphaTest() ? 1 : 0;
		auto &shadow = skinShadow[alphaTest];
		if((worldToClip || wet) && shadow.shader && (vsBits & VSLIGHT_DIRECT) != 0){
			shadow.shader->use();
			if(!uploadedShadow[alphaTest]){
				if(worldToClip){
					glUniformMatrix4fv(shadow.clip, 1, GL_FALSE, worldToClip);
					glUniform4fv(shadow.sampling, 1, sampling);
					glUniform2fv(shadow.bias, 1, bias);
				}else{
					glUniform4f(shadow.sampling, 0.f, 0.f, 0.f, 0.f);
				}
				if(wet){
					glUniform3f(shadow.wet, wet->amount, wet->skin, wet->ambient);
					glUniform3fv(shadow.wetEye, 1, wet->eye);
					glUniform3fv(shadow.wetDirection, 1, wet->direction);
					glUniform3fv(shadow.wetColor, 1, wet->color);
				}else{
					glUniform3f(shadow.wet, 0.f, 0.f, 0.f);
				}
				uploadedShadow[alphaTest] = true;
			}
		}else if((vsBits & VSLIGHT_MASK) == 0){
			if(alphaTest)
				skinShader->use();
			else
				skinShader_noAT->use();
		}else{
			if(alphaTest)
				skinShader_fullLight->use();
			else
				skinShader_fullLight_noAT->use();
		}

		drawInst(header, inst);
		inst++;
	}
	teardownVertexInput(header);
	return worldToClip && (uploadedShadow[0] || uploadedShadow[1]);
}

void
skinRenderCB(Atomic *atomic, InstanceDataHeader *header)
{
	skinRender(atomic, header, nil, nil, nil, nil);
}

bool
skinRenderDirectionalShadow(Atomic *atomic, InstanceDataHeader *header,
                            const float *worldToClip, const float *sampling,
                            const float *bias,const SkinWetMaterial *wet)
{
	return skinRender(atomic, header, worldToClip, sampling, bias, wet);
}

static void*
skinOpen(void *o, int32, int32)
{
	skinGlobals.pipelines[PLATFORM_GL3] = makeSkinPipeline();
	// ES3 guarantees only 256 default vertex-uniform vectors. The 64 bones
	// already consume all of them, leaving no space for camera/material/light.
	// Keep the full palette in a 3 KiB affine-row std140 block. Old Android
	// emulator translators also count block members against the default limit.
	skinUseBuffer = gl3Caps.gles && gl3Caps.glversion >= 30;
	if(skinUseBuffer){
		skinBlock = registerBlock("Skin");
		GLint previous;
		glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &previous);
		glGenBuffers(1, &skinBuffer);
		glBindBuffer(GL_UNIFORM_BUFFER, skinBuffer);
		glBufferData(GL_UNIFORM_BUFFER, sizeof(skinRows), nil, GL_STREAM_DRAW);
		glBindBuffer(GL_UNIFORM_BUFFER, previous);
	}

#include "shaders/simple_fs_gl.inc"
#include "shaders/skin_gl.inc"
	const char *storage = skinUseBuffer ? "#define SKIN_UBO\n" : "";
	const char *vs[] = { shaderDecl, storage, header_vert_src, skin_vert_src, nil };
	const char *vs_fullLight[] = { shaderDecl, storage, "#define DIRECTIONALS\n#define POINTLIGHTS\n#define SPOTLIGHTS\n", header_vert_src, skin_vert_src, nil };
	const char *fs[] = { shaderDecl, header_frag_src, simple_frag_src, nil };
	const char *fs_noAT[] = { shaderDecl, "#define NO_ALPHATEST\n", header_frag_src, simple_frag_src, nil };

	skinShader = Shader::create(vs, fs);
	if(!skinShader && Shader::diagnosticCallback){
		char info[128];
		snprintf(info, sizeof(info), "gles=%d version=%d bone_uniform_block=%d", gl3Caps.gles, gl3Caps.glversion, int(skinUseBuffer));
		Shader::diagnosticCallback("skin", info);
	}
	assert(skinShader);
	skinShader_noAT = Shader::create(vs, fs_noAT);
	assert(skinShader_noAT);

	skinShader_fullLight = Shader::create(vs_fullLight, fs);
	assert(skinShader_fullLight);
	skinShader_fullLight_noAT = Shader::create(vs_fullLight, fs_noAT);
	assert(skinShader_fullLight_noAT);
	if(gl3Caps.glversion >= 30){
		const char *shadowFrag =
#include "shaders/skin_directional_shadow_fs.inc"
		;
		const char *shadowVs[] = { shaderDecl, storage, "#define DIRECTIONALS\n#define SKIN_DIRECTIONAL_SHADOW\n", header_vert_src, skin_vert_src, nil };
		const char *shadowFs[] = { shaderDecl, header_frag_src, directionalShadowFragment, shadowFrag, nil };
		const char *shadowFs_noAT[] = { shaderDecl, "#define NO_ALPHATEST\n", header_frag_src, directionalShadowFragment, shadowFrag, nil };
		skinShadow[0].create(shadowVs, shadowFs_noAT);
		skinShadow[1].create(shadowVs, shadowFs);
	}

	return o;
}

static void*
skinClose(void *o, int32, int32)
{
	if(skinBuffer && !isContextLost())glDeleteBuffers(1, &skinBuffer);
	skinBuffer = 0;
	skinUseBuffer = false;
	((ObjPipeline*)skinGlobals.pipelines[PLATFORM_GL3])->destroy();
	skinGlobals.pipelines[PLATFORM_GL3] = nil;

	skinShader->destroy();
	skinShader = nil;
	skinShader_noAT->destroy();
	skinShader_noAT = nil;
	skinShader_fullLight->destroy();
	skinShader_fullLight = nil;
	skinShader_fullLight_noAT->destroy();
	skinShader_fullLight_noAT = nil;
	for(auto &shadow : skinShadow)shadow.destroy();

	return o;
}

void
initSkin(void)
{
	u_boneMatrices = registerUniform("u_boneMatrices", UNIFORM_MAT4, 64);
	u_skinUV = registerUniform("u_skinUV", UNIFORM_VEC4, 2);

	Driver::registerPlugin(PLATFORM_GL3, 0, ID_SKIN,
	                       skinOpen, skinClose);
}

ObjPipeline*
makeSkinPipeline(void)
{
	ObjPipeline *pipe = ObjPipeline::create();
	pipe->instanceCB = skinInstanceCB;
	pipe->uninstanceCB = skinUninstanceCB;
	pipe->renderCB = skinRenderCB;
	pipe->pluginID = ID_SKIN;
	pipe->pluginData = 1;
	return pipe;
}

#else

void initSkin(void) { }

#endif

}
}

