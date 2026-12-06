import unittest
from balance import balanced_starters_preset, PROFILE_CLASSIC, PROFILE_048, onegun_config_lines
from core import make_launch_config

class OneGunTests(unittest.TestCase):
    def test_normal_mode_retains_starting_weapons_and_disables_onegun(self):
        data=balanced_starters_preset()
        data['weapon_mode']='Customize Arsenal'
        data['start_weapon']='2'
        text=make_launch_config(data)
        self.assertIn('set use_onegun "0"',text)
        self.assertIn('set start_weapon "2"',text)
        self.assertIn('set start_shotgun "1"',text)
        self.assertIn('set start_machinegun "1"',text)
    def test_onegun_mode_ignores_preserved_roster_and_keeps_it_unmodified(self):
        d=balanced_starters_preset()
        original=dict(d)
        d.update(weapon_mode='Single-weapon', onegun_weapon='7',
                 balance_sk_start_shotgun='1', balance_sk_start_machinegun='1', start_weapon='4')
        text=make_launch_config(d)
        self.assertIn('set use_onegun "7"',text)
        self.assertIn('set start_weapon "7"',text)
        self.assertIn('set start_rocketlauncher "1"',text)
        self.assertIn('set start_machinegun "0"',text)
        self.assertIn('set no_machinegun "1"',text)
        self.assertIn('set no_rocketlauncher "0"',text)
        self.assertIn('set start_rockets "35"',text)
        self.assertEqual(d['balance_sk_start_machinegun'],'1')
        self.assertEqual(d['balance_sk_start_shotgun'],'1')
        self.assertEqual(text.count('set start_machinegun '),1)
        self.assertEqual(text.count('set no_machinegun '),1)
    def test_onegun_works_with_regular_balance_overrides_disabled(self):
        d={'weapon_mode':'Single-weapon', 'onegun_weapon':'2',
           'balance_profile':PROFILE_CLASSIC, 'balance_enabled':0}
        text=make_launch_config(d)
        self.assertIn('set start_shotgun "1"',text)
        self.assertIn('set start_shells "30"',text)
        self.assertNotIn('set machinegun_damage',text)
    def test_onegun_048_writes_sk_names_and_rejects_a_bad_weapon(self):
        d={'weapon_mode':'Single-weapon', 'onegun_weapon':'2','balance_profile':PROFILE_048}
        text=make_launch_config(d)
        self.assertIn('set use_onegun "2"', text)
        self.assertIn('set sk_start_shotgun "1"', text)
        self.assertIn('set sk_start_shells "30"', text)
        self.assertIn('set sk_no_railgun "1"', text)
        self.assertNotIn('set start_shotgun "', text)
        d['onegun_weapon']='2;quit'
        with self.assertRaisesRegex(ValueError,'supported weapon'):
            make_launch_config(d)

    def test_default_arsenal_skips_custom_balance_even_if_the_old_gate_is_on(self):
        d = balanced_starters_preset()
        d['weapon_mode'] = 'Default Arsenal'
        d['balance_enabled'] = 1
        text = make_launch_config(d)
        self.assertIn('set use_onegun "0"', text)
        self.assertNotIn('set start_shotgun "', text)
        self.assertNotIn('set weapon_respawn "', text)

    def test_customize_arsenal_writes_balance_when_the_old_gate_is_off(self):
        d = balanced_starters_preset()
        d['weapon_mode'] = 'Customize Arsenal'
        d['balance_enabled'] = 0
        text = make_launch_config(d)
        self.assertIn('set start_shotgun "1"', text)
        self.assertIn('set weapon_respawn "7"', text)
        self.assertIn('set use_onegun "0"', text)

    def test_single_weapon_drops_throwable_grenades(self):
        d = {'weapon_mode': 'Single-weapon', 'onegun_weapon': '7',
             'balance_profile': PROFILE_CLASSIC, 'balance_enabled': 0}
        text = make_launch_config(d)
        self.assertIn('set pb_no_handgrenade "1"', text)
        self.assertIn('set sk_start_grenades "0"', text)
        self.assertIn('set start_grenades "0"', text)

    def test_single_weapon_grenade_launcher_keeps_launcher_ammo(self):
        d = {'weapon_mode': 'Single-weapon', 'onegun_weapon': '6',
             'balance_profile': PROFILE_048, 'balance_enabled': 0}
        text = make_launch_config(d)
        self.assertIn('set pb_no_handgrenade "1"', text)
        self.assertIn('set sk_start_grenades "35"', text)
        self.assertNotIn('set sk_start_grenades "0"', text)

    def test_arena_option_suppresses_throwable_grenades(self):
        d = balanced_starters_preset()
        d['weapon_mode'] = 'Default Arsenal'
        d['no_throw_grenades'] = 1
        text = make_launch_config(d)
        self.assertIn('set pb_no_handgrenade "1"', text)
        self.assertIn('set sk_start_grenades "0"', text)

    def test_arena_option_off_leaves_starting_grenades(self):
        d = balanced_starters_preset()
        d['weapon_mode'] = 'Default Arsenal'
        d['no_throw_grenades'] = 0
        text = make_launch_config(d)
        self.assertIn('set pb_no_handgrenade "0"', text)
        self.assertNotIn('set sk_start_grenades "0"', text)

    def test_legacy_one_gun_label_still_writes_the_single_weapon_kit(self):
        d = {'weapon_mode': 'One-gun challenge', 'onegun_weapon': '7',
             'balance_profile': PROFILE_CLASSIC, 'balance_enabled': 0}
        text = make_launch_config(d)
        self.assertIn('set use_onegun "7"', text)
        self.assertIn('set start_rocketlauncher "1"', text)

    def test_saved_mode_migration(self):
        from balance import migrate_weapon_mode
        self.assertEqual(migrate_weapon_mode('One-gun challenge', 0), 'Single-weapon')
        self.assertEqual(migrate_weapon_mode('onegun', 1), 'Single-weapon')
        self.assertEqual(migrate_weapon_mode('Normal arsenal', 0), 'Default Arsenal')
        self.assertEqual(migrate_weapon_mode('Normal arsenal', 1), 'Customize Arsenal')
        self.assertEqual(migrate_weapon_mode('Customize Arsenal', 0), 'Customize Arsenal')
        self.assertEqual(migrate_weapon_mode('', 1), 'Default Arsenal')
        self.assertEqual(migrate_weapon_mode('mystery mode', 1), 'Default Arsenal')

if __name__=='__main__':unittest.main()
