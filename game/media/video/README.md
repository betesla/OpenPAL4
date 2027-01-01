# Video playback boundary

`MoviePlayer` is the narrow playback interface used by the SDL ChapterHost
media coordinator. It owns decoding, frame production and pause/speed state;
the coordinator owns archive selection, script completion and graphics handoff.
The selected build supplies exactly one factory: libmpv for desktop/Switch or
the FFmpeg adapter in the mobile ports. Destruction retires the decoder before
the coordinator restores graphics or reopens scene audio.

Signed `media/movie/<stock>.bik` alternatives are stream members, not paths
to be opened by the codec. The desktop pins the verified mount before mpv
starts its worker and requests copy-back hardware decoding for MP4. Android
MOD builds try a dynamic API 28+ custom data source with system extractors,
MediaCodec and a YUV image reader. This is not a guarantee that the device
has a hardware HEVC decoder, supports that resolution, or can sustain 30 FPS.
The Android adapter can instead try FFmpeg **only** if the linked libraries
actually provide the MOV demuxer and HEVC/AAC decoders. Updating the optional
build script does not change a previously installed Bink-only archive.

The coordinator can retry an alternative before the first frame. Do not
replay already presented movie frames on a late failure. Pause, skip and
completion still belong to the original script operation. The original Bink
decoder, timeline and stream remain the default without a mounted override.
