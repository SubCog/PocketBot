import sys, unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from event_ledger import LiveFragLedger,parse_obituary
from score_probe import obituary_attacker

class DiagnosticReplay(unittest.TestCase):
    def test_full_real_game_ledger(self):
        lines=[
          'Recruit-2719 was gunned down by Player',
          'Recruit-2115 was gunned down by Recruit-2719',
          'Recruit-2115 was machinegunned by Recruit-2719',
          'Recruit-2115 was melted by Recruit-436\'s hyperblaster',
          'Recruit-2719 was blown away by Player\'s super shotgun',
          'NET_GetPacket: WSAECONNRESET from [127.0.0.1]:51671Recruit-2115 was melted by Recruit-436\'s hyperblaster',
          'Recruit-2115 was cut in half by Recruit-436\'s chaingun',
        ]
        ledger=LiveFragLedger()
        for line in lines:self.assertTrue(ledger.feed(line),line)
        self.assertEqual(dict(ledger.frags),{'Player':2,'Recruit-2719':2,'Recruit-436':3})
        self.assertEqual(ledger.deaths['Recruit-2115'],5)
        self.assertEqual(ledger.frags['Recruit-2115'],0)
        self.assertEqual(len(ledger.unrecognized),0)
        self.assertEqual(len(ledger.events),7)
        self.assertFalse(any('NET_' in p[0] for p in ledger.standings()))
        self.assertEqual(obituary_attacker(lines[4]),'Player')
        self.assertEqual(obituary_attacker(lines[5]),'Recruit-436')
    def test_dont_create_network_player(self):
        self.assertIsNone(parse_obituary('NET_GetPacket: WSAECONNRESET from [127.0.0.1]:51671'))
        self.assertIsNone(parse_obituary('NET_GetPacket: WSAECONNRESET from [127.0.0.1]:51671Packet [127.0.0.1]:51672 : status'))
        self.assertIsNone(parse_obituary('Recruit-2719: That was just a sample Recruit-2115.'))
if __name__=='__main__':unittest.main()
