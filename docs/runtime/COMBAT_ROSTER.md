# Combat model roster

`CombatRoster` is a Start-facing owner of actual original-resource Monster and
Player model objects. `CreateMonsters` consumes the assigned XML through
`ChapterCombatRequestConfig`, retaining shared `CombatMonsterCreation` order
and slot conflict handling. `CreatePlayers` reads the live party membership and
priority, equipment instance owner, explicit current model names and actual
stat-event receivers; it retains original single/multiple position arguments.
The borrowed data, shared CombatActorRegistry, CombatModelPool
and event receivers must outlive the roster. The pool owns the resource source;
roster/model constructors have no unused source argument. Monster models bind to the shared
pool after registration and acquire their child on refresh. Models are
unregistered before destruction; stage-bound creation requires the synchronous
creation callback path and ordinary roster mutation remains blocked.
Clear preflights active registry leases before detaching any Monster, then
also closes its Player-owned caches, and checks again after cleanup callbacks and before unregistering any actor. This
keeps registration intact if another owner blocks or appears during cleanup.
Each Player binding requires an equipment activation receiver; Player construction
publishes no body resource until its owned cache activates. `Model`/`Playback`
cannot trigger implicit eager or lazy loading outside that actual lifecycle.

Creation is partial on exceptions. Monster abnormal state 1 is rejected because
its original skill 17020 dispatch is not wired. Clearing requires monster skills
already retired by the actual skill owner; Player skill contexts must also be
empty. This owner does not notify `me_new_added`, create a stage roster, prepare Players, execute
skills, attach effects, or commit Combat ready by itself. `HasPlayers` is a model-list
query and is not evidence that actors are ready for Combat. The original-data
contract covers resource-backed M01 IDs, colliding slot assignment, the actual
first-party Player source, and cleanup; its event services are controlled test
receivers, not production Combat event integration.

`CombatActorStart` supplies the synchronous creation-notification path for the
5756D0 caller. It borrows the state-owned request, Scene Player and inventory,
stage, router and required actual actor preparation/52CFD0 services. It dispatches
each new-actor notification after insertion and uses shared 57B1A0/57B120 slot
selection against the current Monster/Player stage. It checks that the supplied
initializer joined stage synchronously; a full formation retains the new actor
offstage. Player state 6 resolves the source priority before slot selection.
The owner requires Monster creation before Player creation, preserves partial
roster state on exceptions, and never synthesizes a later readiness refresh.
Its `HasPlayers` checks the Player stage (manager +52/+56), not the first roster.
The host must install the real world, skill/effect, motion, equipment and ordered
stage/SystemManager subscribers before binding it. No full 52CFD0 or hand service
is supplied by this adapter; the dedicated original-resource test uses controlled
receivers and does not establish full Combat Start or gameplay.
