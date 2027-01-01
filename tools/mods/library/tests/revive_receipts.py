"""Strict M01 check for a single full revival from a live, timed marker.

Verify an event, not a final HP value. This is deliberately not the policy for
half-HP replacements, persistent effects or passive skills with other lifetimes.
"""


def require(value, message):
    if not value:
        raise ValueError(message)


def timed_revival(rows, writer):
    deaths = [(i, r) for i, r in enumerate(rows) if r.get("event") == "native_death"]
    require([r["sequence"] for _, r in deaths] == list(range(1, len(deaths) + 1)),
            "missing or repeated death receipt")
    marked = [(i, r) for i, r in deaths if r["marker"]]
    require(len(marked) == 1, "expected one armed enemy")
    hit, r = marked[0]
    actor = r["actor"]
    facts = dict(player=0, accepted=1, marker=1, hpBefore=0, hpBasis=10000,
                 consumeSkill=7432, notified=1, stateAfter=0, ownedBefore=0, ownedAfter=0,
                 clearEdges=1, markerCleared=0, markerPostClear=0, markerPostNotify=0,
                 markerBase=0, rebuilds=1, markerRises=1, markerStage=4, markerSkill=writer,
                 markerTrigger=1, markerMutex=41, markerLive=1, markerAfter=1)
    for key, value in facts.items():
        require(r.get(key) == value, f"missing or incorrect {key}")
    require(r["stateBefore"] in (0, 1, 2), "death task already started")
    require(0 < r["cap"] == r["written"] == r["hpAfter"] == r["eventHp"], "partial restoration")

    def unique(indices, what):
        require(len(indices) == 1, "expected one " + what)
        return indices[0]

    death = unique([i for i, row in deaths if i > hit and row["actor"] == actor], "subsequent death")
    final = rows[death]
    require(final["accepted"] == 1 and final["stateAfter"] == 3 and
            final["player"] == final["markerAfter"] == final["hpAfter"] == final["hpBefore"] ==
            final["notified"] == final["hpBasis"] == final["consumeSkill"] == 0,
            "expected ordinary death after reactivation")
    end = unique([i for i, row in enumerate(rows) if row.get("event") == "end_sequence"], "ending")
    scene = unique([i for i, row in enumerate(rows) if row.get("observation") == "scene_return"], "return")
    published = unique([i for i, row in enumerate(rows) if row.get("event") == "scene_after_combat"], "writeback")
    require(death < end < scene < published and rows[end]["result"] == 1 and
            rows[scene]["application_state_id"] == 1 and not rows[scene]["combat_request_assigned"],
            "missing victory and return to control")

    samples = []
    for i, row in enumerate(rows[:scene]):
        members = [a for a in row.get("actors", ()) if a["actor"] == actor]
        if members:
            sample = unique(members, "matching actor")
            require(not sample["player"] and sample["record_id"] == 2501, "actor identity changed")
            require(not (sample["hp"] > 0 and sample["facet_state"] in (3, 4)), "living actor retired")
            samples.append((i, row, sample))
    previous = [a for i, _, a in samples if i < hit]
    active = [a for i, row, a in samples if hit < i < death and row["system_phase"] < 6]
    require(previous and previous[-1]["hp"] > 0 and previous[-1]["health_state"] != 3,
            "no living state before revival")
    require(active and active[0]["hp"] == r["hpAfter"] and active[0]["health_state"] == r["stateAfter"],
            "event did not reach the actor")
    require(any(a["hp"] > 0 and a["turn_count"] > previous[-1]["turn_count"] for a in active),
            "no later live turn")
    require(any(death < i < end and row["system_phase"] == 6 and row["system_result"] == 1 and
                a["health_state"] == 3 and a["hp"] == 0 for i, row, a in samples),
            "no victory with dead enemy")
    return dict(actor=actor, writer=writer, hp=r["hpAfter"], sequence=r["sequence"])
