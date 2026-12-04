# SDL mixer boundary

`Audio` receives initial volume values, a trace sink, and callbacks for the
current sound and music owners. The SDL application assembles these bindings
from its ChapterHost; the host and its callbacks must outlive the mixer. Sound
ownership and generation are read dynamically so scene replacement cannot
complete or stop a sample belonging to a newer owner. Music completion retains
the generation captured at playback start.
