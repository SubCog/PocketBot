"""v0.5.5 damage edit behavior and compatibility tests."""
import unittest
from damage_controls import damage_label, step_damage
from balance import balanced_starters_preset, PROFILE_CLASSIC, PROFILE_048
from core import make_launch_config


class RelativeWeaponDamageTests(unittest.TestCase):
    def test_relative_display_math(self):
        self.assertEqual(damage_label(9, 6), '+3 (9)')
        self.assertEqual(damage_label(4, 7), '-3 (4)')
        self.assertEqual(damage_label(6, 6), '0 (6)')

    def test_step_bounds_and_blank_fallback(self):
        self.assertEqual(step_damage('9', 6, -1), 8)
        self.assertEqual(step_damage('7', 8, 1), 8)
        self.assertEqual(step_damage('', 6, 1), 7)
        self.assertEqual(step_damage('0', 8, -1), 0)
        self.assertEqual(step_damage('500', 8, 1), 500)

    def test_saved_absolute_values_continue_to_emit_classic_cvars(self):
        settings = balanced_starters_preset()
        settings['balance_sk_shotgun_damage'] = '8'
        settings['balance_sk_bot_shotgun_damage'] = '10'
        cfg = make_launch_config(settings)
        self.assertIn('set shotgun_damage "8"',cfg)
        self.assertIn('set bot_shotgun_damage "10"',cfg)
        self.assertNotIn('set shotgun_damage "+2"',cfg)

    def test_048_names_continue_to_emit(self):
        settings = balanced_starters_preset()
        settings['balance_profile'] = PROFILE_048
        settings['balance_sk_shotgun_damage'] = '8'
        cfg = make_launch_config(settings)
        self.assertIn('set sk_shotgun_damage "8"',cfg)
        self.assertNotIn('set shotgun_damage "8"',cfg)

if __name__ == '__main__':
    unittest.main()
