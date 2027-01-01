// @pass reads=bright writes=streak
vec4 effect(vec2 uv) {
    vec2 d = vec2(texel.x * 3.0, 0.0);
    return texture(source0, uv) * 0.4
        + (texture(source0, uv - d) + texture(source0, uv + d)) * 0.24
        + (texture(source0, uv - 2.0*d) + texture(source0, uv + 2.0*d)) * 0.06;
}
