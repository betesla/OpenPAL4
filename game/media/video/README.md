# Video playback boundary

`MoviePlayer` is the narrow playback interface used by the SDL ChapterHost
media coordinator. It owns decoding, frame production and pause/speed state;
the coordinator owns archive selection, script completion and graphics handoff.
The selected build supplies exactly one factory: libmpv for desktop/Switch or
the Bink adapter in the Android port. Destruction retires the decoder before
the coordinator restores graphics or reopens scene audio.
