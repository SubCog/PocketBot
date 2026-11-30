"""Score reconciliation regression tests for campaign capture."""
import sys
import unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from score_probe import obituary_attacker, estimated_scores, has_complete_roster, assess_result

class ScoreReconcileTests(unittest.TestCase):
    def test_weapon_obituaries(self):
        self.assertEqual(obituary_attacker("Raphael was cut in half by StarTrekDHottieBlue's chaingun"), 'StarTrekDHottieBlue')
        self.assertEqual(obituary_attacker('Raphael was railed by Alien'), 'Alien')
        self.assertEqual(obituary_attacker("Recruit-286 was cut in half by Recruit-2341's chaingun"), 'Recruit-2341')
        self.assertIsNone(obituary_attacker('Fraglimit hit.'))
        self.assertIsNone(obituary_attacker('Alien was railed by Alien'))
        self.assertIsNone(obituary_attacker('Player fell to death'))

    def test_latest_frag_estimate(self):
        self.assertEqual(estimated_scores({'Player':2},{'Player':1}),{'Player':3})
        self.assertEqual(estimated_scores({'Player':2},{'Unknown Bot':5}),{'Player':2})

    def test_missing_bot_never_auto_wins(self):
        self.assertFalse(has_complete_roster({'Player':3},3,'Player'))
        self.assertIsNone(assess_result({'Player':3},'Player','fraglimit',3,expected_bots=3))
        self.assertEqual(assess_result({'Player':3,'Bot1':1,'Bot2':2,'Bot3':0},'Player','fraglimit',3,expected_bots=3),'Win')
        self.assertEqual(assess_result({'Player':1,'Bot1':3,'Bot2':2,'Bot3':0},'Player','fraglimit',3,expected_bots=3),'Loss')

if __name__ == '__main__': unittest.main()
