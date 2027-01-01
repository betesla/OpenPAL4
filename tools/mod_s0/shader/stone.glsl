// A small stone tile: an 8x8 checker with darker mortar.
void addStone(inout Surface s, uvec2 p) {
    bool mortar = p.x % 8u == 0u || p.y % 8u == 0u;
    uint shade = ((p.x / 8u + p.y / 8u) % 2u) * 28u;
    s.color = mortar ? uvec3(65, 60, 56) : uvec3(156, 144, 128) + shade;
    s.roughness = mortar ? 224u : 180u;
}
