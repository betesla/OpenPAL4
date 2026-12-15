# Vulkan combat graphics integration

The Vulkan backend now exposes the shared librw effect-camera host against its
actual camera and synchronizes camera changes to the Vulkan render device. The
`pal4-vulkan-effect-camera-contract` target exercises original `H_082` effect
ownership with a hidden SDL Vulkan window and GPU frame readback; it must be
built and run with the two Atomic shader paths and the original game-data path.
This contract does not establish that combat itself is playable.

`CreateVulkanCombatGraphicsServices` supplies the existing shared combat graphics
factory interface. Its MatFX service acquires a lease on the actual Vulkan
scene shader modules after checking the original 704-byte ltMap.fx from
MatFX.cpk. Readiness requires that real shader lease; failed initialization
closes the package and releases the lease. Camera setup and owner+68 writes
are permitted only while that lease is live. The original-resource Vulkan
session contract passed two initialization/teardown cycles including the actual
CombatCamera and owner write. A real cold-start encounter remains pending;
unsupported RW material types still fail.
The Vulkan player has not yet connected the CEGUI-dependent combat application
factory to its RmlUi controls, so the provider alone does not start combat.

`VulkanCombatScreenCatalog` binds the original cold catalog to an actual Vulkan
color/depth render target and clears it through an offscreen GPU pass. Its
`pal4-vulkan-combat-screen-contract` test checks the cleared pixels and catalog
retirement; its GPU contract has passed. The librw raster
objects carry catalog identities; the Vulkan target owns the actual attachments.
Main-frame-to-catalog capture has passed its GPU readback contract. Key 12
OldTV checks the original FX fingerprint, activates through the shared dispatcher,
captures and shades the current frame; its original-resource GPU contract passed.
The Combat frame owner has a candidate final-composite callback after world, UI,
console and debug, before readback and EndFrame. The SDL factory binds that
callback, and the Vulkan provider can lazily read OldTV from the original
2d.cpk. These frame/factory connections still require verification and a Vulkan
staged factory; all other screen effects remain unsupported. The lightmap MatFX path also needs a
Vulkan pipeline that reproduces its material and ownership semantics. Atomic
rasterization has two-texture sampling with independent UVs; its GPU contract
passed. BSP scene draws now bind original lightmap references, UV1 transforms,
brightness, saturation, and final alpha cutoff. Opaque and blended material
pipeline selection and the default lightmapped material color have passed GPU
pixel checks. M01 material parameters and vertical UV sampling pass GPU checks. Named culling
direction and original-source lifecycle passed their focused contracts. A new
M01 original-input oracle compared against the existing D3D9 original effect:
draw 44 matched every RGBA byte; draw 61 differed by one channel by one level
at a single pixel. Both used zero-triangle handling for invalid UVs. This is a
controlled two-draw comparison, not full-frame or battle parity.
Q04/CN06
BSP and Q01/N01 clipNA DFF resources submit successfully. Atomic shader modules
are retained across frames and retired with their raster owner; multi-frame GPU
regression passed. The session shader lease and two rollback retries passed;
original MatFX.cpk verification and shared-lease assertions require a fresh run.
Sky depth/write and fog modes have passed controlled GPU contracts, including
original M05/1 fog parameters. RW UVTRANSFORM static atomics passed a two-color GPU contract; isolated M05
scene regression remains pending. ENVMAP and other RW
MatFX types remain unsupported. Do not claim complete battle rendering from ltMap tests alone. RmlUi combat controls and the complete factory remain separate work.

A read-only original-resource audit found CombatWorld/M01 has 136 lightmapped
BSP draws and no fog or environment layers; CombatWorld/M05 has 66 lightmapped
BSP draws, no fog, and a 734-draw clipNA environment. This is not an audit of
other battle areas or all actor effects.

Vulkan dynamic geometry buffers are reused only after the previous GPU work is
idle, and every draw copies its current vertex and index bytes into its own
buffer slot. Unused retained buffers are trimmed to 128 MiB at frame start.
The controlled same-input 320x240 benchmark kept the same RGBA FNV: M05/1
median fell from 418.086 ms to 41.8097 ms with 2302 buffer reuses and zero
new buffer allocations; CombatWorld/M01 fell from 56.5292 ms to 16.2461 ms.
Animated UV and actual actor skin pose GPU contracts passed. These are isolated
render timings, not end-to-end game FPS or mainline acceptance.
