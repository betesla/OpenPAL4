// @pass reads=scene,halo writes=display params=0.36,0.32,0.26,0
vec4 effect(vec2 uv) {
    vec4 scene = texture(source0, uv);
    vec3 glow = texture(source1, uv).rgb * params.rgb;
    return vec4(scene.rgb + (1.0 - scene.rgb) * glow, scene.a);
}
