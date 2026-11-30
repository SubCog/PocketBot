import unittest,sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from event_ledger import LiveFragLedger,parse_obituary
from score_probe import assess_ledger_fraglimit

class AutoWinnerTests(unittest.TestCase):
    def make_ledger(self,lines):
        l=LiveFragLedger()
        for line in lines:self.assertTrue(l.feed(line),line)
        l.freeze()
        return l
    def test_player_win_with_rockets(self):
        l=self.make_ledger(['Recruit-2609 was machinegunned by Player',
            "Recruit-2609 almost dodged Player's rocket",
            "Recruit-1782 almost dodged Player's rocket"])
        self.assertEqual(assess_ledger_fraglimit(l,'Player','fraglimit',3,{'Player':2}),'Win')
    def test_bot_win(self):
        l=self.make_ledger(['Recruit-2719 was gunned down by Player',
            'Recruit-2115 was gunned down by Recruit-2719',
            'Recruit-2115 was machinegunned by Recruit-2719',
            "Recruit-2115 was melted by Recruit-436's hyperblaster",
            "Recruit-2719 was blown away by Player's super shotgun",
            "NET_GetPacket: WSAECONNRESET from [127.0.0.1]:51671Recruit-2115 was melted by Recruit-436's hyperblaster",
            "Recruit-2115 was cut in half by Recruit-436's chaingun"])
        self.assertEqual(assess_ledger_fraglimit(l,'Player','fraglimit',3,{'Player':2}),'Loss')
    def test_missing_human_fragment_needs_confirmation(self):
        l=self.make_ledger(['Recruit-A was machinegunned by Recruit-B'])
        self.assertIsNone(assess_ledger_fraglimit(l,'Player','fraglimit',1,{'Player':0}))
    def test_conflicting_snapshot_blocks(self):
        l=self.make_ledger(['Recruit-A was machinegunned by Player',
            'Recruit-A was railed by Player'])
        self.assertIsNone(assess_ledger_fraglimit(l,'Player','fraglimit',2,{'Player':3}))
    def test_unknown_obituary_blocks(self):
        l=self.make_ledger(['Recruit-A was railed by Player'])
        l.unrecognized.append('Recruit-B was vaporized by Player')
        self.assertIsNone(assess_ledger_fraglimit(l,'Player','fraglimit',1))
    def test_timed_match_manual(self):
        l=self.make_ledger(['Recruit-A was railed by Player'])
        self.assertIsNone(assess_ledger_fraglimit(l,'Player','timelimit',1))
    def test_rocket_grammar(self):
        e=parse_obituary("Recruit-1782 almost dodged Player's rocket")
        self.assertEqual((e.kind,e.attacker,e.victim),('kill','Player','Recruit-1782'))

if __name__=='__main__':unittest.main()
