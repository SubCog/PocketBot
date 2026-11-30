import sys, unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from event_ledger import LiveFragLedger,parse_obituary

class LedgerTests(unittest.TestCase):
    def test_bot_kills(self):
        l=LiveFragLedger()
        assert l.feed("Raphael was cut in half by StarTrekDHottieBlue's chaingun")
        assert l.feed('Raphael was railed by Alien')
        self.assertEqual(l.frags['StarTrekDHottieBlue'],1)
        self.assertEqual(l.frags['Alien'],1)
        self.assertEqual(l.deaths['Raphael'],2)
        self.assertEqual(len(l.standings()),3)
    def test_self_penalty(self):
        l=LiveFragLedger()
        l.feed('Nyx-Bot blew himself up')
        self.assertEqual(l.frags['Nyx-Bot'],-1)
        self.assertEqual(l.deaths['Nyx-Bot'],1)
    def test_end_freeze(self):
        l=LiveFragLedger();l.feed('Raphael was railed by Alien');l.freeze()
        self.assertFalse(l.feed('Alien was railed by Raphael'))
        self.assertEqual(len(l.events),1)
    def test_unrecognized(self):
        l=LiveFragLedger();l.feed('Alien was blasted to dust')
        self.assertEqual(len(l.unrecognized),1)
        self.assertFalse(l.frags)
    def test_parser_skips_chatter(self):
        self.assertIsNone(parse_obituary('Fraglimit hit.'))
        self.assertIsNone(parse_obituary('Map: q2dm1'))
if __name__=='__main__':unittest.main()
