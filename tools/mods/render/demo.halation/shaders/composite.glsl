// @pass reads=scene,halo writes=display params=0.6,0.17,0.08,0.2
vec4 effect(vec2 uv) {
    vec4 original = texture(source0, uv);
    float warmth = texture(source1, uv).r;
    vec2 p = (uv - 0.5) * vec2(extent.x / extent.y, 1.0);
    float falloff = 1.0 - params.w * smoothstep(0.12, 0.65, dot(p, p));
    vec3 tint = (1.0 - original.rgb) * params.rgb * warmth;
    return vec4((original.rgb + tint) * falloff, original.a);
}
