# Post-combat ordinary-input diagnostic

Construct `TestPostCombatRoute` with the raw X/Z candidate waypoint stream only
after the caller has verified the first random victory and actual M01 Scene
return. Supply `PostCombatRouteObservation` from the live application every
frame and route its `input` axes and `confirm_edge` through the normal player
and UI input paths. The first sample must be M01 application state 1 with no
assigned combat request. Position and yaw are observed live; no entrance pose is
assumed. Dialogue and tutorial confirmation is emitted at most every 15 frames.

The flags `m01_func2004_active` and `first_scripted_request` must come from the
actual script and applied combat-request owners, respectively. The latter must
identify the first scripted encounter (monster 2579, configured turn 4 and
result 2), not a generic request. Success requires observing Scene Q01, then
Scene M01, then either of those pieces of evidence. Additional actual random
requests (state 3, M01, configured monster/turn zero and result 1) suspend
navigation while a fresh ordinary Combat input driver plays the encounter.
The script flag reads active VM call frames, including nested CSB calls; the
separate entry-only query remains responsible for duplicate-entry suppression.
Other requests stop the diagnostic. The waypoint endpoint alone is not success: after 600
frames without observing Q01 it fails. The other limits are 12,000 navigation
frames, 6,000 waiting frames and 24,000 total frames. Navigation also fails at
`navigation_stalled` after 300 consecutive ready navigation samples while the
same waypoint remains active and the player stays less than 1.0 world unit from
the progress anchor. Moving more than 1.0 unit or changing waypoints resets the
anchor; exactly 1.0 unit also breaks the under-1.0 window and starts a fresh
window. Combat, modal, tutorial, locked-control and other non-ready samples
reset the stall window. Navigation axes are suspended while control is locked
or scripts/dialogue/tutorials are active, and after Q01 is seen only
confirmation is emitted. No scene, position, story, combat,
random state or script execution is directly modified.

The 49-point original-floor candidate is provisional and its starting point
is a combat-entry proxy, not the measured post-battle position. It has not been
validated by this independent logic test or proven to cross the event volume.
The offline contract is `pal4-post-combat-route-tests`; it checks the stall
boundary, slow progress, waypoint changes, and modal/combat pauses. The caller
must record the actual observations and final boundary.
