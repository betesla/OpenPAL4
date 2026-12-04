# Native scene inline state

The single-mesh Atomic material-state snapshot candidate is controlled by
`PAL4_NATIVE_SCENE_INLINE_STATE`. It defaults to `0`; define it as `1` for
an explicit A/B build. The candidate preserves the existing multi-mesh path.
Only an isolated GL3 object compilation has been checked. Original-resource
frame parity, submission order, allocation counts and Switch timing remain
unverified, so no performance improvement is claimed.
