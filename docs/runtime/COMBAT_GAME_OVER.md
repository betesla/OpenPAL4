# Combat defeat transition

The Combat update requests state 7 when the original alternate-failure path
finishes with result zero. SDL retains that request until Combat dispatch and
the ending frame have returned. `ChapterApplicationStates` then transitions
through the registered state owner, performs Combat Leave, enters GameOver,
and retires the assigned Combat request. It does not produce a Scene result.

`pal4_chapter_application_states_contract` exercises this ordering with the
shared `ChapterGameOverState`, including its image callbacks, fade timer and
deferred Logo request. Its Logo state is a test fixture, not a platform owner.
Run the built executable after building that target.

Linux and Switch register the shared GameOver state and the `CombatOver.PNG`
resource owner, and dispatch its frames through the live renderer. The portable
application has no original PALIV_LOGO owner: the existing native implementation
depends on Windows/x86 resources. Both ports report that boundary after
GameOver Leave releases the image. An unbound state adapter makes that failure
explicit; it is not a working Logo implementation. The contract covers image
release when Logo entry fails. Actual Switch rendering and the full transition
remain unverified until exercised with the platform build and original assets.
