import unittest
from score_probe import parse_status_packet, assess_result
class ScoreTests(unittest.TestCase):
 def test_valid(self):
  pkt=b'\xff\xff\xff\xffprint\n\\hostname\\test\n3 0 "Human"\n2 0 "Bot One"\n'
  self.assertEqual(parse_status_packet(pkt),{'Human':3,'Bot One':2})
 def test_invalid(self):
  self.assertEqual(parse_status_packet(b'wrong'),{})
 def test_winner(self):
  self.assertEqual(assess_result({'Human':3,'Bot':2},'Human','fraglimit',3),'Win')
  self.assertEqual(assess_result({'Human':2,'Bot':3},'Human','fraglimit',3),'Loss')
 def test_ambiguity(self):
  self.assertIsNone(assess_result({'Human':3,'Bot':3},'Human','fraglimit',3))
  self.assertIsNone(assess_result({'Human':2,'Bot':1},'Human','fraglimit',3))
  self.assertIsNone(assess_result({'Human':3,'Bot':1},'','fraglimit',3))
if __name__=='__main__': unittest.main()
