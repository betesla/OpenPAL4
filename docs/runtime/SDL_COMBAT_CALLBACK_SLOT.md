# SDL Combat callback slot

`SdlCombatRenderCallbackSlot` is owned by the SDL application alongside its
actual window and Combat system. It is both the shared Start render callback
runtime and the pointer dispatch hook used by `ChapterCombatInput`. A Scene
owner can register its actual callback and must retain it until Combat has
restored the saved slot. If the Scene has no callback, the slot is empty and
dispatch returns the shared null-callback result 2.

Start writes the current slot to the actual Combat system's `+428` field and
installs the Combat callback. SDL pointer events flow through the same slot;
close removes the Combat callback and restores the saved Scene token or empty
slot. Callback changes and retirement during dispatch are rejected. The app
must route its SDL events to `ChapterCombatApplication::ObserveEvent`; Scene
input outside Combat must likewise dispatch its real ray through this owner.

An isolated O2 contract passed with a real SDL dummy-driver window and actual
CombatCamera: it checked Scene-to-Combat dispatch using SDL mouse motion,
saved callback identity, restoration, empty-slot restoration and mutation
guards. It does not establish normal application wiring, Scene input on a
physical device, or a complete playable battle.
