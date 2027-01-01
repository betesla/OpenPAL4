import unittest

from savepoint_receipts import verify_publication

OWNER = "test.refill"
STAGE = "vitals projection staged owner=" + OWNER
MOUNT = "vitals projection mounted owner=" + OWNER
LOAD = "save loaded slot=0 scene=M01/1 leader=0"
WRITE = ["state exchange PALIV_SCENE -> PALIV_GAME_SAVE line=417",
         "interaction save-point refill beforeOpen", STAGE,
         "SavePoint saved slot=10", "vitals projection native close pending=0",
         "state exchange PALIV_GAME_SAVE -> PALIV_SCENE line=417"]


class Publication(unittest.TestCase):
    def check(self, rows, remount, recovery=True):
        verify_publication("\n".join(rows), OWNER, 10, remount=remount, recovery_anchor=remount and recovery)

    def test_fresh_write_and_remount(self):
        self.check([LOAD] + WRITE, False)
        self.check([MOUNT, LOAD] + WRITE, True, False)
        self.check([MOUNT, LOAD, STAGE, "audio stopped"] + WRITE, True)

    def test_anchor_is_not_a_write(self):
        rows = [MOUNT, LOAD, STAGE] + WRITE
        for i, item in enumerate(rows):
            with self.subTest(missing=item, index=i), self.assertRaises(ValueError):
                self.check(rows[:i] + rows[i+1:], True)
            with self.subTest(repeated=item, index=i), self.assertRaises(ValueError):
                self.check(rows[:i] + [item] + rows[i:], True)
        for i in range(len(rows)-1):
            with self.subTest(swapped=i), self.assertRaises(ValueError):
                self.check(rows[:i] + [rows[i+1], rows[i]] + rows[i+2:], True)

    def test_wrong_owner_or_slot(self):
        for old, new in [(STAGE, STAGE + "2"), ("slot=10", "slot=100")]:
            with self.assertRaises(ValueError):
                self.check([LOAD] + [x.replace(old, new) for x in WRITE], False)
