// @pal4 stage=surface reads=baseColor,uv,ao writes=baseColor,ao capability=derivatives required=false
void modify(inout Surface s, Parameters p) {
    vec2 grain = s.uv * vec2(132.0, 68.0);
    float visible = 1.0 - smoothstep(0.4, 2.0, length(fwidth(grain)));
    float pattern = sin(grain.x) * cos(grain.y + sin(grain.x * 0.25));
    s.baseColor *= 1.0 + 0.26 * p.detail * visible * pattern;
    s.ao *= 1.0 - 0.07 * p.detail * visible * (1.0 - pattern);
}
