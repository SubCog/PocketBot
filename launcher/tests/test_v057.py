"""0.5.7 timing and unverified damage input regressions."""
import unittest
from balance import balanced_starters_preset, default_balanced_settings, PROFILE_048
from core import make_launch_config

class RespawnAndDamageUIConfigTests(unittest.TestCase):
    def test_weapon_override_uses_known_original_30_reference_but_keeps_custom_7(self):
        data = balanced_starters_preset()
        self.assertEqual(str(data['respawn_weapon_seconds']), '7')
        cfg = make_launch_config(data)
        self.assertIn('set weapon_respawn "7"', cfg)

    def test_item_defaults_omit_global_cvar(self):
        data = balanced_starters_preset()
        data['respawn_item_use_defaults'] = 1
        cfg = make_launch_config(data)
        self.assertIn('set weapon_respawn "7"',cfg)
        self.assertNotIn('set item_respawn ',cfg)
        data['respawn_item_use_defaults'] = 0
        cfg = make_launch_config(data)
        self.assertIn('set item_respawn "6"',cfg)

    def test_invalid_item_value_not_checked_when_game_defaults_active(self):
        data = balanced_starters_preset()
        data['respawn_item_use_defaults'] = 1
        data['respawn_item_seconds'] = 'whatever'
        self.assertNotIn('set item_respawn ', make_launch_config(data))
        data['respawn_item_use_defaults'] = 0
        with self.assertRaises(ValueError):
            make_launch_config(data)

    def test_optional_damage_uses_game_value_unless_enabled(self):
        data = balanced_starters_preset()
        data['extra_damage_rocket_damage'] = '123'
        data['extra_damage_use_game_rocket_damage'] = 1
        self.assertNotIn('set rocket_damage ', make_launch_config(data))
        data['extra_damage_use_game_rocket_damage'] = 0
        self.assertIn('set rocket_damage "123"',make_launch_config(data))
        data['extra_damage_rocket_damage'] = ''
        with self.assertRaises(ValueError):
            make_launch_config(data)

    def test_migration_no_switch_preserves_prior_damage_override(self):
        data = balanced_starters_preset()
        data['extra_damage_rocket_damage'] = '120'
        self.assertIn('set rocket_damage "120"',make_launch_config(data))
        data['balance_profile'] = PROFILE_048
        self.assertNotIn('set rocket_damage ', make_launch_config(data))

    def test_game_defaults_new_settings_checked_and_preset_explicitly_custom(self):
        self.assertEqual(default_balanced_settings()['respawn_item_use_defaults'],1)
        self.assertEqual(balanced_starters_preset()['respawn_item_use_defaults'],0)

if __name__=='__main__': unittest.main()
