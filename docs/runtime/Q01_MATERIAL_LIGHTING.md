# Q01 material lighting profile

The preview may set settings.classify = ClassifyQ01Material for the original q01/Q01 scene. The profile matches original diffuse names, excluding lightmap names. Other scenes and unmatched names retain the general classification.

The original decompressed Q01 BSP (SHA-256 4cd3f8b0c4fd597c17981472e33b656723f8c7d9e83387ee6e88d9868c13269c) has 139 material slots and 84 sectors with packed normals. Material names were read from the BSP and the referenced environment atomics of A.dff and Q01_{clip,clipNA,sky,water}.dff. The original DDS RGB and alpha channels were inspected together. The BSP's normal directions help distinguish the ground textures from steep rock and wall uses.

| Family | Evidence |
| --- | --- |
| Foliage | cao01, cao02, cao03 and cao03_1 are grass and flowers. t02 and t03 families, t04 and t05 show leaves, branches and vines. s_cs is a combined trunk and leaves card. Most of cao01 is transparent, and only about 3% reaches alpha 208, so the explicit entry matters. |
| Terrain | The s01 ground variants are moss, grass and cracked ground. Examples: 180/207 s01_1 triangles and 343/373 s01_2 triangles have average packed normal Y over 0.67. |
| Stone | s01, s01b, s01_lt1 and st are moss-covered rock images used extensively on steep surfaces; some also appear on sloped ground. |
| Wood | dibangsw, fz01, fz02 and qiangbinew show timber; shui1 and zengjia families show bark. |
| Unlit | The base profile treats the checked sky, mist and water overlays as unlit. The optional water profile identifies z1–z3 as the tall falls, zengjia3 as downstream water, pb03/pb04 as transparent water overlays, and bai_1 as canyon mist. The distant bai cloud remains outside the water profile. |

Mixed prop atlases such as wujian-1 and ambiguous BSP strips are deliberately left to the general material path. Classification does not alter source color, alpha, UV, filtering, or culling.

The optional `q01_foliage_tuning` profile uses the explicitly classified grass and leaves. It lowers two-sided direct light, calms vivid green, and gradually reduces foliage contrast as view depth increases. It softly suppresses very low opacity fringes on supported color shaders, leaving the opaque core of each painted leaf intact. The foliage pass uses the existing diffuse and alpha channels. The original and shadow depth paths retain their original material settings.

The optional rock projection reuses the source stone textures and detail normals from three world-space directions. Blend depends on geometric slope and how far the authored UVs stretch. The original UV continues to define alpha. The water profile preserves the existing geometry and blend ordering; RGB in the green portions of z2/z3 stays on the base path rather than flowing with the water painted next to it.

The cabin backdrop is painted terrain: BSP rays from the cabin fixture hit steep `s01_9` and `s01_10`, not the ordinary stone group. The preview applies slope-dependent projection and world-space shading relief to those two materials only. A separate color adjustment applies to the audited tree canopy textures and leaves grass and bark outside that adjustment.

Water spray is separate from the BSP and water DFF. The Q01 `GameObjs.gob` assigns `H_224` to ten waterfall and stream objects. The original `script/H_224.eft` in `effect.cpk` has three continuous particle emitters using the original spray and mist atlas. The inspection preview extends the visual culling radius to 3800 world units and can soften particle intersections using a scene depth copy. The ordinary game effect renderer keeps the original radius and appearance.

Original player 101 has 131 geometries with normals and no prelight color data. The 132 materials use ambient/specular/diffuse values of (1, 0, 1). Scanning the source normals found a maximum length of 1.1482; ambient 0.62 and key 0.32 leave headroom for the stock skin shader's RGB clamp on this asset. Other actors may differ, and pose-dependent lighting still needs a visual check.

The Q01 preview selects the original 101_1 skin material separately with ClassifyQ01ActorSkin. It uses ambient 0.82 and key 0.12 to soften the face while retaining the original skinned normals. Hair and clothing retain the regular actor settings. The profile does not change actor geometry or texture data.
