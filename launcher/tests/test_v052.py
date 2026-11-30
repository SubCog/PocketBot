import unittest
from balance import balanced_starters_preset, PROFILE_CLASSIC, PROFILE_048, onegun_config_lines
from core import make_launch_config

class OneGunTests(unittest.TestCase):
    def test_normal_mode_retains_starting_weapons_and_disables_onegun(self):
        data=balanced_starters_preset()
        data['weapon_mode']='Normal arsenal'
        data['start_weapon']='2'
        text=make_launch_config(data)
        self.assertIn('set use_onegun "0"',text)
        self.assertIn('set start_weapon "2"',text)
        self.assertIn('set start_shotgun "1"',text)
        self.assertIn('set start_machinegun "1"',text)
    def test_onegun_mode_ignores_preserved_roster_and_keeps_it_unmodified(self):
        d=balanced_starters_preset()
        original=dict(d)
        d.update(weapon_mode='One-gun challenge', onegun_weapon='7',
                 balance_sk_start_shotgun='1', balance_sk_start_machinegun='1', start_weapon='4')
        text=make_launch_config(d)
        self.assertIn('set use_onegun "1"',text)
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
        d={'weapon_mode':'One-gun challenge', 'onegun_weapon':'2',
           'balance_profile':PROFILE_CLASSIC, 'balance_enabled':0}
        text=make_launch_config(d)
        self.assertIn('set start_shotgun "1"',text)
        self.assertIn('set start_shells "30"',text)
        self.assertNotIn('set machinegun_damage',text)
    def test_onegun_rejects_unverified_profile_and_invalid_weapon(self):
        d={'weapon_mode':'One-gun challenge', 'onegun_weapon':'2','balance_profile':PROFILE_048}
        with self.assertRaisesRegex(ValueError,'0.48'):
            make_launch_config(d)
        d['balance_profile']=PROFILE_CLASSIC
        d['onegun_weapon']='2;quit'
        with self.assertRaisesRegex(ValueError,'supported weapon'):
            make_launch_config(d)

if __name__=='__main__':unittest.main()
