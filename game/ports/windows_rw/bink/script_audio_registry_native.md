# Script sound IDs and scene reset

Live ownership-gated IDA5D58C0 confirms AudioSystem_PlayMusic writes its output
AudioHandle into the former string argument before6008A0 inserts it. The shared
ScriptSound2d adapter previously passed the source string address instead of the
returned handle. Its detached branch now forwards the actual PlaySound result.

IDA6008A0/600970/6009F0 establish a script sequence starting at executor+56 = 0,
a signed-key registry mapping script IDs to AudioHandles, existence-gated insert,
exact-key removal and scene cleanup which stops registered sounds and resets the
sequence. AudioHandle_Exists65A130 queries ownership, not playback status;
65A150 stops/removes the sample. The native Miles adapter previously returned its
last playback handle as a script ID, rejected ID0 and could register an earlier
sample after failed playback. It now uses a separate std::map and sequence;
missing playback returns-1 without consuming the script sequence. Playback sample
ownership remains with the existing Miles adapter and original DLL exports.
Direct UI/native AudioHandle owners use StopSample; script callers use StopId.
The application audio fixture previously passed sample handles to RemoveSoundId;
those three call sites now use StopSample. No private VC6 tree or audio algorithm
is reconstructed.

Update may retire completed samples independently. Their script IDs remain until
explicit removal/reset; removing an already retired sample is safe. Script reset
only drains registered detached samples and resets the sequence, preserving
current/UI samples. StopAll additionally drains those samples. Both actual scene
exit routes call ResetScriptData at the existing executor/timer reset boundary;
later typed sound-owner destruction handles remaining sample ownership.

The existing muted original Miles fixture now checks failed playback with a live
previous sample, script ID0, exact/repeated removal, independent sequence1/2,
populated reset preserving current/UI loops, repeated reset and restart at0,
and final empty registries. The shared contract fixture verifies the returned
handle is forwarded rather than the string source.

Validation: both builds pass; final application/audio12/12 passes35.80s.
Shared1/1 passes0.13s and original Miles1/1 passes0.18s. Initial application
regression10/11 exposed the raw-handle caller misuse; that failure log remains.
Populated intentional failure retains original error/exit1, no crash or residual
process. Existing C4267 remains. Logs H:/PAL4/objs/
M03-script-audio-reset-20261016-*.log. No play; original DLL/fixtures from
I:/Games/original, muted driver and existing nonactivating display guards.

This completes this sound registry boundary, not the full legacy executor.
IDA6002E0 also tidies queued 16-byte basic_string records and resets a scheduling
range before sound cleanup and timer disable. Native pending combat commands are now owned by the session and cleared via
shared ScriptCommandQueue; random-talk candidate strings are now session-owned
and reset through native/package/random_talk_pool_native.md. Full executor binding,
full arena Release binding, System-to-Logo, second actual NewGame and combat
remain incomplete. The misleading shared SetErrorFlag boundary has been renamed TidyQueuedString
after live6002E0/601740 and library-ownership review.
