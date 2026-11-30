import sys
import unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from challenge_campaign import match_end_signal

class MatchEndSignalTests(unittest.TestCase):
    def test_frag(self):
        self.assertEqual(match_end_signal('Fraglimit hit.'),'fraglimit')
    def test_time(self):
        self.assertEqual(match_end_signal('Timelimit hit.'),'timelimit')
    def test_timestamp(self):
        self.assertEqual(match_end_signal('12:45 Fraglimit hit.'),'fraglimit')
    def test_no_score_guess(self):
        for line in ('Fraglimit: 5','Player has 5 frags','map q2dm1','Fraglimit hit. extra', 'not Timelimit hit.'):
            self.assertIsNone(match_end_signal(line))

if __name__=='__main__':unittest.main()
