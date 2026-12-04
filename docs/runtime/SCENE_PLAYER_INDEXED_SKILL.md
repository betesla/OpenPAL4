# Scene Player indexed skill effects

FUNCTION9114 (`0x580550`) selects property events 50 through 56 and passes
the original float increment to the selected event. Scene execution uses the
SkillSystem's initialized event descriptor and the shared event increment
implementation. The descriptor's script binding must identify the original
race attack getter and setter; its callback index selects the live Player's
seven Group5 floats. Foreign actors and other bindings are rejected.

The HOST Scene Player skill fixture includes original Skill7400 and checks its
effect on the live property. This is a focused contract, not validation of the
complete return-to-Scene or subsequent encounter workflow.
