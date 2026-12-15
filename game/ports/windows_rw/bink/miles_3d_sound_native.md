# Native Miles 3D sample ownership

`NativeMilesSound3dRuntime` owns a real Miles sample handle and its WAV bytes per
voice. It borrows the opened `NativeMilesDigitalDriver` and
`NativeMiles3dListener`; retire voices before closing either borrowed owner.
The host voice identifier is separate from the middleware sample pointer.

Game glue reuses `Audio3DSample` initialization, playback, position, volume,
status and cleanup. Original game functions `0x659060` and `0x65C320` were
classified before inspection and checked in live IDA. The latter uses the
public `AIL_WAV_info` and `AIL_set_3D_sample_file` APIs, rejects stereo,
negates the world Z coordinate and sets max/min distances without swapping
them. Jump landing uses loop count 1 and distances 600/300. Provider selection,
sample decoding, playback and spatial processing remain in the original Miles
DLL/provider through exported APIs; there is no 2D playback substitute.

`Inspect` reads sample status, loop count, raw Miles position, max/min distances
and volume back from the DLL. `Update` retires completed samples, and `Stop` and
`StopAll` release samples before their backing file bytes. File lookup accepts
a WAV basename or the original `gamedata\\PALSound\\` prefix under the supplied
game root. Untrusted traversal and invalid spatial arguments are rejected.

Validation: `pal4_miles_sound_native` Release Win32 library built successfully
on 2026-10-31 (`H:/PAL4/objs/m10-miles3d-library-build2.log`). Required readback
exports were checked in `I:/Games/original/mss32.dll`. The real-resource fixture
`tests/support/native_miles_3d_sound_probe.h` exercises mono WF036/WF025 playback,
Z conversion, distances, loop, volume, reposition, cancellation, missing-file
cleanup, repeated ownership and natural expiry. It must be called with the
real opened driver/listener and process audio muted; merely building the library
does not establish that the real-resource fixture passed.


Final application build8/resource5 passed the actual DLL probe, including both
PALSound and palSound directory spellings used by original call sites. The
prefix comparison follows Windows case-insensitive path semantics; WAV filename
validation and actual resource loading remain enforced. Pair68 real wine001 jump
reached landing sound and matched the settled numeric/pickup endpoint. Audio
waveform identity and all spatial-sound callers remain unverified.

Scene Sound integration (2026-11-02) adds Exists/IsPlaying/Suspend/Resume through
existing Audio3DSample methods. Update retains suspended voices. The real DLL
probe verifies loop suspend -> Update retains handle -> resume playback -> full
release; m14-sound-resource3 exits0/noSKIP, GUI12623/12623, muted459. Scene runtime
composition and remaining parity limits are in ../renderware/gob_sound_runtime_native.md
