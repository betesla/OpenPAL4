// @pass reads=scene writes=bright params=0.46,0.86,0,0
vec4 effect(vec2 uv) {
    vec3 c = texture(source0, uv).rgb;
    float luma = dot(c, vec3(0.2126, 0.7152, 0.0722));
    return vec4(c * smoothstep(params.x, params.y, luma), 1.0);
}
