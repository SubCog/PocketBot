"""v0.5.6 family tagging, pellet folding and simple timer regression tests."""
import tempfile
import unittest
from pathlib import Path
from core import Library, map_family
from balance import balanced_starters_preset, default_balanced_settings
from core import make_launch_config

class NewUXTests(unittest.TestCase):
    def test_map_family_inference_and_manual_override(self):
        self.assertEqual(map_family('q2dm1'),'Stock Quake II')
        self.assertEqual(map_family('q2dm8'),'Stock Quake II')
        self.assertEqual(map_family('q2dm9'),'Custom / ungrouped')
        self.assertEqual(map_family('jschzm'),'Jester (js*; inferred)')
        self.assertEqual(map_family('jslug'),'Jester (js*; inferred)')
        self.assertEqual(map_family('jstress'),'Jester (js*; inferred)')
        self.assertEqual(map_family('chaosdm17'),'Chaos (prefix)')
        self.assertEqual(map_family('base1'),'Stock Quake II')
        self.assertEqual(map_family('base64'),'Custom / ungrouped')
        self.assertEqual(map_family('4u2map8a'),'4u2')
        self.assertEqual(map_family('marics1'),'Maric (marics*)')
        self.assertEqual(map_family('rene1a'),'Renegade (rene*)')
        self.assertEqual(map_family('jslug','My favorites'),'My favorites')
    def test_map_family_persists_with_existing_map_fields(self):
        with tempfile.TemporaryDirectory() as tmp:
            lib=Library(Path(tmp)/'library.json')
            r=lib.record('jslug')
            r.family_override='Hand-picked arena maps'
            r.favorite=True
            lib.update(r); lib.save()
            again=Library(Path(tmp)/'library.json').record('jslug')
            self.assertTrue(again.favorite)
            self.assertEqual(map_family(again.name,again.family_override),'Hand-picked arena maps')
    def test_pellet_count_is_independent_from_damage(self):
        settings=balanced_starters_preset()
        settings.update({'balance_sk_shotgun_damage':'9','balance_sk_shotgun_count':'13',
                         'balance_sk_bot_shotgun_damage':'8','balance_sk_bot_shotgun_count':'14'})
        config=make_launch_config(settings)
        for line in ('set shotgun_damage "9"','set shotgun_count "13"',
                     'set bot_shotgun_damage "8"','set bot_shotgun_count "14"'):
            self.assertIn(line,config)
    def test_gui_style_timer_export_can_be_direct_and_global_opt_out_still_works(self):
        settings=default_balanced_settings()
        settings.update({'balance_enabled':1,'respawn_weapon_enabled':1,'respawn_item_enabled':1,
                         'respawn_weapon_seconds':'7','respawn_item_seconds':'9','respawn_item_use_defaults':0})
        config=make_launch_config(settings)
        self.assertIn('set weapon_respawn "7"',config)
        self.assertIn('set item_respawn "9"',config)
        settings['balance_enabled']=0
        config=make_launch_config(settings)
        self.assertNotIn('set weapon_respawn',config)
        self.assertNotIn('set item_respawn',config)

if __name__=='__main__': unittest.main()
