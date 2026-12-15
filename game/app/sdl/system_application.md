# System application ownership

Construct after the live game services and application states exist. Pass the
actual Scene camera capture (800x600 RGBA); share `FrameManager()` with Combat.
The registered state holds the implementation until registry shutdown. Close
the System application before StopGame, after Combat has released the shared
manager. Closing restores the previous script System UI callback.

Script service 158 enters registered state 2, captures Scene, and dispatches
the requested page through `ChapterSystemFlow`. System Update advances the
shared frame timer once; Draw advances and renders the CEGUI session. On return
to Scene, the state releases its UI and hint timer owners before Combat can use
the manager. Fault cleanup only leaves state 2; Combat owns its own cleanup.
The flow performs its own partial-entry rollback and Scene pause accounting.

Magic reads original GameString records and uses the live sound and hint
providers. Stunt selection still requires its actual selection owner and fails
explicitly without it. Syntax validation alone does not establish live SDL,
script, graphics, audio, or saved-game behavior.

The shared build boundary is system_runtime.cmake / pal4_sdl_system_runtime.
It owns System application and SDL UI input services independently of Combat's
OpenAL spatial backend. combat_runtime.cmake links this target, while Switch
can link the same System owners without pretending its Combat bootstrap exists.

The Vulkan SDL route uses the shared `ChapterSystemStateOwner`. It owns the
state-2 registry entry, script 158, Scene pause and return. The platform supplies
the last completed 800x600 Scene capture for the RmlUi backdrop and routes
input to `RmlChapterSystemPresentation`. Its Role and Mission pages use the
original roster, mission records, permission entries and tutorial service.
The presentation rejects other script selectors before the state transition.
