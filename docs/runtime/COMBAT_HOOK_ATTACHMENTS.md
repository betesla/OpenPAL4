# Combat hook attachments

The original 101/Z01 HOST oracle compared `hook_LHWeapon` indexed Frame 72
against its sampled HAnim pose. With translated and rotated body roots,
`bodyWorld * hookPose` matched the actual librw Frame LTM; the reverse order
had errors of 143.611 and 118.784. The log is
`H:/PAL4/artifacts/combat-mainline-20261111/hook-ltm-oracle-native-root-20261112.log`.
The shared Combat effect transform helper uses the verified order. Hooks whose
original Frame is outside the HAnim hierarchy explicitly reject until a real
Frame LTM comparison validates their parent-chain treatment.

Combat hand loading uses the shared `ActorAnimationBinding::Update` on the
actual librw weapon and body clumps: the weapon's `hook_hand` Frame is inverted,
rotated for the selected hand and resource mode, and the weapon root Frame is
attached to the body hook. A borrowed attachment owner retains both resources,
synchronizes the render root from the actual child Frame LTM, and requires an
idle device to detach. Frame-local deferred commands retain their renderer and
snapshot their draw state; detachment during an active or pending frame fails.

The extended original 101/WTA oracle checks parent/local Frame composition,
animation and movement, real alpha queue submission, active-frame detach
rejection and retirement. At the time of writing these new checks and the hand
implementation have passed syntax checks only; their HOST execution and an
original-PC image comparison remain required. This does not establish normal
application or device visual equivalence.

`CombatPlayerHandModels` may be constructed before CombatWorld is loaded.
The caller must bind the actual `CombatWorldResources::Lease::Source()` before
creating actors and unbind only after every hand resource and model has been
destroyed. Unbound loading, double binding and unbinding while resources still
exist are errors. The older source-at-construction form remains available.
