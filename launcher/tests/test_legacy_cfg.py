"""Regression tests for user-confirmed historical Error Ultra timer settings."""
import unittest
from balance import default_balanced_settings, balanced_starters_preset
from core import make_launch_config
from legacy_cfg import read_cfg_entries, detect_respawn_cvars, render_respawn_override


class LegacyCfgTests(unittest.TestCase):
    PAUL = """
    // Paul.cfg - my prefered settings
    set fast_respawn 0
    set fast_pbound 0
    set item_respawn 6
    set weapon_respawn 6
    set shotgun_damage 9
    """

    def test_import_identifies_real_variables_over_fast_respawn(self):
        found = detect_respawn_cvars(read_cfg_entries(self.PAUL))
        self.assertEqual(found['item'].name, 'item_respawn')
        self.assertEqual(found['item'].value, '6')
        self.assertEqual(found['weapon'].name, 'weapon_respawn')
        self.assertEqual(found['weapon'].value, '6')

    def test_balanced_preset_writes_timers(self):
        cfg = make_launch_config(balanced_starters_preset())
        self.assertIn('set weapon_respawn "7"', cfg)
        self.assertIn('set item_respawn "6"', cfg)

    def test_disabled_controls_leave_existing_configs_untouched(self):
        s = default_balanced_settings()
        s['balance_enabled'] = 1
        cfg = make_launch_config(s)
        self.assertNotIn('set weapon_respawn', cfg)
        self.assertNotIn('set item_respawn', cfg)
        self.assertEqual(s['respawn_weapon_cvar'], 'weapon_respawn')
        self.assertEqual(s['respawn_item_cvar'], 'item_respawn')

    def test_override_independent_times(self):
        s = balanced_starters_preset()
        s['respawn_weapon_seconds'] = '8.5'
        s['respawn_item_seconds'] = '2'
        cfg = make_launch_config(s)
        self.assertIn('set weapon_respawn "8.5"', cfg)
        self.assertIn('set item_respawn "2"', cfg)

    def test_rejects_unsafe_values_and_wrong_names(self):
        s = balanced_starters_preset()
        for raw in ('6;quit', '-1', 'nan', '0', '601', '3\nmap q2dm1'):
            with self.subTest(raw=raw):
                s['respawn_weapon_seconds'] = raw
                with self.assertRaises(ValueError):
                    render_respawn_override(s)
        s['respawn_weapon_seconds'] = '7'
        s['respawn_weapon_cvar'] = 'fraglimit'
        with self.assertRaises(ValueError):
            render_respawn_override(s)

    def test_no_double_import_or_unknown_but_valid_config(self):
        found = detect_respawn_cvars(read_cfg_entries('set item_respawn 6\nset weapon_respawn 6\nset fast_respawn 0'))
        self.assertEqual(len(found), 2)

if __name__ == '__main__':
    unittest.main()
