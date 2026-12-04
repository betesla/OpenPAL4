# Monster scene scripts

`MonsterSceneScripts` loads the current world's original CSB under the original
`PAL4-script:[world_scene][function]` cache key and pushes its function on the
shared game stack. Cache matching is ASCII case-insensitive. Call
`RetireFinished` at the stack's normal retirement boundary before another owner
pops the top frame. The stack, service chain and bridge must outlive its frames.

`PushPreempting` must run outside `Tick`. It prepares the new frame before
clearing the previous delay. An external wait requires a cancellation callback
that cancels the actual service owner and returns false without side effects if
it cannot cancel. It must not mutate the stack or throw after cancellation.
Missing entries and unsuccessful cancellation preserve the previous wait.
Tokens from cancelled waits are invalid. ChapterHost now owns the bridge, binds
actual dialogue cancellation, loads the original current-world CSB through
StartChapterMonsterScript, and retires its frames before generic stack pops.
Both platform builds register the shared source. Cancellation of other external
wait owners remains unbound and is rejected without completing their tokens.
This does not provide the full monster interaction scene-service adapter.
