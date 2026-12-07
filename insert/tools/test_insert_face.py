#!/usr/bin/env python3
"""The layout check of insert's page: python3 -I insert/tools/test_insert_face.py (needs a copy of the unit's content/display)."""
import sys, unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import insert_face as F


class Layout(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        display = F.find_display(F.DELAY[0], None)
        if display is None:
            raise unittest.SkipTest('no copy of the unit\'s pictures')
        cls.places = F.build(F.read_stock(display, F.NAMES))[1]

    def test_clear_gaps(self):
        self.assertEqual(F.check(self.places), [])

    def test_gap_is_kept(self):
        self.assertGreaterEqual(F.GAP, 3)
        self.assertGreaterEqual(F.ROW_GAP, 6)

    def test_check_sees_a_touch(self):
        # the chain's amount moved onto slot b's frame must be a fault
        moved = dict(self.places)
        moved['chv'] = [(w, (b[0], F.CARD[1][1] - 20, b[2], F.CARD[1][1] + 1)) for w, b in self.places['chv']]
        self.assertTrue(any('chv' in x for x in F.check(moved)))


    def test_rows_packed_are_seen(self):
        # v16's hint lines (legend 164, hints 182 and 198) must fail the check
        moved = dict(self.places)
        for k, y in (('lg60', 164.0), ('hint', 182.0), ('hint2', 198.0)):
            moved[k] = [(w, (b[0], y, b[2], y + 12)) for w, b in self.places[k]]
        self.assertTrue(any('hint and hint2' in x for x in F.check(moved)))


if __name__ == '__main__':
    unittest.main()
