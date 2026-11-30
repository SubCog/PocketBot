import unittest
from bot_roster import Bot,parse_bot_config,render_bot_config

SAMPLE='''# example
[bots]
"Cipher" "male/cipher" 2 2 5 8 0 0 200
"Ensign" "female/ensign" 3 2 3 9 0 0 600
#"Inactive" "male/grunt" 1 3 3 2 1 1 0
"Legacy" "cyborg/oni911" 4 3 3 8 0 1
[teams]
"Test" "TS" "" []
'''
class TestV065(unittest.TestCase):
    def test_parse_seven_fields_and_legacy(self):
        bots=parse_bot_config(SAMPLE)
        self.assertEqual(len(bots),4)
        self.assertEqual([b.ping for b in bots],[200,600,0,None])
        self.assertFalse(bots[2].enabled)
    def test_roundtrip_both_formats(self):
        self.assertEqual(render_bot_config(SAMPLE,parse_bot_config(SAMPLE)),SAMPLE)
    def test_serialization_compatibility(self):
        legacy=Bot.from_record({'name':'C','skin':'male/grunt','attrs':[2,2,5,8,0,0],'enabled':True})
        self.assertIsNone(legacy.ping)
        self.assertEqual(Bot.from_record(legacy.to_record()),legacy)
        new=Bot('C','male/grunt',(2,2,5,8,0,0),True,250)
        self.assertEqual(Bot.from_record(new.to_record()),new)
    def test_validation(self):
        with self.assertRaises(ValueError):Bot('X','male/grunt',(0,2,3,5,0,0)).validated()
        with self.assertRaises(ValueError):Bot('X','male/grunt',(3,2,3,5,1,2)).validated()
        with self.assertRaises(ValueError):Bot('X','male/grunt',(3,2,3,5,0,0),True,1000).validated()

if __name__=='__main__':unittest.main()
