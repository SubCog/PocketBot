import unittest

from setup_history import (
    HISTORY_LIMIT,
    delete_preset,
    describe_snapshot,
    fingerprint,
    record_launch,
    save_preset,
)


def _snap(game='Freeze tag', maps=('q2dm1',), bots=1):
    return {
        'settings': {'game_type': game, 'mode': 'Listen server'},
        'queue': list(maps),
        'bots': {
            'match_scope': 'Named squad',
            'match_bots': [{'name': f'B{i}', 'enabled': True, 'attrs': (1, 2, 3)} for i in range(bots)],
            'match_model_bots': [],
            'match_models': [],
            'match_skins': [],
            'match_include_ctf': 0,
        },
    }


class SetupHistoryTests(unittest.TestCase):
    def test_repeat_stays_one_row_and_counts(self):
        first = record_launch([], _snap(), '2026-12-04T10:00:00')
        second = record_launch(first, _snap(), '2026-12-04T10:05:00')
        self.assertEqual(len(second), 1)
        self.assertEqual(second[0]['launches'], 2)
        self.assertEqual(second[0]['last_used'], '2026-12-04T10:05:00')
        self.assertEqual(second[0]['started'], '2026-12-04T10:00:00')

    def test_older_setup_returns_to_the_front_without_a_copy(self):
        history = record_launch([], _snap('Freeze tag'), 't1')
        history = record_launch(history, _snap('Capture the Flag'), 't2')
        history = record_launch(history, _snap('Freeze tag'), 't3')
        self.assertEqual(len(history), 2)
        self.assertEqual(history[0]['snapshot']['settings']['game_type'], 'Freeze tag')
        self.assertEqual(history[0]['launches'], 2)
        self.assertEqual(history[0]['last_used'], 't3')
        self.assertEqual(history[1]['snapshot']['settings']['game_type'], 'Capture the Flag')

    def test_keeps_fifty_unique(self):
        history = []
        for index in range(HISTORY_LIMIT + 5):
            history = record_launch(history, _snap(maps=(f'map{index}',)), f't{index}')
        self.assertEqual(len(history), HISTORY_LIMIT)
        self.assertEqual(history[0]['snapshot']['queue'], [f'map{HISTORY_LIMIT + 4}'])
        self.assertEqual(history[-1]['snapshot']['queue'], ['map5'])

    def test_legacy_rows_without_a_snapshot_are_dropped(self):
        legacy = [{'started': 'old', 'mode': 'Listen server', 'queue_size': 1}]
        history = record_launch(legacy, _snap(), 'now')
        self.assertEqual(len(history), 1)
        self.assertIn('snapshot', history[0])

    def test_tuple_attrs_become_json_lists(self):
        history = record_launch([], _snap(), 'now')
        attrs = history[0]['snapshot']['bots']['match_bots'][0]['attrs']
        self.assertEqual(attrs, [1, 2, 3])
        self.assertEqual(fingerprint(_snap()), history[0]['fingerprint'])

    def test_preset_replaces_the_same_name(self):
        presets = save_preset([], 'Friday', _snap(), 't1')
        presets = save_preset(presets, 'friday', _snap('Free-for-all'), 't2')
        self.assertEqual(len(presets), 1)
        self.assertEqual(presets[0]['name'], 'friday')
        self.assertEqual(presets[0]['snapshot']['settings']['game_type'], 'Free-for-all')
        self.assertEqual(delete_preset(presets, 'Friday'), [])

    def test_describe(self):
        game, maps, bots = describe_snapshot(_snap(maps=('q2dm1', 'q2dm8'), bots=3))
        self.assertEqual(game, 'Freeze tag')
        self.assertEqual(maps, 'q2dm1 +1')
        self.assertEqual(bots, '3 bots')


if __name__ == '__main__':
    unittest.main()
