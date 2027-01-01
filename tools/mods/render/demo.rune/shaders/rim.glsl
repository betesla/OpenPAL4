// @pal4 stage=grade reads=baseColor,uv writes=baseColor before=shader/demo.rune/mark private=cue capability=fragment,derivatives required=false
// Same private helper name as the other module, deliberately different code.
float cue(vec2 uv) {
    vec2 d = abs(fract(uv * 3.0) - 0.5);
    float edge = max(min(d.x, d.y) - 0.065, max(d.x, d.y) - 0.34);
    return 1.0 - smoothstep(0.0, 0.09 + fwidth(edge), abs(edge));
}
void modify(inout Surface s, Parameters p) {
    s.baseColor += vec3(0.0, 0.40, 0.38) * cue(s.uv) * p.grade;
}
