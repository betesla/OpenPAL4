// Mirrors pipeline.cpp Push. Geometry uses the current target extent,
// while the composite reads the actual shading extent from its input.
layout(push_constant) uniform Frame {
    mat4 vp;
    vec4 eyeTime;
    vec4 material;
    vec4 flags;
    vec4 options; // x: v2 detail and bake, yz: sun XY, w: real-time bounce
} f;
