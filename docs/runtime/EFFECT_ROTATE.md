# Effect RotateTask and the embedded H_TH03 dependency

2026-11-10: recursive inspection of original HW_TH03.1 identifies its outer
EffectObject rq, Sound3DObject001 and four tasks (PlayEffect, StopEffect,
Message ATK, PlaySound3D). rq embeds original H_TH03: ten referenced objects,
35 tasks. Its only previously missing leaf task was RotateTask on Cylinder
yzt_3.1. The complete dependency inventory is retained in
H:/PAL4/artifacts/switch-script-effect-player-20261110/recursive-dependencies.json.

The portable scheduler now delegates construction/configuration, Start, Update,
duration and Stop to the existing shared EffectRotateTask implementations.
This is effect task621490/state0xB8, not action-system RotateTask598380.
Rotation is an optional, separate real-owner capability on EffectTaskBinding.
Cylinder implements it with shared CylinderObjectTransform::GetRotation and
SetRotation, updating the actual VisualModel and librw-consumed matrix.
Facet lookup uses CylinderTaskSlotResolver: RotateTask at+28, StartCameraTask
absent. The shared Stop's optional camera query remains optional; requesting a
real camera operation without a consumer throws. Other rotation target classes
remain explicitly unsupported. No private rotation/task algorithm was added.

The original task's result-mode Stop writes configured+92/+96/+100, and its
rollback/CRT timing behavior remain unchanged. The current H_TH03 rotation uses
velocity(0,200,0), expected time0.5, no rollback/result/add-velocity. No timing
clamp or angle normalization was added by the adapter.

Linux and Android x86_64 tests read original HW_TH03.1 directly from CPK, copy
the embedded XML in memory through the existing serializer/parser, and run all
ten objects/35 tasks through real EffectSequence/Gom scheduling. Both naturally
complete in140 updates at1/60 with31 distinct Cylinder yaws and changed actual
model matrices. Per-frame rotation/matrix traces, sequence and result reports
are byte-identical; each records8401 total shared CRT draws (including particles).
This does not establish original-PC RNG consumption/numeric parity.

Four existing shared tests pass (effect rotation task/config, Cylinder resolver,
Cylinder transform). Original H_078 position and H_080 duplicate-instance
regressions also pass. Live task Start/Update/Stop and Cylinder getter/setter
bodies were reviewed after ownership classification; seven complete function
byte ranges match canonical PAL4.exe. Eight affected game/adapter units pass
Switch and Android ARM64 syntax checks. No APK/NRO was built.

Boundary: this validates the embedded child independently. Outer EffectObject
configuration/control/update ownership, PlayEffect/StopEffect/Message dispatch,
target propagation and nested render traversal still need portable binding.
Do not treat the140-update result as HW_TH03.1 playback or instruction1456
acceptance. Mainline remains at that service139 dependency, with no battle
request, playable combat or Switch-device acceptance.

Evidence: H:/PAL4/artifacts/switch-effect-rotate-20261110/.
