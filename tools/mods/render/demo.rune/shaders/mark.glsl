// @pal4 stage=grade reads=baseColor,uv writes=baseColor after=shader/grade private=cue capability=fragment,derivatives required=false
// The same cyan cross carries the clue on both quality tiers.
float cue(vec2 uv) {
    vec2 d = abs(fract(uv * 3.0) - 0.5);
    float edge = max(min(d.x, d.y) - 0.065, max(d.x, d.y) - 0.34);
    return 1.0 - smoothstep(-0.01, max(fwidth(edge), 0.01), edge);
}
void modify(inout Surface s, Parameters p) {
    s.baseColor = mix(s.baseColor, vec3(0.025, 1.0, 0.94), cue(s.uv) * (0.80 + 0.19 * p.grade));
}
// @fallback capability=fragment
float cue(vec2 uv) {
    vec2 d = abs(fract(uv * 3.0) - 0.5);
    return min(d.x, d.y) <= 0.065 && max(d.x, d.y) <= 0.34 ? 1.0 : 0.0;
}
void modify(inout Surface s, Parameters p) {
    s.baseColor = mix(s.baseColor, vec3(0.025, 1.0, 0.94), cue(s.uv) * (0.80 + 0.19 * p.grade));
}
