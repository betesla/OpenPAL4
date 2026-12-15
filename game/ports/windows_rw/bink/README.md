# Original Bink runtime

Music and2D owners now support configured per-category volume independently
of the digital driver's master/mute. NativeMilesMusicStream reuses shared
AudioStream::SetVolume, retains its level across opens and supplies it to fade
updates. NativeBackgroundMusicRuntime updates current/crossfade streams and
configures future streams before open. NativeMilesSound2dRuntime updates all
owned samples and new samples through the public Miles volume API. Actual
stream/sample volume queries support silent DLL verification. See
[SystemSetting audio](../ui/system_setting_audio_native.md) for UI composition
and remaining3D/local-gain/full-manager work.

`pal4_miles_sound_native` uses the installed `mss32.dll` sample exports for
scripted 2D WAV effects and MP3 dialogue. MP3 uses the public Miles ASI decoder;
see [dialogue voice playback](dialog_voice_playback_native.md). It retains decoded `PALSound` bytes for the
sample's lifetime, supports current and detached sound IDs through the reused
`ScriptSound2d` wrapper, and releases completed samples on frame updates.
The original-resource test plays and stops `WJ001.wav` with both ID paths.
PlayNamedSound also accepts native UI filenames such as WA22.wav without a
script string object or current-handle wait. Both entries share the sample
implementation and retained bytes. UI-only owners may omit the script-name
resolver; script requests then fail explicitly. The application owns HUD audio
across scene reloads, reaps it on frame updates and releases it before the Miles
driver. The muted original-resource test verifies WA22.wav, invalid filename/
mode rejection, current-handle isolation and sample release.

`pal4_bink_native` loads the original Win32 `binkw32.dll` from an explicit
installation path and calls its exported Bink API. `NativeBinkDecoder` owns one
movie handle, exposes frame metadata and BinkWait/DoFrame/CopyToBuffer/NextFrame,
and copies BGRA frames with the `0x80000003` flag used by PAL4's
`BinkVideo::RenderFrame` (IDA `0x65CB10`). The direct-file open flag `0x80000`
matches `BinkVideo::Open` (IDA `0x65C810`). No Bink codec is reimplemented.

`pal4_bink_package_native` adds `NativeBinkPackageSource`. It reads a BIK member
from the existing `NativePackageArchive`, writes a temporary file, opens it
through the DLL, and deletes the file after closing the decoder. The original
game uses a custom Bink I/O table for package members; that table is not yet
bound in the independent runtime. Extraction is a working compatibility bridge
and currently requires disk space for the full movie. If the system temporary
drive lacks room, the source stages the file beside the CPK and removes it on
close. The original Bink test covers this low-space fallback.
`NativeMilesMusicStream` applies the same disk-space check to the unpacked MP3
before selecting a temporary directory, so its short-lived stream file can
also use the game drive when system temp is nearly full.

The original-asset test opens `1A.bik` and `PAL4A.bik` from
`I:/Games/original/gamedata/VideoA.cpk`, decodes 40 frames of each, verifies
nonblack RGB output, advances the frame counter, and closes each movie. It does
not by itself verify Bink audio or production state12. The separate
`NativeScriptMoviePlayer` now owns the AngelScript wait and completion path;
NativeOpeningVideoState additionally binds actual state12 in the dedicated
original-resource Logo fixture (Esc and855-frame natural end). Persistent main
loop and actual Scene/movie/Scene remain open; see
../renderware/opening_video_state_native.md

The NativeScriptMoviePlayer original-asset test plays all 855 frames of `1A.bik` before resuming the
script. `NativeBinkFramePresenter` uploads decoded frames into
a RenderWare 8888 texture and reuses the existing screen rectangle renderer.
The original Bink RGB copy leaves the alpha byte unsuitable for alpha blending,
so the presenter fills alpha with 255. An Im2D GPU test confirms a black control
texture stays black and an original `1A.bik` frame yields nonblack camera pixels.
The WinMain integration test binds the movie callback and draws original
frames in the game window camera. Its Escape input path closes both opening
movies through the installed global CEGUI keyboard callback and resumes the
original NewGame bytecode. Escape is injected on release, and stopping retains
the opening wait's completion notification. Raw key-down no longer stops a
movie. The default bounded test
passes through NewGame and scene loading when its process temporary directory
has enough space; continuous window playback and later game states remain
unfinished.

```powershell
cmake -S game/ports/windows_rw/package -B cmake-out/package-win32 -A Win32
cmake --build cmake-out/package-win32 --config Release --target pal4_bink_native_original_tests
ctest --test-dir cmake-out/package-win32 -C Release -R '^pal4_bink_native_original$' --output-on-failure
```
