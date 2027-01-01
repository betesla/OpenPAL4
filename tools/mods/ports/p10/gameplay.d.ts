/** P10 structured service payloads. Import for editor hints, not runtime I/O. */
export type Actor = {
    index: number; id: string; name: string; enemy: boolean;
    hp: number; maxHp: number; mp: number; maxMp: number; guarding: boolean;
    attack: number; defense: number; speed: number; initiative: number;
    poison: number; stun: number; skills: string[]; position: number; due: number;
    effects: {id: string; source: number; stacks: number; remaining: number}[];
};
export interface Snapshot {
    format: 1; actor: number; turn: number; units: Actor[];
    attack: number[]; swap: number[]; escape: boolean; schedule: "round"|"timeline";
    skills: {id: string; cost: number; power: number; target: string; status: string;
             duration: number; effectOnly: boolean; apply: string[]; dispel: string[]; targets: number[]}[];
    events: {turn: number; actor: number; target: number; kind: string; amount: number}[];
}
export type Command = {turn: number; actor: number; target: number} & (
    {command: "skill"; skill: string} | {command:"guard"|"attack"|"swap"|"escape"}
);
export type Prize = {
    mode: "native"|"managed"; temporary: boolean;
    rank: number; score: number; rating: number; turns: number;
    enemies: number[]; participants: {role: number; hp: number; mp: number; guest?: string}[];
    units?: {id: string; enemy: boolean; hp: number; mp: number}[];
    drops: {item: number; count: number; bonus: boolean}[];
    base: {money: number; xp: Record<string, number>};
};
export type Grant = {
    experience?: number; experiencePct?: number; money?: number;
    moneyPct?: number; items?: Record<string,number>;
};
export type Spawn = {
    id: string; world: string; scene: string; template: string;
    position: [number,number,number]; respawnMs: number;
    storyMin?: number; storyMax?: number; when?: {global:number;min:number;max:number}[];
};
export type Table = "Monster"|"Property"|"Skill"|"Magic"|"Stunt"|"Prescription"|"Equip"|
    "AiConfig"|"AiProperty"|"CombatFormulaConfig";
export type Edit = {table: Table; id: number; set: Record<string,number|string|{$ref:string}>}
    & ({clone: number; name: string}|{clone?: never; name?: never});

/** pal4.rules.study@1. No inventory writes or direct modifications to the ledger. */
export interface StudyStudent { role:number; level:number }
export interface StudyCandidate extends StudyStudent {
    magic:number; element:number; cost:number; minimum:number; paid:number;
    available:number; invested:number; remaining:number;
}
export interface StudyPolicy {
    studyAllowance(x:StudyStudent):{value:number};
    studyAdmission(x:StudyCandidate):{allowed:0|1};
}

/** battle/director affinity:true: a read-only start-of-battle value snapshot.
 * Channels: physical (six-value tuples only), water, fire, thunder, air, earth.
 * Element and additional channels are signed native units. Ratios are not percents. */
export type AttackChannels = readonly [number,number,number,number,number,number];
export interface CombatAffinity {
    readonly elements: readonly [number,number,number,number,number];
    readonly additional: AttackChannels;
    readonly react: AttackChannels;
    readonly extract: AttackChannels;
    readonly damage: readonly [magic:number, physical:number];
}
export interface CombatDirectorStats {
    readonly level: number;
    readonly affinity?: CombatAffinity;
}

/** pal4.rules.award@1. The host already owns the candidate and its RNG sample. */
export type AwardHit = { item:number; roll:number } & (
    {origin:0; slot:0|1|2|3; state:3|4; pool:0} |
    {origin:1; slot:-1; state:0; pool:1|2|3|4|5|6}
);
export interface AwardRules {
    /** Integer 0..99, zero suppresses this hit without inserting a report node. */
    awardCount(x:AwardHit):{count:number};
    /** Level 99 remains a hard ceiling. Does not affect healing or revival. */
    awardEligibility(x:{slot:number; level:number; amount:number; ready:0|1;
        inactive:0|1; focus:0|1; defeated:0|1}):{allowed:0|1};
}

/** pal4.rules.death@1. Native EAST_E request, before EAST_F is consumed. */
export interface DeathInput {
    requested: number; reviveState: number; healthState: number; player: 0 | 1;
}
export type DeathDecision =
    {revive: 0; hpBasis: 0; consumeSkill: 0} |
    {revive: 1; hpBasis: number; consumeSkill: number};
export interface DeathRules {
    deathDecision(input: DeathInput): DeathDecision;
}
