// Wet the stone before lighting. WET_LEVEL comes from the running probe.
void applyRain(inout Surface s, uvec2 p) {
    uint water = (p.x * WET_LEVEL + p.y * 3u) % 129u;
    s.color = s.color * (255u - water / 2u) / 255u;
    s.roughness -= water;
}
