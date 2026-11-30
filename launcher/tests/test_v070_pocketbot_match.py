"""PocketBot DLL match mode: Ultra-style DM with pocketbots 0."""
import unittest
from pathlib import Path

from core import make_launch_args, make_launch_config


class PocketBotMatchModeTests(unittest.TestCase):
    def test_make_launch_config_forces_pocketbots_off(self):
        cfg = make_launch_config({'eraser_dll': 'pocketbot_match', 'hostname': 'Match'})
        self.assertIn('set pocketbots "0"', cfg)
        self.assertNotIn('set pocketbots "1"', cfg)

    def test_default_ultra_config_does_not_force_pocketbots(self):
        cfg = make_launch_config({'hostname': 'Ultra'})
        self.assertNotIn('pocketbots', cfg)
        cfg_ultra = make_launch_config({'eraser_dll': 'ultra', 'hostname': 'Ultra'})
        self.assertNotIn('pocketbots', cfg_ultra)

    def test_make_launch_args_sets_pocketbots_before_exec(self):
        args = make_launch_args(
            Path('kmquake2.exe'),
            'PocketBot',
            {'eraser_dll': 'pocketbot_match', 'mode': 'Local / LAN'},
            ['q2dm1'],
        )
        self.assertIn('+set', args)
        pb_idx = args.index('pocketbots')
        self.assertEqual(args[pb_idx - 1], '+set')
        self.assertEqual(args[pb_idx + 1], '0')
        exec_idx = args.index('+exec')
        self.assertLess(pb_idx, exec_idx)

    def test_ultra_launch_args_omit_pocketbots(self):
        args = make_launch_args(
            Path('quake2.exe'),
            'ultra',
            {'eraser_dll': 'ultra', 'mode': 'Local / LAN'},
            ['q2dm1'],
        )
        self.assertNotIn('pocketbots', args)


if __name__ == '__main__':
    unittest.main()
