// @pal4 stage=surface reads=baseColor,roughness writes=baseColor,roughness after=shader/detail capability=fragment required=false
void modify(inout Surface s, Parameters p) {
    s.roughness = mix(s.roughness, 0.12, p.wetness);
    s.baseColor *= mix(vec3(1.0), vec3(0.49, 0.68, 0.88), p.wetness);
}
