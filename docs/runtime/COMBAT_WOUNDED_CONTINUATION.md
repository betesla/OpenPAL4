# Physical attack wounded continuation

The PhysicalAttack state-three branch asks the Wounded domain to create a
successor for the existing task queue. The returned task owns its participant
leases but is not registered separately: the queue receives it as the current
task's result. This matches the existing native physical attack domain's
`Wounded().Create(victim, cause)` binding. Ordinary hit events continue to
create and register their Wounded tasks directly.

The reaction owner contract covers creation without registration, registration
by the real queue, and completion through its Wounded successor. Full battle
and return-to-Scene behavior require separate integration validation.

2026-11-12 root validation: pal4_combat_reaction_owner_contract with original gamedata exited 0; log H:/PAL4/artifacts/combat-mainline-20261111/wounded-continuation-root-20261112.log. HOST game rebuilt successfully. Full ordinary route after this fix remains unaccepted; no Switch NRO was built.
