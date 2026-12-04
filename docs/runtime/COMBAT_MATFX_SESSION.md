# Combat MatFX Session

`CombatMatFxSession` adapts the shared `MatFxScriptBoot` contract to an owned
backend effect session. The backend must service the exact
`gamedata\MatFX\Shader\ltMap.fx` operation, retain a real effect or verified
platform-equivalent pipeline lease after temporary script cleanup, configure
the actual CombatCamera defaults, clear the real combat owner `+68`, and release
partial or successful effect state. `EffectReady()` cannot be a stub success
flag. `CombatMatFxColdRuntimeAdapter`
routes shared `CombatSystemSession::Initialize` through that owner and rejects
byte `owner+517 = 1` unless the MatFX session completed for the same owner.

The enforced call order is the audited original sequence:

1. Prepare script resources.
2. Execute `gamedata\MatFX\Shader\ltMap.fx` and verify a live effect.
3. Clean up the temporary script/package scope.
4. Configure CombatCamera through the backend.
5. Write zero to the actual combat owner `+68`.
6. Continue shared cold initialization through its final `+517` commit.

The PC provider is `NativeMatFxScriptSession` plus
`InitializeNativeCombatCold`; it uses `NativePkFileManagerRuntime`, a borrowed
D3D9 device and the public D3DX effect runtime. The portable GL3 renderer has a
`Pal4Pipeline` shader derived from `ltMap.fx`. `LibrwCombatMatFxServices`
acquires the same compiled pipeline used by scenes on the backend, binds
`CombatCameraProvider` to the named slot, and writes owner +68 through
`ObjectMemory`. The session retains the pipeline across temporary scope cleanup;
the backend caches it weakly and scene/session leases retain the graphics device.
Destroy the session and scene resources while their context is current. This is
a platform shader adaptation, not execution of the original effect script.

The focused contract test is `tests/combat_matfx_session_tests.cpp`. It checks
path, ordering, session lifetime, cleanup after a failed load, owner binding,
and rejection of a cold commit without a loaded effect. The offscreen
`tests/combat_camera_librw_integration.cpp` additionally exercises the concrete
service, owner write, pipeline lease lifetime and scene draw. CMake wiring and
device execution must be verified by the application integration.
