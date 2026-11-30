"""Canonical id Software obituary formats plus in-the-wild Eraser Ultra regressions."""
import unittest,sys,json
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from event_ledger import LiveFragLedger,parse_obituary
from score_probe import assess_ledger_fraglimit,obituary_attacker

class FullObituaryGrammar(unittest.TestCase):
    def test_every_original_opponent_weapon_method(self):
        lines=[
            'Victim was blasted by Attacker',
            'Victim was gunned down by Attacker',
            "Victim was blown away by Attacker's super shotgun",
            'Victim was machinegunned by Attacker',
            "Victim was cut in half by Attacker's chaingun",
            "Victim was popped by Attacker's grenade",
            "Victim was shredded by Attacker's shrapnel",
            "Victim ate Attacker's rocket",
            "Victim almost dodged Attacker's rocket",
            "Victim was melted by Attacker's hyperblaster",
            'Victim was railed by Attacker',
            "Victim saw the pretty lights from Attacker's BFG",
            "Victim was disintegrated by Attacker's BFG blast",
            "Victim couldn't hide from Attacker's BFG",
            "Victim caught Attacker's handgrenade",
            "Victim didn't see Attacker's handgrenade",
            "Victim feels Attacker's pain",
            "Victim tried to invade Attacker's personal space",
        ]
        l=LiveFragLedger()
        for line in lines:
            e=parse_obituary(line)
            self.assertIsNotNone(e,line)
            self.assertEqual((e.kind,e.victim,e.attacker),('kill','Victim','Attacker'),line)
            self.assertEqual(obituary_attacker(line),'Attacker')
            self.assertTrue(l.feed(line))
        self.assertEqual(l.frags['Attacker'],len(lines))
        self.assertEqual(l.deaths['Victim'],len(lines))
        self.assertFalse(l.unrecognized)

    def test_original_environment_and_self_penalties(self):
        causes=['suicides','cratered','was squished','sank like a rock',
            'melted','does a back flip into the lava','blew up','found a way out',
            'saw the light','got blasted','was in the wrong place',
            'tried to put the pin back in','tripped on her own grenade',
            'tripped on his own grenade','blew herself up','blew himself up',
            'should have used a smaller gun','killed herself','killed himself','died']
        l=LiveFragLedger()
        for cause in causes:
            msg=f'Victim {cause}.'
            e=parse_obituary(msg)
            self.assertIsNotNone(e,msg)
            self.assertEqual((e.kind,e.victim),('self','Victim'),msg)
            self.assertTrue(l.feed(msg))
        self.assertEqual(l.frags['Victim'],-len(causes))
        self.assertEqual(l.deaths['Victim'],len(causes))
        self.assertFalse(l.unrecognized)

    def test_safety_unknown_and_network_noise(self):
        bad=['NET_GetPacket: WSAECONNRESET from [127.0.0.1]:51671',
             'Packet [127.0.0.1]:51672 : status',
             'Recruit-2719: That was just a sample Recruit-2115.',
             'NET_GetPacket: WSAECONNRESET from [127.0.0.1]:51671Packet [127.0.0.1]:51672 : status',
             "Player caught Attacker's rocket", # wrong weapon suffix
             'Someone was vaporized by Player',
             'NET_GetPacket: WSAECONNRESET from [8.8.8.8]:50000Victim was railed by Attacker',
        ]
        for line in bad:self.assertIsNone(parse_obituary(line),line)
        ledger=LiveFragLedger()
        ledger.feed('Someone was vaporized by Player')
        ledger.feed('Player was railed by Attacker')
        ledger.freeze()
        self.assertEqual(len(ledger.unrecognized),1)
        self.assertIsNone(assess_ledger_fraglimit(ledger,'Player','fraglimit',1))

    def test_observed_packet_concat(self):
        msg="NET_GetPacket: WSAECONNRESET from [127.0.0.1]:51671Recruit-2115 was melted by Recruit-436's hyperblaster"
        self.assertEqual(parse_obituary(msg).attacker,'Recruit-436')

    def test_replay_user_diagnostics_without_spurious_scoring(self):
        root=Path('/mnt/data')
        for filename in ('challenge_diagnostic_1794964610923.json',
                         'challenge_diagnostic_1794965515193.json',
                         'challenge_diagnostic_1794965595091.json'):
            if not (root/filename).exists():continue
            doc=json.loads((root/filename).read_text())
            ledger=LiveFragLedger()
            for entry in doc['lines']:
                ledger.feed(entry['line'])
            names=[name for name,*_ in ledger.standings()]
            self.assertFalse(any('NET_GetPacket:' in n for n in names))
            self.assertTrue(ledger.events)

if __name__=='__main__':unittest.main()
