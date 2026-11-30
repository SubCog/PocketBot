"""Tests for *_bots.cfg preset helpers and shared bot list columns."""
import tempfile
import unittest
from pathlib import Path

from bot_presets import (
    SCOPE_BY_MODEL, SCOPE_Q2_DEFAULTS, Q2_OFFICIAL_STEM, PRESET_SUFFIX, LEGACY_SUFFIX,
    scope_choices, stem_for_scope_label, display_name_for_stem, save_preset, load_preset,
    delete_preset, rename_preset, ensure_q2_official_preset, stem_from_display,
    list_preset_stems, q2_official_bots, normalize_scope_label, migrate_legacy_presets,
    is_builtin_scope,
)
from bot_list_view import CHECK_ON, CHECK_OFF, FULL_COLUMNS, COMPACT_COLUMNS
from bot_roster import Bot
from pocketbot_launch import OFFICIAL_Q2_SKINS


class BotPresetTests(unittest.TestCase):
    def test_q2_official_seeded(self):
        with tempfile.TemporaryDirectory() as d:
            path = ensure_q2_official_preset(Path(d))
            self.assertTrue(path.is_file())
            self.assertEqual(path.name, 'Q2_Official_bots.cfg')
            self.assertEqual(path.parent.name, 'squad')
            bots = load_preset(Path(d), Q2_OFFICIAL_STEM)
            self.assertEqual(len(bots), len(OFFICIAL_Q2_SKINS))
            self.assertEqual({b.skin for b in bots}, set(OFFICIAL_Q2_SKINS))

    def test_scope_choices_order(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            ensure_q2_official_preset(root)
            save_preset(root, 'alpha_squad', [Bot('A', 'male/grunt', (3, 3, 3, 6, 0, 0), True)])
            choices = scope_choices(root)
            self.assertEqual(choices[0], SCOPE_BY_MODEL)
            self.assertEqual(choices[1], 'Q2_Official_bots.cfg')
            self.assertIn('alpha_squad_bots.cfg', choices)

    def test_role_folders_are_separate(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            save_preset(root, 'tmnt', [Bot('Leo', 'tmnt/leo', (3, 3, 3, 6, 0, 0), True)], role='rescue')
            self.assertIn('tmnt', list_preset_stems(root, 'rescue'))
            self.assertNotIn('tmnt', list_preset_stems(root, 'squad'))
            choices = scope_choices(root, 'rescue')
            self.assertEqual(choices[0], SCOPE_Q2_DEFAULTS)
            self.assertEqual(choices[1], SCOPE_BY_MODEL)
            self.assertIn('tmnt_bots.cfg', choices)
            self.assertTrue(is_builtin_scope(SCOPE_Q2_DEFAULTS))
            self.assertTrue(is_builtin_scope(SCOPE_BY_MODEL))
            self.assertFalse(is_builtin_scope('tmnt_bots.cfg'))
            save_preset(root, 'dm_pool', [
                Bot('Flak', 'male/flak', (3, 3, 3, 6, 0, 0), True),
                Bot('Grunt', 'male/grunt', (3, 3, 3, 6, 0, 0), False),
            ], role='match')
            match_choices = scope_choices(root, 'match')
            self.assertEqual(match_choices[0], SCOPE_BY_MODEL)
            self.assertIn('dm_pool_bots.cfg', match_choices)
            self.assertNotIn('tmnt_bots.cfg', match_choices)
            loaded = load_preset(root, 'dm_pool', 'match')
            self.assertEqual([b.enabled for b in loaded], [True, False])

    def test_save_load_rename_delete(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            bots = [Bot('Nova', 'female/athena', (4, 3, 3, 6, 0, 0), True)]
            save_preset(root, 'my_team', bots)
            self.assertIn('my_team', list_preset_stems(root))
            loaded = load_preset(root, 'my_team')
            self.assertEqual(loaded[0].name, 'Nova')
            rename_preset(root, 'my_team', 'renamed')
            self.assertEqual(stem_for_scope_label(root, 'renamed_bots.cfg'), 'renamed')
            delete_preset(root, 'renamed')
            self.assertNotIn('renamed', list_preset_stems(root))

    def test_stem_from_display(self):
        self.assertEqual(stem_from_display('My Squad'), 'My_Squad')
        self.assertEqual(stem_from_display('Q2_Official_bots.cfg'), 'Q2_Official')
        self.assertEqual(stem_from_display('alpha_bots.cfg'), 'alpha')
        with self.assertRaises(ValueError):
            stem_from_display('!!!')

    def test_display_name_is_cfg_filename(self):
        self.assertEqual(display_name_for_stem(Q2_OFFICIAL_STEM), 'Q2_Official_bots.cfg')
        self.assertEqual(display_name_for_stem('alpha_squad'), 'alpha_squad_bots.cfg')
        self.assertTrue(display_name_for_stem('x').endswith(PRESET_SUFFIX))

    def test_normalize_legacy_labels(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            ensure_q2_official_preset(root)
            self.assertEqual(normalize_scope_label(root, 'Q2 Official'), 'Q2_Official_bots.cfg')
            self.assertEqual(normalize_scope_label(root, 'q2_official'), 'Q2_Official_bots.cfg')
            self.assertEqual(normalize_scope_label(root, SCOPE_BY_MODEL), SCOPE_BY_MODEL)
            self.assertEqual(normalize_scope_label(root, None), 'Q2_Official_bots.cfg')
            self.assertEqual(
                normalize_scope_label(root, None, 'rescue'), SCOPE_Q2_DEFAULTS)
            self.assertEqual(
                normalize_scope_label(root, SCOPE_Q2_DEFAULTS, 'rescue'), SCOPE_Q2_DEFAULTS)
            self.assertEqual(
                normalize_scope_label(root, 'soldier', 'rescue'), SCOPE_Q2_DEFAULTS)

    def test_migrate_legacy_bot_cfg(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            folder = root / 'bot_presets'
            folder.mkdir()
            legacy = folder / f'q2_official{LEGACY_SUFFIX}'
            legacy.write_text('[bots]\n"Grunt" "male/grunt" 3 3 3 6 0 0\n', encoding='latin1')
            migrate_legacy_presets(root)
            self.assertFalse(legacy.exists())
            self.assertTrue((folder / 'squad' / 'Q2_Official_bots.cfg').is_file())

    def test_q2_official_bots_unique_names(self):
        names = [b.name for b in q2_official_bots()]
        self.assertEqual(len(names), len(set(names)))


class BotListConstantsTests(unittest.TestCase):
    def test_checkbox_glyphs(self):
        self.assertEqual(CHECK_ON, '☑')
        self.assertEqual(CHECK_OFF, '☐')

    def test_column_modes(self):
        self.assertIn('use', FULL_COLUMNS)
        self.assertIn('accuracy', FULL_COLUMNS)
        self.assertEqual(COMPACT_COLUMNS, ('use', 'name', 'skin'))


if __name__ == '__main__':
    unittest.main()
