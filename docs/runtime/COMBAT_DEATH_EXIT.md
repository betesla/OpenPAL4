# Combat death exit

`ChapterCombatDeathExitServices` connects the shared death-event processor to
the live actor registry, property chain, roster retirement and the application's
loaded `NativeDialogSettingsSnapshot`. Monster `COUNT` comes from the copied
original Monster record: IDA `531170` copies record offset 404 to actor offset
964, and the Monster schema binds extension offset 68 to `COUNT`. Revive status
uses property slot 276 and the original value 1.

The same `ChapterCombatRosterRetirement` instance must serve both death events
and final Combat cleanup. Its `ReleaseActor` invokes the real 52DE40 path once;
the later `Run` skips those actors before retiring the remaining Start graph.
Replacement calls the existing actor-entry service through `CombatStartOwner`.
The loaded settings snapshot, Skill execution and retirement owners must outlive
the death listener. The caller must preserve first-roster actors while the
synchronous death callback runs.

The new service and retirement changes passed standalone syntax checks. The
original-resource individual-retirement contract, replacement path and complete
death-to-Combat-over flow still require an integrated run.
