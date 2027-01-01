// @pal4 stage=lighting reads=baseColor,lightmap,roughness,metallic,ao,emission writes=baseColor capability=lightmap required=false
// Approximate response using baked irradiance; no world-space normal in atomic-v1.
void modify(inout Surface s, Parameters p) {
    vec3 f0 = mix(vec3(0.04), s.baseColor, s.metallic);
    vec3 diffuse = (1.0 - f0) * (1.0 - s.metallic) * s.baseColor;
    float gloss = 1.0 - clamp(s.roughness, 0.0, 1.0);
    vec3 specular = f0 * gloss * gloss * vec3(0.65, 1.05, 1.4);
    s.baseColor = s.lightmap * (diffuse * s.ao + specular) + s.emission;
}
