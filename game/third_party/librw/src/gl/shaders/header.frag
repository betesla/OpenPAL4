#ifdef USE_UBOS
layout(std140) uniform State
{
	vec4 u_alphaRef;
	vec4  u_fogData;
	vec4  u_fogColor;
	vec4  u_fragmentFog;
	vec4  u_fogDepth;
};
#else
uniform vec4 u_alphaRef;

uniform vec4  u_fogData;
uniform vec4  u_fogColor;
uniform vec4  u_fragmentFog;
uniform vec4  u_fogDepth;
#endif

#define u_fogStart (u_fogData.x)
#define u_fogEnd (u_fogData.y)
#define u_fogRange (u_fogData.z)
#define u_fogDisable (u_fogData.w)

// Explicit fragment fog is opt-in. Enabled legacy fog retains its varying.
float FragmentFogFactor(float vertexFog)
{
	if(u_fogDisable > 0.5) return 1.0;
	if(u_fragmentFog.x < -0.5) return vertexFog;
	if(u_fragmentFog.x < 0.5) return u_fogDepth.w;
	// D3D9 table fog uses W distance for perspective, normalized Z for a
	// parallel projection. The API oracle tests both; clipping stays separate.
	float depth = u_fogDepth.z > 0.5 ? 1.0/gl_FragCoord.w : gl_FragCoord.z;
	if(u_fragmentFog.x < 1.5) return clamp(exp(-u_fragmentFog.w*depth),0.0,1.0);
	if(u_fragmentFog.x < 2.5){
		float d = u_fragmentFog.w*depth;
		return clamp(exp(-d*d),0.0,1.0);
	}
	return clamp((u_fragmentFog.z-depth)/(u_fragmentFog.z-u_fragmentFog.y),0.0,1.0);
}

vec3 ApplyFragmentFog(vec3 color, float vertexFog)
{
	// Disabled fog must not perform color arithmetic: mix(a,b,1) may compile
	// as a+(b-a), losing low bits when the remembered fog color changes.
	if(u_fogDisable > 0.5) return color;
	return mix(u_fogColor.rgb, color, FragmentFogFactor(vertexFog));
}

#ifndef GL2
out vec4 fragColor;
#endif

void DoAlphaTest(float a)
{
#ifndef NO_ALPHATEST
	if(a < u_alphaRef.x || a >= u_alphaRef.y ||
       (u_alphaRef.z > 0.5 && a == u_alphaRef.x))
		discard;
#endif
}
