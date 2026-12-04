# DDS fallback and Android pixel differences

2026-11-09. The real Q01 shadow-world probe now records the actual current
context's renderer/version, librw DXT capability, complete extension list and
compressed-format list in `device-capabilities.json`. This is diagnostic data
below the portable rendering boundary; no platform API enters game interfaces.

## Verified storage difference

The current Android emulator uses SwiftShader ES3.0. Its actual context reports
`native_dxt_supported=false`, no S3TC/DXT extension and no BC1/2/3 compressed
format. This is real lack of support, not merely a missing combined-extension
name that can be fixed by enabling a capability flag. The SDL/D3D12 context
reports native DXT support.

Production `CreateTexture` tries original compressed blocks first, then authored
RGBA mips, then the existing RGBA upload path. Android therefore uses the
licensed bcdec fallback where the desktop can upload original blocks. Earlier
D3D9 texture evidence already shows that those CPU bytes are not exact original
GPU decode: only1/85 original Q01 textures is fully identical, maximum RGBA
channel deltas[1,5,1,7]. No change to the decoder or assets is made here.

An explicit desktop capability counterfactual disables DXT before loading the
same world/actors. Against Android, the shadow-disabled full-frame RGB mismatch
count falls from348,996 to186,378 pixels. This demonstrates a contribution from
the storage path; the remaining186,378 pixels show that it is not the sole
cause. The counterfactual is not a new production default or a passing image
gate. Source, original failures, pairs and absolute differences are preserved.

The GL_DITHER counterfactual changes zero bytes in all five Android frames and
the mask. Its temporary source change was reverted. The earlier highp sampler
experiment likewise changed no bytes. Neither is accepted as a runtime fix.

## Existing public decoder evaluation

The public rgbcx decoder was evaluated independently, without modifying the
runtime or writing another private decoder. Source is pinned to upstream
`richgel999/bc7enc_rdo` commit`b9438627eef73a1157e84201b6fa6eb2ffd6d9f0`.
MIT/Unlicense text and source hashes are retained in the research artifacts;
no third-party source is added to the shipped tree.

Its four public BC1 approximation modes, through public `unpack_bc3`, produce
the following results on the same85 original BC3 textures and D3D9 HAL oracle:

| Public mode | Exact images | Maximum RGBA deltas |
| --- | ---: | --- |
|Ideal|0/85|42,47,42,7|
|NVidia|2/85|42,48,42,7|
|AMD|1/85|43,48,43,7|
|IdealRound4|1/85|42,47,42,7|

This API documents a BC3 limitation for blocks selecting the three-color BC1
mode. It is not adopted as a compatible replacement, and its vendor-labelled
mode is not assumed to match PAL4 from its name. No decoder output is fitted,
patched or substituted to make the test pass. This evaluation excludes this
specific public API/configuration; it does not prove all open-source decoders
or every possible supported-platform path are unsuitable.

## Evidence and next boundary

Evidence lives under
`H:/PAL4/artifacts/librw-original-targets-20261107/`:

- `shadow-world-gpu-20261109/android-device-capabilities.json`
- `shadow-world-gpu-20261109/sdl-forced-rgba` and `forced-rgba-vs-android`
- `shadow-world-gpu-20261109/rejected-no-dither-audit.json`
- `dds-fallback-research-20261109/upstream-source.json`, `probe.cpp`,
  `comparison.json` and complete decoded samples.

The new capability report is observational and leaves existing provider pixels
unchanged. No Android/Switch game package is built, no UI code is migrated and
the held original game is not advanced. Actual chapter activation still needs
its real resource/frame owners and original camera-pass timing; see
[shadow activation order](SHADOW_ACTIVATION_ORDER.md). Original same-frame
composition and Android strict pixel gates remain open. Do not "fix" them by
forcing unsupported compressed formats, replacing reference images or accepting
a weaker image comparison.
