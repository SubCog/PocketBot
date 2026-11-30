"""Co-op experiment isolates generated cfg and guards against unsafe values."""
import tempfile
import unittest
from pathlib import Path
from coop_probe import CONFIG_NAME, probe_config, probe_args, write_probe_config

class CoopProbeTests(unittest.TestCase):
    def test_named_bot_bindings_and_disable_repopulation(self):
        cfg=probe_config('Recruit-3031')
        self.assertIn('set bot_num 0',cfg)
        self.assertIn('bind F7 "bot_name Recruit-3031"',cfg)
        self.assertIn('bind F8 "bot_num 0; bot_drop Recruit-3031"',cfg)
        self.assertIn('bind F11 "status"',cfg)
    def test_rejects_console_injection(self):
        for name in ('a;quit','a"b','a\nb','a b','../autoexec'):
            with self.subTest(name=name),self.assertRaises(ValueError):probe_config(name)
    def test_probe_launch_does_not_trigger_normal_launcher_config(self):
        args=probe_args(Path('C:/Games/quake2/yquake2.exe'),'ultra','base1')
        self.assertEqual(args[-2:],['+exec',CONFIG_NAME])
        self.assertIn('coop',args)
        self.assertIn('deathmatch',args)
        self.assertNotIn('eu_launcher.cfg',args)
    def test_control_test_uses_baseq2_and_no_bot_bindings(self):
        args=probe_args(Path('C:/Games/quake2/yquake2.exe'),'ultra','base1',vanilla=True)
        self.assertEqual(args[3],'baseq2')
        self.assertNotIn('+exec',args)
    def test_map_and_mod_sanitized(self):
        with self.assertRaises(ValueError):probe_args(Path('quake2.exe'),'ultra','base1;quit')
        with self.assertRaises(ValueError):probe_args(Path('quake2.exe'),'../ultra','base1')
    def test_only_own_cfg_is_written_and_backed_up(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)
            for fn in ('bots.cfg','autoexec.cfg','eu_launcher.cfg','maps.txt'):
                (p/fn).write_text('DO NOT TOUCH')
            dest,backup=write_probe_config(p,'Cipher')
            self.assertEqual(dest,p/CONFIG_NAME)
            self.assertIsNone(backup)
            _dest, backup2=write_probe_config(p,'Cipher')
            self.assertIsNone(backup2)
            _dest,backup3=write_probe_config(p,'Grunt')
            self.assertTrue(backup3.exists())
            self.assertIn('Cipher',backup3.read_text())
            self.assertIn('Grunt',dest.read_text())
            for fn in ('bots.cfg','autoexec.cfg','eu_launcher.cfg','maps.txt'):
                self.assertEqual((p/fn).read_text(),'DO NOT TOUCH')

if __name__ == '__main__':unittest.main()
