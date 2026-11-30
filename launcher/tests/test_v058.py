import unittest
from weapon_references import QUAKE2_DM_REFERENCES, QUAKE2_DM_NUMERIC, quake2_reference
from balance import balanced_starters_preset
from core import make_launch_config
from damage_controls import damage_label

class Q2ReferenceTests(unittest.TestCase):
    def test_vanilla_dm_distinct_from_wiki_sp(self):
        self.assertEqual(QUAKE2_DM_NUMERIC['blaster'], 15)
        self.assertEqual(QUAKE2_DM_NUMERIC['chaingun'], 6)
        self.assertEqual(QUAKE2_DM_NUMERIC['hyperblaster'], 15)
        self.assertEqual(QUAKE2_DM_NUMERIC['railgun'], 100)
        self.assertEqual(QUAKE2_DM_NUMERIC['shotgun'], 4)
        self.assertEqual(QUAKE2_DM_NUMERIC['machinegun'], 8)
        self.assertEqual(quake2_reference('rocketlauncher'), '100–119 direct')
        self.assertEqual(quake2_reference('grenadelauncher'), '120')
    def test_reference_data_does_not_change_game_configuration(self):
        config = make_launch_config(balanced_starters_preset())
        self.assertIn('set shotgun_damage "9"', config)
        self.assertIn('set machinegun_damage "7"', config)
        self.assertNotIn('Q2 DM', config)
        self.assertNotIn('set sk_shotgun_damage', config)
    def test_stepper_absolute_display_unaffected(self):
        self.assertEqual(damage_label(9, 6), '+3 (9)')

if __name__=='__main__': unittest.main()
