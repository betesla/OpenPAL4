# M02/1 cloud sea coverage

Purple Cloud Ridge's first outdoor section has two different background resources:

- `1_sky.dff` is the open-bottom sky shell. It has two opaque textures.
- `1_water.dff` is the textured cloud sea below the cliff, not gameplay water in this section. Its authored geometry and `1_water.uva` remain unchanged.

The Vulkan scene's ordinary clockwise culling removes the visible cloud-sea face from the upper cliff. The clear color is then visible below the already-drawn sky shell. Disabling culling just for the authored M02/1 water layer keeps its ordinary depth and material behavior, so nearer rocks still obscure the cloud sea. Non-Vulkan backends and all other layers keep their existing culling.

The original-asset mode of `pal4-vulkan-scene-lightmap-contract` runs hidden Vulkan framebuffer readback with the same camera and layer bindings before and after the rule:

```
pal4-vulkan-scene-lightmap-contract <atomic.vert.spv> <atomic.frag.spv> <original gamedata> <capture prefix>
```

It samples the confirmed canyon location in 4:3 and 20:9, at twelve headings and three downward pitches, plus a normal-view pixel-identity control. At 150° / −14°, both aspects changed from 803 uncovered black pixels to zero. The across-view sums went from 68,766 to 13 and 33,663 to 13, respectively, with no black region remaining. The fixture uses original assets but not an exact replay of the reported phone camera; Android and Switch visual testing are separate.
