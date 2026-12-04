"""Regression for PROFILE_CLASSIC local import shadowing the module-level constant.

This failed at Launcher.launch before any process checks on v0.5.1/v0.5.2.
Exercise the real launch callback without needing a display or Quake II installed.
"""
from __future__ import annotations

import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import Mock, patch

from balance import balanced_starters_preset, PROFILE_CLASSIC
from launcher import Launcher


class FakeLauncher:
    save_detail = Mock()
    save_settings = Mock()
    _sync_start_weapon_ui = Mock()
    refresh_history = Mock()
    status = Mock()
    def __init__(self, settings, queue=None):
        self.settings = settings
        self.vars = {}
        self.lib = SimpleNamespace(
            state={'queue': queue or ['q2dm1'], 'sessions': []},
            save=Mock(),
            record=Mock(return_value=SimpleNamespace(name='q2dm1', map_type='Deathmatch', mode_override='Auto')),
        )
        self.records = [SimpleNamespace(name='q2dm1')]
        self.process = None
        self.log_positions = {}
        self.log_interpreter = None
        self.seen_maps = set()
        self.history = None
        self.tabs = SimpleNamespace(select=Mock())
        self.map_tab = object()
    def get_settings(self):
        return self.settings


class LaunchRegressionTests(unittest.TestCase):
    def test_balance_enabled_missing_exe_shows_error_instead_of_crashing(self):
        settings = balanced_starters_preset()
        settings.update(exe='C:/not/installed/quake2.exe', mod='ultra', mode='Local / LAN',
                        game_type='Free-for-all deathmatch', weapon_mode='Customize Arsenal')
        app = FakeLauncher(settings)
        with patch('launcher.messagebox.showerror') as error:
            Launcher.launch(app)
        error.assert_called_once()
        self.assertEqual(error.call_args.args[0], 'Missing executable')

    def test_balance_enabled_can_write_config_and_launch_process(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            exe = root / 'quake2.exe'
            exe.write_bytes(b'not-a-real-exe')
            mod = root / 'ultra'
            mod.mkdir()
            settings = balanced_starters_preset()
            settings.update(exe=str(exe), mod='ultra', mode='Local / LAN',
                            game_type='Free-for-all deathmatch', weapon_mode='Customize Arsenal',
                            balance_profile=PROFILE_CLASSIC, favorite_hotkey=0)
            app = FakeLauncher(settings)
            process = SimpleNamespace(pid=987, returncode=None, poll=lambda: None)
            with patch('launcher.subprocess.Popen', return_value=process) as spawn, \
                 patch('launcher.messagebox.showerror') as error:
                Launcher.launch(app)
            error.assert_not_called()
            self.assertEqual(spawn.call_count, 1)
            self.assertIn('+map', spawn.call_args.args[0])
            self.assertIn('q2dm1', spawn.call_args.args[0])
            self.assertEqual(app.lib.state['sessions'][0]['pid'], 987)
            config = (mod / 'eu_launcher.cfg').read_text()
            self.assertIn('set start_machinegun "1"', config)
            self.assertIn('set use_mapqueue "1"', config)
            self.assertEqual((mod / 'eu-mapqueue.txt').read_text(), 'q2dm1\n')


if __name__ == '__main__':
    unittest.main()
