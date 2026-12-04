# Combat Magic actions

The portable Magic domain composes the shared original CastMagic parent,
Face and MagicAction GOM children, actual actor callbacks, MP cost, message
animation, target effects, skill execution and EndAction/Dead successor.
Records are copied from the shared 152-byte Magic field registry into logical
memory with owned text. The currently admitted target kinds are 2 and 4;
other target kinds and nonzero action types reject explicitly.

The source animation's `ATK` creates the real target effect. Its registered
handle's `ATK` triggers the shared CastMagic impact and attached Skill; its
real completion event drives the Magic child completion gate. `hook_area`
uses the group target logic in the shared task, including original formula
26 and actual stage order. No extra random draws, fabricated animation events,
or HP writes are used. Player Magic animation uses the original Player `z07`
override; monsters use their record and actual animation lookup.

The optional `PAL4_TEST_ORIGINAL_MAGIC` HOST contract runs the real queue,
actor frames and effect group. It checks cast events, MP cost, actual Skill
impact, target HP and natural queue retirement for Player Magic 5000; when
the staged request contains original Monster 2580 or 2602 it also exercises
Magic 5702 or 5701 respectively. It uses the existing RNG and does not alter
combat state to force an outcome, so an unavailable target, miss or missing
runtime dependency remains a diagnostic failure.

The original 5000/5702/5701 Magic record and allocation-cleanup contract
passed against the original database using an isolated HOST link. The first
action contract run failed before source ATK: GDB observed task action `z07`
and selected playback `Z07`, and the previous case-sensitive completion check
retired the child on its first frame. The check now matches the playback's
case-insensitive action selection. The next run reached the real effect and
stopped because its non-dummy Clump owner was not yet bound. The battle flow
now routes AI Magic tasks to this domain. Player command selection uses the
shared selector, playback and action dispatcher, creates both the queued action
and the Player-owned follow-up template, and uses the original CastMagic
follow-up algorithm with live MP, property and target state. The original-asset
contract passed for Magic 5000, Skill 7500, MP 30 to 15 and target HP 30 to
16 in 199 frames, followed by Combat End cleanup and input restoration. The
controlled Monster 5701 contract also passed: Skill 7701, MP 66 to 36, target
HP 210 to 171 in 331 frames, and the same cleanup. Controlled Monster 5702
passed with Skill 7702, MP 66 to 36 and target HP 210 to 158 in 438 frames,
followed by cleanup. Natural AI selection and first-chapter battle completion
remain unverified.
