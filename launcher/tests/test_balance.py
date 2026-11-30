"""Gameplay balance: cvar correctness, opt-in isolation, malicious values."""
import unittest
from balance import profile_cvar, PROFILE_048, SPECS, BY_NAME, PROFILE_048, balanced_starters_preset, default_balanced_settings, balance_config_lines
from core import make_launch_config


class BalanceTests(unittest.TestCase):
    def test_disabled_is_non_intrusive(self):
        self.assertEqual(balance_config_lines({}), [])
        self.assertNotIn('sk_start_blaster', make_launch_config({}))
        self.assertNotIn('set weapon_respawn', make_launch_config({}))
        data = balanced_starters_preset()
        data['balance_enabled'] = 0
        self.assertNotIn('sk_start_blaster', make_launch_config(data))
        self.assertNotIn('set weapon_respawn', make_launch_config(data))

    def test_preset_writes_real_cvars(self):
        v048=balanced_starters_preset()
        v048['balance_profile']=PROFILE_048
        config = make_launch_config(v048)
        for cvar, value in [('sk_start_blaster', 0), ('sk_start_shotgun', 1),
                            ('sk_start_machinegun', 1), ('sk_start_health', 150),
                            ('sk_max_health', 150), ('sk_bot_machinegun_damage', 7),
                            ('sk_machinegun_damage', 7), ('use_safety', 1),
                            ('safety_time', 3)]:
            self.assertIn(f'set {cvar} "{value}"', config)
        for unsupported in ('set weapon_respawn_seconds', 'set wish_',
                            'set shotgun_rate', 'set health_decay'):
            self.assertNotIn(unsupported, config)
        # Both actual historical Error Ultra timers are exported as game cvars.
        self.assertIn('set weapon_respawn "7"', config)
        self.assertIn('set item_respawn "6"', config)
        self.assertEqual(balanced_starters_preset()['wish_shotgun_fire_rate_percent'], '115')
        self.assertEqual(balanced_starters_preset()['wish_health_decay_floor'], '100')

    def test_validates_and_whitelists(self):
        all_defaults = default_balanced_settings()
        all_defaults['balance_enabled'] = 1
        all_defaults['balance_profile']=PROFILE_048
        rendered = make_launch_config(all_defaults)
        self.assertIn('set sk_no_bfg "1"', rendered)
        self.assertEqual(rendered.count('set sk_'), sum(s.name.startswith('sk_') and profile_cvar(s, PROFILE_048) is not None for s in SPECS))
        for value in ('20;quit', 'not-a-number', '\\nquit', '9999999', '0.5'):
            with self.subTest(value=value):
                settings = dict(all_defaults, balance_sk_machinegun_damage=value)
                with self.assertRaises(ValueError):
                    make_launch_config(settings)
        settings = dict(all_defaults, balance_sk_machinegun_damage='7', balance_injected_cvar='1')
        self.assertNotIn('injected_cvar', make_launch_config(settings))
        self.assertEqual(len(SPECS), len(BY_NAME))
        self.assertNotIn('sk_no_blaster', BY_NAME)

    def test_floats(self):
        data = balanced_starters_preset()
        data['balance_safety_time'] = '3.5'
        self.assertIn('set safety_time "3.5"', make_launch_config(data))
        data['balance_safety_time'] = 'NaN'
        with self.assertRaises(ValueError):
            make_launch_config(data)


if __name__ == '__main__':
    unittest.main()
