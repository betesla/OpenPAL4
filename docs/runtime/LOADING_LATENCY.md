# Original actor loading latency

`ArenaSource` discovers an actor's lazy animation names by enumerating the
archive filename table and checking each `.anm` name against the requested
directory. Repeating that work for actors in the same CPK caused repeated
filename reads; repeated requests for one actor also repeated the full set of
package-index probes.

Each mounted original archive now owns its filename list, case-insensitive
`.anm` candidates, and exact-prefix catalog results. The catalog still calls
`PackageReader::Find(prefix + listedName)` for every candidate on its first
request, preserving the previous matching, validation, deduplication, and
ordering behavior. Repeated requests for the same prefix reuse the exact result;
different prefixes reuse only the archive-level filename metadata and still
perform their own original `Find` checks. `ReleaseUnusedArchives()` drops this
metadata with its reader. Lazy animation stores keep the archive alive for as
long as they need it.

Original texture decodes use a source-wide LRU bounded to 16 MiB of decoded
pixel and retained DDS block payloads, with at most 128 entries across mounted
CPK archives. Entries live on their archive owner and are discarded when
`ReleaseUnusedArchives()` releases that archive. The exact key includes that
archive owner, the normalized full member request, and decode mode: ordinary
`.dds`/`.png`/raw fallback with header-based DDS detection is separate from the
actor variant path, which requires exact `{variant}.png` and PNG decoding.
Missing resources and decode failures are not cached, so an absent candidate
cannot mask a later fallback.

The cache stores neutral decoder output before caller-specific filter/address
changes. Each caller receives its own RGBA value copy; immutable DDS block
levels remain shared. Actor/world filtering and DFF sampler choices therefore
cannot contaminate another caller's cached image. Images above the cache budget
are returned normally but are not retained.

`ArenaSource::WriteReport` includes `animation_catalog_scans`,
`animation_catalog_cache_hits`, `animation_name_list_loads`,
`animation_names_enumerated`, `animation_find_probes`, and original texture
cache hit/miss/insertion/eviction counts plus current entry and byte totals.
These counters allow a device trace to confirm which work was removed; they do
not imply a Switch latency improvement without an on-device before/after
measurement.

`arena_source_loading_tests` takes the user's original game-data directory, an
actor resource directory, and model name. It compares name order and one
original ANM payload across repeated catalog opens. It also loads the real actor
twice and checks decoded texture bytes, sampler flags, cache reuse, negative
fallback behavior, the 16 MiB/128-entry bound, and archive-release invalidation.
An optional variant argument exercises the exact PNG override path. Its
microsecond timings are diagnostic only and depend on the host's storage cache
state.

Root verification (2026-11-10): the actual original 101 catalog has 56 animation
names. Linux contract passed repeated name/ANM bytes, retained-reader lifetime,
release and reopen checks. This host sample measured 555,190 µs first open,
2,366 µs cached open and 1,426,257 µs reopened after release; these are host storage
samples, not Switch speed claims. Evidence:
`H:/PAL4/artifacts/switch-librw-test-20261110/loading-contract-linux.log`.

`LoadingDiagnostics` provides the independent network `DIAG OPEN loading`
snapshot with the current phase and completed-phase milliseconds. It publishes
small immutable phase receipts only; it does not read an active SD log or dump
asset data during loading. ChapterHost now publishes resource-read,
gameplay-prepare, graphics-upload, player-resource, scene-owners and ready phases.
For current builds, sum the four `ready.*` timings before comparing to the
historical `ready` aggregate. `ready.loading-present` includes the final loading
presentation and its close callback (on Switch, this also warms dialogue UI).
The caller handoff, archive release and final bookkeeping have separate receipts.
The measurement preserves the original ordering and does not defer the UI work.
The default application route reached M01/1 through service 65 in the Linux
offscreen run `default-application-cave-032b`; this is cave admission evidence,
not a completed cave/battle run. Switch phase timings remain pending.
Use `tools/portable/pal4_dev_console/console.py loading --host 192.168.1.4`
to archive the latest immutable receipt during a load.

## 2026-11-11 actual device baseline and AMF reuse

The 0.3.2 Q01 receipt measured 11.798 seconds: resource-read 3.769,
gameplay-prepare 0.002, graphics-upload 0.937, player-resource 0.873,
scene-owners 3.850 and ready 1.614. This supersedes the earlier statement that
Switch phase timings are pending. It is a baseline, not a post-fix result;
see `H:/PAL4/artifacts/switch-librw-test-20261110/loading-032-timeline.jsonl`.

Repeated inactive action changes reread original 101/C02.amf and C03.amf
(732 bytes each). `OriginalActionMetadataCache` now retains successful original
AMF bytes only, at most 512 KiB/256 entries, shared by the actual actor member
reader. Missing and oversized values are not retained; other member types
bypass it. StopGame reports totals, clears the memo, then releases the package.
This is runtime in-memory reuse of original CPK bytes, with no generated disk
cache. The actual playback/AMF parser remains unchanged.

The original-data contract passed C02/C03 playback equivalence, bounds, misses,
and StopGame/reopen rereads. Root independently reran it:
`H:/PAL4/artifacts/switch-librw-test-20261110/amf-cache-root-test.log`.
Profile scopes `actor.amf.read` and `actor.amf.source_read` distinguish memo
lookups from source reads. 0.3.6 builds this path, but device latency improvement
has not been measured. Neither these small files nor this cache are established
as the main cause of the 11.8-second load or the roughly 19 FPS render baseline.

## 2026-11-11 shared lazy animation stores

ArenaSource now shares a weakly indexed `OriginalAnimationStore` for the same
original package, model directory, and exact DFF animation hierarchy. Separate
NPC actor instances using the same model therefore share an already-decoded
ANM while an active actor playback owns it. Clip payloads remain weakly cached
inside the store, so the memo does not keep unused animation keyframes alive;
expired store index entries are removed on the next catalog request. Different
directories or hierarchies retain separate stores, and each `ActorPlayback`
still owns its own playback state and AMF messages.

The 0.3.2 Q01/N01 source probe recorded
`101J25_J26\\C01.anm` three times while loading three NPCs with that model.
This identifies repeated work, but does not prove it accounts for a material
part of the 3.850-second scene-owner phase. `arena_source_loading_tests` now
checks pointer identity for repeated stores and decoded clips using the user's
original CPK, and prints first/repeated actor-resource and ANM load timings.
These host timings measure original CPK work only; they do not represent Switch
loading latency. `animation_store_cache_hits` and
`animation_store_cache_creations` are included in `ArenaSource::WriteReport`
for on-device confirmation. A post-change Q01 device receipt and comparison
are still required before making a Switch latency claim.

Actual-host test output on the original CPK measured the `101` model at
939 µs for first ANM decode and 0 µs for the shared lookup; for
`101J25_J26`, it measured 5,151 µs and 1 µs respectively. Repeated actor DFF
resource loads measured 61,069/7,326 µs for `101` and 129,512/10,878 µs for
`101J25_J26`; that work is not removed by the clip-store change. These are
one-run first/repeat observations with storage-cache effects, not paired
before/after ratios. The source report assertion verifies exactly one CPK read
for the selected ANM across the two owners.

## Scene archive presence reuse

The scene-owner phase previously opened new `scenedata.cpk` and
`PALWorld/<world>.cpk` readers to repeat four membership checks after arena
loading had already mounted both archives. Each `PackageReader` constructor
reads and decrypts its 1 MiB index table, builds its package state, and validates
the index. `ArenaSource::ReadOriginalSceneArchivePresence` now requires both
existing readers to be mounted, verifies the required floor DFF and world BSP,
and returns the intri and minimap presence bits through those same readers. It
cannot reopen the packages. A present intri DFF remains an explicit caller
failure; missing floor/BSP keeps the original member error.

The original Q01/N01 CPK host check measured a 28,927 µs median for constructing
both fresh readers and making the four same `Find` calls, compared with 1 µs for
the mounted-source query. The query matched the direct result (`intri=0`, both
minimap entries absent), and `ArenaSource::WriteReport` was unchanged across
repeated queries, confirming no member content read or decode. This isolates
reader construction plus membership lookup on original data; it is not a Switch
latency measurement. The next device comparison must sum the new
`scene-owners.*` receipts with the aggregate `scene-owners` phase.

## Q01/Q01 Source Read Audit

The host receipt `default-application-cave-032b/arena-source-probe.json` contains
one Q01/Q01 archive-read block beginning at record 101 and ending before the
next Q01/N01 BSP record at 377. The corresponding host `runtime.log` measured
Q01/Q01 `resource-read` at 1,475 ms and `scene-owners` at 425 ms. This is a
host route receipt, not a member-level trace from the 0.3.2 Switch run, so it
cannot assign a fraction of the 11.798-second device load.

Within that Q01/Q01 block, repeated `palobject.cpk` actor DFF members total
1,624,615 extra decoded bytes: OM01 (8 reads, 130,598 bytes each), OM07 (2,
291,128), DHA (8, 14,910), OT01 (4, 29,242), OT03 (4, 28,700), MC (26,
2,786), OT02 (2, 29,242), DFB (4, 9,056), DFA (2, 9,227), and DF04 (2,
5,818). `LoadArenaResources` calls `ReadOriginalActorResource` per GOB actor,
so repeated models are read and parsed per instance in the resource-read phase.
This is a candidate for a measured shared parsed-model path, subject to preserving
per-instance root preparation and variant identity; no such cache is claimed
here.

The same block repeats five `PALWorld/q01.cpk` textures between the base world
and the `clip` layer, totaling 295,680 extra decoded source bytes. The current
ArenaSource texture LRU is intended to reuse these images, but this older host
source report predates its cache counters and does not prove whether the current
memo hits or evicts those specific Q01 entries. A Q01 receipt with current
cache counters is needed before treating these reads as remaining work.

The separate CombatWorld presence audit found no optional environment DFF in
CombatWorld/M01. Its repeated clipNA DFF reads occur in later areas such as
M02A, M02C, M03A and M04; they do not explain the Q01/Q01 11.798-second device
baseline.

## Actor hierarchy parse reuse

The original CPK actor loader now takes the animation hierarchy from the
DFF source retained by its own actor parser. This removes the second hierarchy
parse of the same DFF for both eager and lazy animation callers. External skin
hierarchies on shadow actors are outside this change. This is in-process reuse
of the same parsed original asset, without a persistent file or cache dependency.

The original-data actor loading contract passed for PALActor/101. An
800x600 offscreen NewGame replay loaded Q01/N01 and Q01/Q01, emitted all four
ready phases for each, and passed the 180-frame direction-input check. See
`H:/PAL4/artifacts/switch-librw-test-20261110/loading-ready-split-20261111/runtime.log`.
The host probe does not exercise the Switch loading presenter or measure its UI warm-up.

## CPK index mounting

The portable reader now reads the header and index directly into bounded views
of the archive state. This removes the extra 1 MiB allocation and bytewise
copy per mount. The original full zero-filled index decryption, sorted-index
validation, and member decoding are preserved. `cpk.mount` measures the
constructor body and includes `cpk.stream_read`; it excludes the state member's
allocation and zero initialization. Neither timer adds a disk cache.

The O2 package and archive contracts passed. Extracting `101\\101.dff` from
PALActor.cpk and `Q01\\Q01.bsp` from PALWorld/q01.cpk produced byte-identical
results against the pre-change package library. The change has no measured
Switch latency result yet.
