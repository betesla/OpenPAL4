// @pal4 stage=grade reads=baseColor writes=baseColor capability=fragment required=true
void modify(inout Surface s, Parameters p) {
    vec3 graded = pow(max(s.baseColor, vec3(0.0)), vec3(0.84, 0.93, 1.12));
    s.baseColor = mix(s.baseColor, graded * vec3(1.08, 1.02, 0.89), p.grade);
}
