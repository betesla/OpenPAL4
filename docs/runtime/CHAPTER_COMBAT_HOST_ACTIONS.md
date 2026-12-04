# ChapterHost Combat Actions

`ChapterCombatHostActions` exposes only three operations already owned by the
portable chapter session:

- `HideConsole` clears the real `GameConsole` visibility word.
- `CloseInteractionHint` closes the active `InteractionHints` generation and
  ID. It reports `false` when there is no visible interaction hint and throws
  if the owner itself is absent.
- `AssignRequest` forwards the original combat request document to the active
  `ChapterCombatRuntime` owner.

These operations can be reused by a future `ICombatSceneServices` composition.
They do not implement Combat UI visibility, Scenario Dialog hiding, saved game
flags at offsets 1364/1412, CombatSystem normal/choice state, CombatCamera
setup/activation, or closing Combat UI. Those services must remain explicit
required collaborators until matching ChapterHost owners and original behavior
are available. This class is not a complete Combat Entry/Leave provider.
