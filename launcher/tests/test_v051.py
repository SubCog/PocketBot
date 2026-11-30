"""Safety regressions for real v0.5 screenshot and historic Paul.cfg."""
import unittest
from core import make_launch_config
from balance import (balanced_starters_preset, safe_weapon_roster,
                     resolved_start_weapon, PROFILE_CLASSIC, PROFILE_048)

class WeaponSafetyTests(unittest.TestCase):
    def test_actual_v05_ui_mismatch_autoequips_granted_chaingun(self):
        # Screenshot: machinegun & shotgun start disabled, chaingun enabled;
        # held weapon remained machinegun (id 4). Never equip an absent gun.
        d=balanced_starters_preset()
        d.update({'balance_sk_start_shotgun':0, 'balance_sk_start_machinegun':0,
                  'balance_sk_start_chaingun':1, 'start_weapon':'4'})
        self.assertEqual(resolved_start_weapon(d),'5')
        text=make_launch_config(d)
        self.assertIn('set start_chaingun "1"',text)
        self.assertIn('set start_weapon "5"',text)
        self.assertNotIn('set start_weapon "4"',text)
        self.assertIn('set use_onegun "0"',text)

    def test_no_starting_guns_is_an_error(self):
        d=balanced_starters_preset()
        for gun in ('blaster','shotgun','sshotgun','machinegun','chaingun',
                    'grenadelauncher','rocketlauncher','hyperblaster','railgun','bfg'):
            d['balance_sk_start_'+gun]=0
        with self.assertRaisesRegex(ValueError,'No starting weapons'):
            make_launch_config(d)
        d['balance_enabled']=0
        # Don't block users opting out of balancing.
        self.assertNotIn('start_weapon',make_launch_config(d))

    def test_recovery_preset_preserves_other_balance(self):
        d=balanced_starters_preset()
        d.update({'balance_sk_start_shotgun':0,'balance_sk_start_machinegun':0,
                  'balance_sk_start_chaingun':1, 'balance_sk_no_shotgun':1,
                  'balance_sk_no_rocketlauncher':1,
                  'balance_sk_machinegun_damage':5,
                  'respawn_weapon_seconds':'9'})
        d.update(safe_weapon_roster())
        cfg=make_launch_config(d)
        for name,value in [('start_shotgun',1),('start_machinegun',1),('start_chaingun',0),
                           ('start_weapon',4),('no_shotgun',0),('no_rocketlauncher',0),
                           ('machinegun_damage',5),('weapon_respawn',9),('use_onegun',0)]:
            self.assertIn(f'set {name} "{value}"',cfg)

    def test_048_profile_keeps_independent_startflags(self):
        d=balanced_starters_preset()
        d['balance_profile']=PROFILE_048
        self.assertIn('set sk_start_shotgun "1"',make_launch_config(d))
        self.assertNotIn('set start_weapon',make_launch_config(d))

if __name__=='__main__': unittest.main()
