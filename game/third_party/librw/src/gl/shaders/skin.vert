#ifdef SKIN_UBO
layout(std140) uniform Skin {
	// Three affine rows per bone. Explicit vectors also avoid non-square
	// UBO matrix reads losing columns on SwiftShader 4.0.0.1.
	vec4 u_boneRows[192];
};
#else
uniform mat4 u_boneMatrices[64];
#endif
uniform vec4 u_skinUV[2];

VSIN(ATTRIB_POS)	vec3 in_pos;

VSOUT vec4 v_color;
VSOUT vec2 v_tex0;
VSOUT float v_fog;
#ifdef SKIN_DIRECTIONAL_SHADOW
uniform mat4 p4_shadow_clip;
VSOUT vec4 v_shadowClip;
VSOUT vec3 v_shadowKey;
VSOUT float v_shadowIncident;
VSOUT vec3 v_wetWorld;
VSOUT vec3 v_wetNormal;
#endif

void
main(void)
{
	vec3 SkinVertex = vec3(0.0, 0.0, 0.0);
	vec3 SkinNormal = vec3(0.0, 0.0, 0.0);
	for(int i = 0; i < 4; i++){
#ifdef SKIN_UBO
		int row = int(in_indices[i]) * 3;
		mat4 bone = mat4(
			vec4(u_boneRows[row].x, u_boneRows[row + 1].x, u_boneRows[row + 2].x, 0.0),
			vec4(u_boneRows[row].y, u_boneRows[row + 1].y, u_boneRows[row + 2].y, 0.0),
			vec4(u_boneRows[row].z, u_boneRows[row + 1].z, u_boneRows[row + 2].z, 0.0),
			vec4(u_boneRows[row].w, u_boneRows[row + 1].w, u_boneRows[row + 2].w, 1.0));
		SkinVertex += (bone * vec4(in_pos, 1.0)).xyz * in_weights[i];
		SkinNormal += (mat3(bone) * in_normal) * in_weights[i];
#else
		SkinVertex += (u_boneMatrices[int(in_indices[i])] * vec4(in_pos, 1.0)).xyz * in_weights[i];
		SkinNormal += (mat3(u_boneMatrices[int(in_indices[i])]) * in_normal) * in_weights[i];
#endif
	}

	vec4 Vertex = u_world * vec4(SkinVertex, 1.0);
	gl_Position = u_proj * u_view * Vertex;
	vec3 Normal = mat3(u_world) * SkinNormal;

	v_tex0 = in_tex0;
	if(u_skinUV[0].w != 0.0)
		v_tex0 = vec2(dot(u_skinUV[0].xyz, vec3(in_tex0, 1.0)),
		              dot(u_skinUV[1].xyz, vec3(in_tex0, 1.0)));

	v_color = in_color;
	v_color.rgb += u_ambLight.rgb*surfAmbient;
#ifdef SKIN_DIRECTIONAL_SHADOW
	vec3 ambientColor = clamp(v_color.rgb, 0.0, 1.0);
	v_shadowClip = p4_shadow_clip * Vertex;
	v_shadowIncident = dot(Normal, -u_lightDirection[0].xyz) / max(length(Normal), 0.00001);
	v_wetWorld = Vertex.xyz;
	v_wetNormal = Normal;
#endif
	v_color.rgb += DoDynamicLight(Vertex.xyz, Normal)*surfDiffuse;
	v_color = clamp(v_color, 0.0, 1.0);
#ifdef SKIN_DIRECTIONAL_SHADOW
	// Interpolate the visible key contribution after stock clamping.
	v_shadowKey = (v_color.rgb - ambientColor) * u_matColor.rgb;
#endif
	v_color *= u_matColor;

	v_fog = DoFog(gl_Position.z);
}
