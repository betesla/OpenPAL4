# Switch combat audio

The Switch build uses the pinned OpenAL Soft library for spatial rendering and
disables its platform playback and wave writer backends. Switch SDL permits
only one output device, already owned by SDL_mixer. Combat audio must therefore
use OpenAL Soft loopback rendering into that existing mixer output; opening a
second SDL playback device cannot work. OpenAL Soft retains a built-in null
backend, but it is excluded from automatic selection and is not an audio output.

The same constraint applies when a movie starts during a chapter. Muting
scene channels does not close the device. The Vulkan player uses the shared
FFmpeg movie adapter and a post-mix callback, not a second HOS output.
Test the transition from the tree house through the poem to Pal4B; playing
only the title movies does not exercise the existing scene mixer.

The portlibs OpenAL 1.21.1 archive is not used: it exposes the older
`AL_SOFTX_callback_buffer`, while the runtime requires the final
`AL_SOFT_callback_buffer` extension. `PAL4_OPENAL_ARCHIVE` can point to the
hash-pinned source archive for offline configuration; alternatively CMake's
`FETCHCONTENT_SOURCE_DIR_PAL4_OPENAL_SOFT` can select an existing source tree.

The combat bridge renders loopback samples into SDL_mixer's postmix callback,
sharing the existing output device with music. Hardware validation must cover
simultaneous music and spatial effects, device failure, and background/foreground
transitions; Switch playback has not yet been verified.

The 0.3.19 Switch build passed with the loopback definition on the actual
`pal4_chapter_combat_audio` target. OpenAL itself uses local-exec TLS on Switch,
including its `alc/context.cpp` thread-local context owner. The Generic
toolchain's static try-compile must not imply that host `libdl` or `libatomic`
exist; the final Switch link validates the selected dependencies.

Two HOST contracts passed: bounded S16 saturated mixing and callback lifetime;
and real OpenAL callback-buffer PCM playing alongside an SDL_mixer music
channel, with pause/resume, natural completion and postmix detach. These tests
use SDL dummy output and do not establish Switch hardware playback. Evidence:
`H:/PAL4/artifacts/pal4-switch-0.3.19-20261112/`.
