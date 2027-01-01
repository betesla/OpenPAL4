import unittest

from revive_receipts import timed_revival


def transcript():
    def frame(hp, turn, facet=1, phase=3):
        actor = dict(actor=2, player=False, record_id=2501, hp=hp, turn_count=turn,
                     facet_state=facet, health_state=0 if hp else 3)
        return dict(actors=[actor], system_phase=phase, system_result=1)

    armed = dict(event="native_death", sequence=1, actor=2, player=0, accepted=1,
                 stateBefore=2, stateAfter=0, hpBefore=0, cap=180, hpAfter=180, written=180,
                 eventHp=180, hpBasis=10000, consumeSkill=7432, notified=1,
                 ownedBefore=0, ownedAfter=0, marker=1, markerAfter=1, clearEdges=1,
                 markerCleared=0, markerPostClear=0, markerPostNotify=0, markerBase=0,
                 rebuilds=1, markerRises=1, markerStage=4, markerSkill=17794, markerTrigger=1,
                 markerMutex=41, markerLive=1)
    dead = dict(event="native_death", sequence=2, actor=2, player=0, accepted=1,
                stateAfter=3, marker=0, markerAfter=0, hpBefore=0, hpAfter=0,
                notified=0, hpBasis=0, consumeSkill=0)
    return [frame(9, 1), armed, frame(180, 1), frame(85, 2), dead, frame(0, 3, 4, 6),
            dict(event="end_sequence", result=1),
            dict(observation="scene_return", application_state_id=1, combat_request_assigned=False),
            dict(event="scene_after_combat")]


class TimedRevival(unittest.TestCase):
    def test_reactivation(self):
        self.assertEqual(timed_revival(transcript(), 17794),
                         dict(actor=2, hp=180, sequence=1, writer=17794))

    def test_all_boundaries_are_required(self):
        rows = transcript()
        for i in range(len(rows)):
            with self.subTest(index=i), self.assertRaises(ValueError):
                timed_revival(rows[:i] + rows[i+1:], 17794)

    def test_late_and_unproven_resolutions(self):
        for index, patch in [(1, dict(markerStage=3)), (1, dict(markerPostNotify=1)),
                             (1, dict(markerCleared=1)), (1, dict(markerSkill=65501)),
                             (1, dict(stateBefore=3)), (1, dict(rebuilds=0)),
                             (4, dict(sequence=3)), (4, dict(actor=1)), (4, dict(hpAfter=1)),
                             (6, dict(result=2)), (7, dict(combat_request_assigned=True))]:
            rows = transcript()
            rows[index].update(patch)
            with self.subTest(index=index, patch=patch), self.assertRaises(ValueError):
                timed_revival(rows, 17794)

    def test_live_actor_cannot_be_retired(self):
        for patch in [dict(facet_state=3), dict(facet_state=4), dict(turn_count=1),
                      dict(player=True), dict(hp=0), dict(record_id=2502)]:
            rows = transcript()
            rows[3]["actors"][0].update(patch)
            with self.subTest(patch=patch), self.assertRaises(ValueError):
                timed_revival(rows, 17794)
