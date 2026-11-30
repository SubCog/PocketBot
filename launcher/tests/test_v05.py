"""Eraser Ultra Launcher v0.5 map rotation, version profiles, replacement list."""
import tempfile
import unittest
from pathlib import Path
from core import write_launch_files, make_launch_config
from balance import PROFILE_CLASSIC, PROFILE_048, balanced_starters_preset


class V05Tests(unittest.TestCase):
    def test_rotation_explicitly_enabled_sequential(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d)
            (root/'maps.txt').write_text('legacy\n')
            files=write_launch_files(root,['q2dm1','q2dm2','q2dm3'],{'queue_random':0})
            self.assertEqual((root/'maps.txt').read_text(),'legacy\n')
            self.assertEqual((root/'eu-mapqueue.txt').read_text(),'q2dm1\nq2dm2\nq2dm3\n')
            self.assertEqual([f.name for f in files],['eu_launcher.cfg','eu-mapqueue.txt'])
            cfg=(root/'eu_launcher.cfg').read_text()
            for needle in ('set use_mapqueue "1"','set mapqueue "eu-mapqueue.txt"','set mapmod_random "0"'):
                self.assertIn(needle,cfg)
            # Replacing the generated list keeps a timestamped backup.
            write_launch_files(root,['q2dm1','q2dm3'],{'queue_random':1})
            self.assertEqual(len(list(root.glob('eu-mapqueue.txt.backup-*'))),1)
            self.assertIn('set mapmod_random "1"',(root/'eu_launcher.cfg').read_text())

    def test_weapon_presence_and_spawn_independent(self):
        d=balanced_starters_preset()
        d['balance_profile']=PROFILE_CLASSIC
        d['balance_sk_no_shotgun']=1  # unavailable as pickup
        d['balance_sk_start_shotgun']=1 # still starts with shotgun
        c=make_launch_config(d)
        self.assertIn('set no_shotgun "1"',c)
        self.assertIn('set start_shotgun "1"',c)
        d['balance_profile']=PROFILE_048
        c=make_launch_config(d)
        self.assertIn('set sk_no_shotgun "1"',c)
        self.assertIn('set sk_start_shotgun "1"',c)

    def test_replacement_list_is_reference_only(self):
        c=make_launch_config({'use_replacelist':1,'balance_profile':PROFILE_CLASSIC,'replace_file':'replace.lst'})
        self.assertIn('set use_replacelist "1"',c)
        self.assertIn('set replace_file "replace.lst"',c)
        for bad in ('../bad.lst','evil.cfg','a;quit.lst','C:/bad.lst'):
            with self.assertRaises(ValueError):make_launch_config({'use_replacelist':1,'balance_profile':PROFILE_CLASSIC,'replace_file':bad})
        with self.assertRaises(ValueError):make_launch_config({'use_replacelist':1,'balance_profile':PROFILE_048,'replace_file':'replace.lst'})
        self.assertIn('set use_replacelist "0"',make_launch_config({}))

    def test_classic_extra_starting_weapons_not_assumed_for_048(self):
        d=balanced_starters_preset()
        d['balance_sk_start_grenadelauncher']=1
        c=make_launch_config(d)
        self.assertIn('set start_grenadelauncher "1"',c)
        d['balance_profile']=PROFILE_048
        self.assertNotIn('set sk_start_grenadelauncher',make_launch_config(d))

if __name__=='__main__':unittest.main()
