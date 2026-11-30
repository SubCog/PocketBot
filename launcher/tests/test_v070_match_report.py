"""Unit tests for match_report parse/grade helpers (v0.7.0 CZ spike)."""
import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from match_report import (
    SCHEMA,
    RESULT_NAME,
    BRIEF_NAME,
    build_brief,
    clear_result,
    grade_objectives,
    make_challenge_id,
    objectives_for_cz_tile,
    read_result,
    result_matches,
    result_path,
    summarize_match_result,
    write_brief,
)


def _sample_result(**overrides):
    base = {
        'schema': SCHEMA,
        'challenge_id': '0-academy-1',
        'mode': 'dm',
        'map': 'q2dm1',
        'end_reason': 'fraglimit',
        'duration_sec': 120,
        'objectives': [
            {'id': 'kill', 'type': 'kill', 'status': 'pass', 'value': 10, 'progress': 10},
            {'id': 'death_limit', 'type': 'death_limit', 'status': 'pass', 'value': 5, 'progress': 2},
        ],
        'players': [
            {
                'name': 'Player',
                'bot': False,
                'team': 0,
                'score': 10,
                'kills': 10,
                'deaths': 2,
                'suicides': 0,
                'kill_streak_max': 4,
                'kill_streak_end': 2,
                'weapon_kills': {
                    'blaster': 1,
                    'shotgun': 3,
                    'railgun': 2,
                    'rocket': 4,
                    'other': 0,
                },
                'damage_dealt': 1400,
                'damage_taken': 600,
                'health_end': 87,
                'extras': {},
            }
        ],
        'extras': {'future_mode_note': 'ignored'},
        'unknown_top_level': True,
    }
    base.update(overrides)
    return base


class MatchReportGradeTests(unittest.TestCase):
    def test_grade_pass(self):
        self.assertEqual(grade_objectives(_sample_result()), 'Win')

    def test_grade_fail(self):
        result = _sample_result(objectives=[
            {'id': 'kill', 'type': 'kill', 'status': 'pass'},
            {'id': 'death_limit', 'type': 'death_limit', 'status': 'fail'},
        ])
        self.assertEqual(grade_objectives(result), 'Loss')

    def test_id_mismatch_returns_none(self):
        brief = build_brief(
            challenge_id='other-id',
            kind='objectives',
            map='q2dm1',
            fraglimit=10,
            timelimit=0,
            bot_num=3,
            objectives=objectives_for_cz_tile(10, 5),
        )
        self.assertIsNone(grade_objectives(_sample_result(), brief))

    def test_required_unknown_returns_none(self):
        result = _sample_result(objectives=[
            {'id': 'kill', 'type': 'kill', 'status': 'pass'},
            {'id': 'plant', 'type': 'plant', 'status': 'unknown'},
        ])
        self.assertIsNone(grade_objectives(result))

    def test_unknown_type_does_not_force_loss_when_optional(self):
        result = _sample_result(objectives=[
            {'id': 'kill', 'type': 'kill', 'status': 'pass'},
            {'id': 'death_limit', 'type': 'death_limit', 'status': 'pass'},
            {'id': 'plant', 'type': 'plant', 'status': 'unknown', 'required': False},
        ])
        self.assertEqual(grade_objectives(result), 'Win')

    def test_missing_required_defaults_true(self):
        result = _sample_result(objectives=[
            {'id': 'kill', 'type': 'kill', 'status': 'fail'},
        ])
        self.assertEqual(grade_objectives(result), 'Loss')

    def test_unknown_keys_ignored(self):
        result = _sample_result()
        self.assertIn('unknown_top_level', result)
        self.assertEqual(grade_objectives(result), 'Win')

    def test_weapon_kills_in_fixture(self):
        player = _sample_result()['players'][0]
        self.assertIn('shotgun', player['weapon_kills'])
        self.assertEqual(player['weapon_kills']['railgun'], 2)

    def test_result_matches(self):
        result = _sample_result()
        self.assertTrue(result_matches('0-academy-1', result))
        self.assertTrue(result_matches({'challenge_id': '0-academy-1'}, result))
        self.assertFalse(result_matches('nope', result))

    def test_make_challenge_id(self):
        cid = make_challenge_id(2, 'Academy — Frag and survive')
        self.assertTrue(cid.startswith('2-academy-frag-and-survive-'))

    def test_objectives_for_cz_tile(self):
        objs = objectives_for_cz_tile(10, 5)
        self.assertEqual(objs[0], {'id': 'kill', 'type': 'kill', 'value': 10})
        self.assertEqual(objs[1], {'id': 'death_limit', 'type': 'death_limit', 'value': 5})


class MatchReportRoundtripTests(unittest.TestCase):
    def test_clear_write_read_roundtrip(self):
        with tempfile.TemporaryDirectory() as tmp:
            mod_dir = Path(tmp)
            clear_result(mod_dir)
            self.assertIsNone(read_result(mod_dir))

            brief = build_brief(
                challenge_id='9-roundtrip-1',
                kind='objectives',
                map='q2dm1',
                fraglimit=10,
                timelimit=0,
                bot_num=3,
                objectives=objectives_for_cz_tile(10, 5),
            )
            write_brief(mod_dir, brief)
            self.assertTrue((mod_dir / BRIEF_NAME).is_file())

            # Incomplete / invalid JSON ignored
            (mod_dir / RESULT_NAME).write_text('{', encoding='utf-8')
            self.assertIsNone(read_result(mod_dir))
            (mod_dir / RESULT_NAME).write_text(json.dumps({'schema': 1}), encoding='utf-8')
            self.assertIsNone(read_result(mod_dir))

            payload = _sample_result(challenge_id='9-roundtrip-1')
            result_path(mod_dir).write_text(json.dumps(payload), encoding='utf-8')
            loaded = read_result(mod_dir)
            self.assertIsNotNone(loaded)
            self.assertTrue(result_matches(brief, loaded))
            self.assertEqual(grade_objectives(loaded, brief), 'Win')

            clear_result(mod_dir)
            self.assertIsNone(read_result(mod_dir))
            self.assertFalse(result_path(mod_dir).exists())


class MatchSummaryTests(unittest.TestCase):
    def test_cz_summary_is_short_and_graded_fields(self):
        text = summarize_match_result(_sample_result())
        self.assertIn('Ended: fraglimit', text)
        self.assertIn('Kills: pass (10/10)', text)
        self.assertIn('Deaths: pass (2, limit 5)', text)
        self.assertIn('Player: 10 frags, 2 deaths', text)
        self.assertNotIn('weapon_kills', text)
        self.assertLess(len(text), 800)

    def test_odd_payload_does_not_raise(self):
        text = summarize_match_result({
            'end_reason': 'fraglimit',
            'objectives': ['nope', {'type': 'kill', 'status': 'pass', 'value': '10', 'progress': 10}],
            'players': [{'name': 'A\x00', 'score': {'bad': 1}, 'deaths': 'x'}, {'name': 'B', 'score': 3, 'deaths': 1}],
        })
        self.assertIn('B: 3 frags, 1 deaths', text)
        self.assertIn('A: 0 frags, 0 deaths', text)

    def test_format_scores_skips_non_numeric(self):
        from challenge_campaign import ChallengeCampaign
        text = ChallengeCampaign.format_scores({'Late': 1, 'Lead': 10, 'Weird': {'kills': 4}, 'Nope': 'n/a'})
        self.assertTrue(text.startswith('Lead: 10'))
        self.assertIn('Late: 1', text)
        self.assertNotIn('Weird', text)
        self.assertNotIn('Nope', text)


if __name__ == '__main__':
    unittest.main()
