"""Lithium rune and grapple lines in Arena and Campaign Coop configs."""
import unittest

from core import make_launch_config
from lithium import HOOK_LASER, HOOK_OFF, HOOK_ROPE, lithium_config_lines
from pocketbot_launch import pocketbot_config


class LithiumConfigTests(unittest.TestCase):
    def test_defaults_match_the_game_hook_and_keep_runes_off(self):
        lines = '\n'.join(lithium_config_lines({}))
        self.assertIn('set use_hook "1"', lines)
        self.assertIn('set sk_hook_style "1"', lines)
        self.assertIn('set grapple "1"', lines)
        self.assertIn('set sk_hook_offhand "1"', lines)
        self.assertIn('set use_runes "0"', lines)
        self.assertIn('set rune_flags "31"', lines)
        self.assertIn('set use_lithiumrunes "1"', lines)
        self.assertNotIn(HOOK_LASER, lines)

    def test_rope_and_off_hand(self):
        lines = '\n'.join(lithium_config_lines({
            'hook_mode': HOOK_ROPE,
            'sk_hook_offhand': 0,
            'rune_on_ammogen': 1,
        }))
        self.assertIn('set use_hook "1"', lines)
        self.assertIn('set sk_hook_style "0"', lines)
        self.assertIn('set grapple "1"', lines)
        self.assertIn('set sk_hook_offhand "0"', lines)
        self.assertIn('set rune_flags "63"', lines)

    def test_hook_off_clears_both_hooks(self):
        lines = '\n'.join(lithium_config_lines({
            'hook_mode': HOOK_OFF,
            'use_runes': 1,
            'sk_hook_offhand': 1,
        }))
        self.assertIn('set use_hook "0"', lines)
        self.assertIn('set grapple "0"', lines)
        self.assertIn('set sk_hook_offhand "0"', lines)
        self.assertIn('set use_runes "1"', lines)

    def test_hook_head_keeps_whichever_model_was_chosen(self):
        from lithium import GRENADE_MDL, ROPE_MDL
        grenade = '\n'.join(lithium_config_lines({
            'hook_mode': HOOK_ROPE,
            'grapple_mdl': GRENADE_MDL,
        }))
        self.assertIn(GRENADE_MDL, grenade)
        self.assertNotIn(ROPE_MDL, grenade)
        rope = '\n'.join(lithium_config_lines({
            'hook_mode': HOOK_LASER,
            'grapple_mdl': ROPE_MDL,
        }))
        self.assertIn(ROPE_MDL, rope)

    def test_arena_config_includes_lithium(self):
        cfg = make_launch_config({'hostname': 'Match', 'use_runes': 1, 'hook_mode': HOOK_ROPE})
        self.assertIn('set use_runes "1"', cfg)
        self.assertIn('set sk_hook_style "0"', cfg)
        self.assertIn('set sk_hook_speed "900"', cfg)

    def test_campaign_config_includes_lithium_when_asked(self):
        plain = pocketbot_config({'pb_rescue_mode': 'soldier'}, 1)
        self.assertIn('set use_hook "0"', plain)
        cfg = pocketbot_config({'pb_rescue_mode': 'soldier'}, 1, lithium={'hook_mode': HOOK_LASER})
        self.assertIn('set pocketbots 1', cfg)
        self.assertIn('set use_hook "1"', cfg)
        self.assertIn('set sk_hook_style "1"', cfg)


if __name__ == '__main__':
    unittest.main()
