# Combat SDL input reuse

## VK battle keyboard

The original Action (0x541BD0) and Main (0x54DA20) handlers both send
`repeat_action` (R) and `re_substitute` (F1–F3, active party positions
0–2). With Action on top, the VK activity stack routes only these keys to
the live Main owner. Repeat uses the previous command, not a forced normal
attack. Substitution requires a valid reserve and active player control.
Numeric keys 1–6 remain Attack, Item, Magic, Stunt, Defend and Flee in
Action. The magic/item/stunt selectors are modal and retain their original
arrows, confirm and cancel handling; number keys do not issue a second
command through them. When the joint-attack prompt is active on Main,
confirm uses the existing result dispatch, not the repeat action.

`pal4-vulkan-combat-activities-contract` checks routing with Main, Action
and Ending stacked or absent. `pal4-vulkan-combat-command-contract`
exercises command selection; neither test alone demonstrates a successful
live reserve substitution.

Combat End closes the installed input provider and restores the saved render
callback. The application survives a return to Scene, so the next encounter
must retire the closed provider, hover and target owners before building new
ones. Reinstallation checks that the real pointer hook and hover target are
uninstalled and that the saved render callback was restored.

The HOST physical-start fixture exercises installation, real pointer dispatch,
provider close and callback restoration, then a second installation and real
dispatch before the normal Combat End cleanup. The 5702 original Magic fixture
passed on the surfaceless SDL/EGL host; this does not establish a complete
second encounter or Switch hardware behavior.
