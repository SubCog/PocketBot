"""Unit tests for PocketBot campaign progress merge (v0.7.0)."""
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from loadouts_cfg import parse_loadouts
from pocketbot_progress import (
    empty_progress,
    format_best_stats,
    load_progress,
    map_record,
    merge_map_clear,
    progress_path,
    save_progress,
    unit_key_for_map,
)


SAMPLE_LOADOUTS = """# PocketBot per-map spawn loadouts

# Unit 1 — base
[base1]
health 100
carry 0
weapon blaster

[base2]
health 100
weapon shotgun

# Unit 2 — bunker
[bunk1]
health 100
carry 0
weapon shotgun
"""


def _clear_result(**overrides):
    base = {
        'schema': 1,
        'challenge_id': '0-pb-base1-1',
        'mode': 'coop',
        'map': 'base1',
        'end_reason': 'map_clear',
        'duration_sec': 200.0,
        'objectives': [
            {'id': 'map_clear', 'type': 'map_clear', 'status': 'pass'},
        ],
        'players': [
            {'name': 'Player', 'bot': False, 'deaths': 3, 'kills': 5},
        ],
        'extras': {
            'secrets_found': 1,
            'secrets_total': 2,
            'monster_kills': 8,
            'monsters_total': 12,
            'helpers_rescued': 1,
        },
        'unknown_top_level': {'ok': True},
    }
    base.update(overrides)
    return base


class UnitKeyTests(unittest.TestCase):
    def test_unit_key_from_loadouts(self):
        doc = parse_loadouts(SAMPLE_LOADOUTS)
        uid, title = unit_key_for_map(doc, 'base2')
        self.assertEqual(uid, '1')
        self.assertIn('Unit 1', title)
        uid2, title2 = unit_key_for_map(doc, 'bunk1')
        self.assertEqual(uid2, '2')
        self.assertIn('Unit 2', title2)


class MergeMapClearTests(unittest.TestCase):
    def test_merge_updates_best_duration_deaths_and_clears(self):
        progress = empty_progress()
        first = _clear_result(duration_sec=200.0)
        progress = merge_map_clear(
            progress, mod='PocketBot', unit_id='1', unit_title='Unit 1 — base',
            mapname='base1', result=first,
        )
        rec = map_record(progress, 'PocketBot', '1', 'base1')
        self.assertIsNotNone(rec)
        self.assertTrue(rec['cleared'])
        self.assertEqual(rec['plays'], 1)
        self.assertEqual(rec['clears'], 1)
        self.assertEqual(rec['best']['duration_sec'], 200.0)
        self.assertEqual(rec['best']['deaths'], 3)
        self.assertEqual(rec['best']['secrets_found'], 1)

        better = _clear_result(
            duration_sec=120.5,
            players=[{'name': 'Player', 'bot': False, 'deaths': 1, 'kills': 8}],
            extras={
                'secrets_found': 2,
                'secrets_total': 2,
                'monster_kills': 10,
                'monsters_total': 12,
                'helpers_rescued': 2,
            },
        )
        progress = merge_map_clear(
            progress, mod='PocketBot', unit_id='1', unit_title='Unit 1 — base',
            mapname='base1', result=better,
        )
        rec = map_record(progress, 'PocketBot', '1', 'base1')
        self.assertEqual(rec['plays'], 2)
        self.assertEqual(rec['clears'], 2)
        self.assertEqual(rec['best']['duration_sec'], 120.5)
        self.assertEqual(rec['best']['deaths'], 1)
        self.assertEqual(rec['best']['secrets_found'], 2)
        self.assertEqual(rec['best']['monster_kills'], 10)
        self.assertEqual(rec['best']['helpers_rescued'], 2)
        self.assertTrue(rec.get('last_clear'))

    def test_dll_extras_aliases(self):
        """pb_match_report.c uses monsters_killed / helpers_rescued_alive / human_deaths."""
        progress = empty_progress()
        result = _clear_result(
            players=[{'name': 'Player', 'bot': False, 'deaths': 9}],
            extras={
                'secrets_found': 1,
                'secrets_total': 3,
                'monsters_killed': 7,
                'monsters_total': 11,
                'helpers_rescued_alive': 2,
                'human_deaths': 1,
            },
        )
        progress = merge_map_clear(
            progress, mod='PocketBot', unit_id='1', unit_title='Unit 1',
            mapname='base1', result=result,
        )
        rec = map_record(progress, 'PocketBot', '1', 'base1')
        self.assertEqual(rec['best']['monster_kills'], 7)
        self.assertEqual(rec['best']['helpers_rescued'], 2)
        self.assertEqual(rec['best']['deaths'], 1)

    def test_continue_replaced_from_extras(self):
        progress = empty_progress()
        first = _clear_result(extras={
            'continue': {'inventory': {'shells': 10}, 'health': 80, 'weapons': ['blaster']},
        })
        progress = merge_map_clear(
            progress, mod='PocketBot', unit_id='1', unit_title='Unit 1',
            mapname='base1', result=first,
        )
        rec = map_record(progress, 'PocketBot', '1', 'base1')
        self.assertEqual(rec['continue']['health'], 80)

        second = _clear_result(
            duration_sec=90,
            players=[{'name': 'P', 'bot': False, 'deaths': 0}],
            extras={
                'continue': {'inventory': {'rockets': 5}, 'health': 100, 'weapons': ['rocket']},
            },
        )
        progress = merge_map_clear(
            progress, mod='PocketBot', unit_id='1', unit_title='Unit 1',
            mapname='base1', result=second,
        )
        rec = map_record(progress, 'PocketBot', '1', 'base1')
        self.assertEqual(rec['continue']['health'], 100)
        self.assertEqual(rec['continue']['weapons'], ['rocket'])
        self.assertNotIn('shells', rec['continue'].get('inventory') or {})

    def test_continue_from_top_level(self):
        progress = empty_progress()
        result = _clear_result(extras={})
        result['continue'] = {'health': 55, 'weapons': []}
        progress = merge_map_clear(
            progress, mod='PocketBot', unit_id='1', unit_title='Unit 1',
            mapname='base1', result=result,
        )
        rec = map_record(progress, 'PocketBot', '1', 'base1')
        self.assertEqual(rec['continue']['health'], 55)

    def test_unknown_fields_ok(self):
        progress = empty_progress()
        result = _clear_result(
            future_mode_bag={'lms': True},
            extras={'secrets_found': 0, 'brand_new_counter': 99},
        )
        progress = merge_map_clear(
            progress, mod='PocketBot', unit_id='1', unit_title='Unit 1',
            mapname='base1', result=result,
        )
        rec = map_record(progress, 'PocketBot', '1', 'base1')
        self.assertTrue(rec['cleared'])
        self.assertEqual(rec['best'].get('secrets_found'), 0)

    def test_fail_does_not_merge(self):
        progress = empty_progress()
        fail = _clear_result(
            end_reason='timelimit',
            objectives=[{'id': 'map_clear', 'type': 'map_clear', 'status': 'fail'}],
        )
        progress = merge_map_clear(
            progress, mod='PocketBot', unit_id='1', unit_title='Unit 1',
            mapname='base1', result=fail,
        )
        self.assertIsNone(map_record(progress, 'PocketBot', '1', 'base1'))

    def test_load_save_roundtrip(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            progress = merge_map_clear(
                empty_progress(), mod='PocketBot', unit_id='1', unit_title='Unit 1',
                mapname='base1', result=_clear_result(),
            )
            save_progress(root, progress)
            self.assertTrue(progress_path(root).is_file())
            again = load_progress(root)
            rec = map_record(again, 'PocketBot', '1', 'base1')
            self.assertTrue(rec['cleared'])

    def test_format_best_stats(self):
        text = format_best_stats({
            'cleared': True,
            'best': {'duration_sec': 102, 'deaths': 0, 'secrets_found': 1, 'secrets_total': 2},
        })
        self.assertIn('1:42', text)
        self.assertIn('†0', text)
        self.assertIn('S1/2', text)


if __name__ == '__main__':
    unittest.main()
