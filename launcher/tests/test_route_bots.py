"""Route-file player count and the launcher's map-default bot option."""
import struct
import tempfile
import unittest
import zipfile
from pathlib import Path

from core import (
    ROUTE_POP_STRUCT,
    MapRecord,
    active_route_files,
    apply_map_default_bots,
    backup_active_routes,
    describe_route_coverage,
    effective_map_type,
    make_launch_config,
    route_default_bots,
    route_default_players,
    is_duel_count,
    route_player_count,
    newer_map_versions,
)


def _route_bytes(version, seconds=0.0, degree=4.0, items=200, spawns=40, ideal=2, bots=1):
    header = struct.pack('<i', version)
    if version < 14:
        return header + b'\x00' * 8
    block = ROUTE_POP_STRUCT.pack(ideal, max(1, ideal - 2), ideal + 2, bots, seconds, degree, items, spawns, 90)
    return header + block + b'\x00' * 4


class RouteDefaultBotsTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)

    def tearDown(self):
        self._tmp.cleanup()

    def test_base64_trip_is_32_players(self):
        self.assertEqual(route_player_count(12.506340980529785, 6.612817287445068, 207, 46), (32, 31))

    def test_one_room_map_is_three_players(self):
        # 4u2map10a: short trip, viewshed 9.8, six pads. The one-room floor
        # cuts it to 3 before the pad ceiling matters.
        self.assertEqual(route_player_count(4.197260856628418, 9.768656730651855, 39, 6), (3, 2))

    def test_amtal_is_six_players(self):
        # Just open of Base64, short trip. The half-viewshed fade cuts 12 down to 6.
        self.assertEqual(route_player_count(4.814720153808594, 7.010135173797607, 52, 16), (6, 5))

    def test_amoeba_is_five_players(self):
        # One shared room, a longer crossing than 4u2map10a.
        self.assertEqual(route_player_count(5.943274974822998, 8.349922180175781, 99, 22), (5, 4))

    def test_four_or_fewer_is_a_duel(self):
        self.assertTrue(is_duel_count(3))
        self.assertTrue(is_duel_count(4))
        self.assertFalse(is_duel_count(5))
        self.assertFalse(is_duel_count(0))

    def test_version_14_rt3_returns_bot_count(self):
        routes = self.root / 'routes'
        routes.mkdir()
        (routes / 'q2dm1.rt3').write_bytes(_route_bytes(14, seconds=12.0))
        self.assertEqual(route_default_bots(self.root, 'q2dm1'), 30)

    def test_zipped_route_and_old_version(self):
        routes = self.root / 'routes'
        routes.mkdir()
        (routes / 'old.rt3').write_bytes(_route_bytes(13, seconds=12.0, ideal=6, bots=5))
        self.assertIsNone(route_default_bots(self.root, 'old'))
        rtz = routes / 'q2dm8.rtz'
        with zipfile.ZipFile(rtz, 'w') as bundle:
            bundle.writestr('q2dm8.rt3', _route_bytes(14, seconds=4.6875, ideal=2, bots=1))
        self.assertEqual(route_default_bots(self.root, 'Q2DM8'), 11)

    def test_stale_player_count_is_rescored_from_the_trip(self):
        routes = self.root / 'routes'
        routes.mkdir()
        (routes / 'base64.rt3').write_bytes(_route_bytes(
            14, seconds=12.506340980529785, degree=6.612817287445068,
            items=207, spawns=46, ideal=5, bots=4))
        self.assertEqual(route_default_players([str(routes / 'base64.rt3')]), 32)
        self.assertEqual(route_default_bots(self.root, 'base64'), 31)

    def test_launch_config_flag_and_fallback(self):
        cfg = make_launch_config({'hostname': 'Match', 'map_default_bots': 1, 'bot_num': 7, 'bot_density': '1.5'})
        self.assertIn('set pb_map_bots "1"', cfg)
        self.assertIn('set pb_bot_density "1.5"', cfg)
        self.assertIn('set bot_num "7"', cfg)
        specified = make_launch_config({'hostname': 'Match', 'specify_bot_num': 1, 'bot_num': 7})
        self.assertIn('set pb_map_bots "0"', specified)

    def test_apply_replaces_bot_num_and_grows_maxclients(self):
        routes = self.root / 'routes'
        routes.mkdir()
        (routes / 'big.rt3').write_bytes(_route_bytes(
            14, seconds=12.506340980529785, degree=6.61, items=207, spawns=46, ideal=5, bots=4))
        settings = apply_map_default_bots(
            self.root, {'map_default_bots': 1, 'bot_num': 3, 'bot_free_clients': 2, 'maxclients': 8}, 'big')
        self.assertEqual(int(settings['bot_num']), 31)
        self.assertGreaterEqual(int(settings['maxclients']), 34)

    def test_queue_roster_fits_the_largest_map(self):
        routes = self.root / 'routes'
        routes.mkdir()
        (routes / 'small.rt3').write_bytes(_route_bytes(14, seconds=2.34375, degree=4, items=40, spawns=8))
        (routes / 'base64.rt3').write_bytes(_route_bytes(
            14, seconds=12.506340980529785, degree=6.612817287445068,
            items=207, spawns=46))
        settings = apply_map_default_bots(
            self.root,
            {'map_default_bots': 1, 'bot_num': 3, 'bot_free_clients': 2, 'maxclients': 12},
            'small', ['small', 'base64'])
        self.assertEqual(int(settings['bot_num']), 5)
        self.assertEqual(int(settings['roster_bots']), 31)
        self.assertGreaterEqual(int(settings['maxclients']), 34)

    def test_density_scales_each_maps_bot_count(self):
        routes = self.root / 'routes'
        routes.mkdir()
        (routes / 'small.rt3').write_bytes(_route_bytes(14, seconds=2.34375, degree=4, items=40, spawns=8))
        (routes / 'base64.rt3').write_bytes(_route_bytes(
            14, seconds=12.506340980529785, degree=6.612817287445068,
            items=207, spawns=46))
        settings = apply_map_default_bots(
            self.root,
            {'map_default_bots': 1, 'bot_num': 3, 'bot_density': '1.5',
             'bot_free_clients': 2, 'maxclients': 12},
            'small', ['small', 'base64'])
        self.assertEqual(int(settings['bot_num']), 8)
        self.assertEqual(int(settings['roster_bots']), 47)
        typed = apply_map_default_bots(
            self.root,
            {'specify_bot_num': 1, 'bot_num': 3, 'bot_density': '2'},
            'base64')
        self.assertEqual(int(typed['bot_num']), 3)
        self.assertNotIn('roster_bots', typed)
        missing = apply_map_default_bots(
            self.root, {'map_default_bots': 1, 'bot_num': 3}, 'missing')
        self.assertEqual(int(missing['bot_num']), 3)


class RoutePlayerFilterTests(unittest.TestCase):
    def test_active_score_beats_a_copy_elsewhere(self):
        root = Path(tempfile.mkdtemp())
        try:
            active = root / 'active.rt3'
            other = root / 'other.rt3'
            active.write_bytes(_route_bytes(14, seconds=2.34375))
            other.write_bytes(_route_bytes(14, seconds=4.6875))
            self.assertEqual(route_default_players([str(other), str(active)], [str(active)]), 6)
            old = root / 'old.rt3'
            old.write_bytes(_route_bytes(13, seconds=2.34375, ideal=6, bots=5))
            self.assertEqual(route_default_players([str(other), str(old)], [str(old)]), 12)
            self.assertEqual(route_default_players([str(old)], [str(old)]), 0)
        finally:
            import shutil
            shutil.rmtree(root, ignore_errors=True)

    def test_effective_type_uses_the_override(self):
        detected = MapRecord(name='q2dm1', map_type='Deathmatch')
        self.assertEqual(effective_map_type(detected), 'Deathmatch')
        corrected = MapRecord(name='q2dm1', map_type='Deathmatch', mode_override='CTF')
        self.assertEqual(effective_map_type(corrected), 'CTF')
        unknown = MapRecord(name='base1', map_type='Unknown')
        self.assertEqual(effective_map_type(unknown), 'Unknown')


class RouteCoverageTests(unittest.TestCase):
    def test_version_14_reports_items_and_spawn_pads(self):
        root = Path(tempfile.mkdtemp())
        try:
            path = root / 'aztec.rt3'
            path.write_bytes(_route_bytes(14, items=13, spawns=7))
            text = describe_route_coverage([str(path)], [str(path)])
            self.assertIn('Items linked: 90% of 13.', text)
            self.assertIn('Spawn pads: 7/7.', text)
        finally:
            import shutil
            shutil.rmtree(root, ignore_errors=True)

    def test_older_route_has_no_coverage(self):
        root = Path(tempfile.mkdtemp())
        try:
            path = root / 'old.rt3'
            path.write_bytes(_route_bytes(13))
            text = describe_route_coverage([str(path)])
            self.assertIn('older than version 14', text)
        finally:
            import shutil
            shutil.rmtree(root, ignore_errors=True)

    def test_backup_renames_the_mod_route_and_keeps_the_previous_backup(self):
        root = Path(tempfile.mkdtemp())
        try:
            routes = root / 'routes'
            routes.mkdir()
            original = routes / 'aztec.rtz'
            original.write_bytes(b'route')
            (routes / 'other.rtz').write_bytes(b'keep')
            (root / 'elsewhere' / 'routes').mkdir(parents=True)
            outside = root / 'elsewhere' / 'routes' / 'aztec.rtz'
            outside.write_bytes(b'library')
            moved = backup_active_routes(root, 'aztec')
            self.assertEqual(len(moved), 1)
            self.assertFalse(original.exists())
            self.assertTrue((routes / 'aztec.rtz.bak').is_file())
            self.assertEqual((routes / 'aztec.rtz.bak').read_bytes(), b'route')
            self.assertEqual((routes / 'other.rtz').read_bytes(), b'keep')
            self.assertEqual(outside.read_bytes(), b'library')
            self.assertEqual(active_route_files(root, 'aztec'), [])
            original.write_bytes(b'again')
            second = backup_active_routes(root, 'aztec')
            self.assertEqual(len(second), 1)
            self.assertTrue((routes / 'aztec.rtz.bak').is_file())
            self.assertEqual((routes / 'aztec.rtz.bak').read_bytes(), b'route')
            self.assertTrue(second[0][1].name.startswith('aztec.rtz.bak-'))
            self.assertFalse(original.exists())
        finally:
            import shutil
            shutil.rmtree(root, ignore_errors=True)


class OlderVersionTests(unittest.TestCase):
    def test_same_title_keeps_the_later_revision(self):
        replaced = newer_map_versions([
            ('4u2map8', 'Warehouse ]I[', 1072312),
            ('4u2map8a', 'Warehouse ]I[', 1237328),
            ('4u2map10a', 'Open Arena', 900000),
        ])
        self.assertEqual(replaced, {'4u2map8': '4u2map8a'})

    def test_different_titles_stay_in_the_list(self):
        replaced = newer_map_versions([
            ('angron2a', 'The Outer Compound', 3305520),
            ('angron2b', 'The Power installation', 2550980),
            ('q2dm2', "Tokay's Towers", 874096),
            ('q2dm2c', '', 1435428),
            ('dark010', 'Egyptian Rendezvous', 3497672),
            ('dark010_old', 'Space of Death', 1110100),
        ])
        self.assertEqual(replaced, {})

    def test_beta_suffix_is_the_older_copy(self):
        replaced = newer_map_versions([
            ('campgrounds', 'The Campgrounds [id Software/themuffinman]', 2221380),
            ('campgrounds_b1', 'The Campgrounds [BETA v1] [id Software/themuffinman]', 1720940),
            ('growlis', 'Interstellar - By GrOWL', 2621908),
            ('growlis_beta', 'Interstellar - By GrOWL', 2622172),
            ('ztndm3q2', "ztn's Blood Run", 536700),
            ('ztndm3q2_v2', "ztn's Blood Run", 537360),
        ])
        self.assertEqual(replaced['campgrounds_b1'], 'campgrounds')
        self.assertEqual(replaced['growlis_beta'], 'growlis')
        self.assertEqual(replaced['ztndm3q2'], 'ztndm3q2_v2')

    def test_a_tiny_file_does_not_become_the_current_version(self):
        replaced = newer_map_versions([
            ('gloom1', 'Gloom1', 1831800),
            ('gloom1b', 'Gloom1', 1360376),
            ('gloom1c', 'Gloom1', 318672),
        ])
        self.assertEqual(replaced['gloom1'], 'gloom1b')
        self.assertEqual(replaced['gloom1c'], 'gloom1b')
        self.assertNotIn('gloom1b', replaced)


if __name__ == '__main__':
    unittest.main()
