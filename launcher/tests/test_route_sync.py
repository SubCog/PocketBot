"""Route file parsing and the choice to keep the richer copy."""
import base64
import os
import struct
import unittest
import zipfile
from pathlib import Path
from tempfile import TemporaryDirectory

from route_sync import (
    route_sync_line,
    RouteParseError,
    RouteSync,
    game_route_dirs,
    install_shared_route,
    local_route,
    parse_route,
    richer_local_route,
    route_rank,
    route_save_choice,
    route_upload_body,
    rt3_from_rtz,
    safe_route_map,
    save_route_dir,
)


def _min_route(nodes=2, coverage=40, version=14) -> bytes:
    out = bytearray()
    out += struct.pack('<i', version)
    if version >= 14:
        out += struct.pack('<4i2f3i', 4, 2, 6, 4, 1.0, 2.0, 10, 4, coverage)
    out += struct.pack('<i', -1)  # no flag paths
    out += struct.pack('<i', -99)  # teleporters
    out += struct.pack('<i', -99)  # plats
    if version > 12:
        out += struct.pack('<i', -99)  # buttons
    if version > 10:
        out += struct.pack('<i', -1)  # flags
    if version > 11:
        out += struct.pack('<i', -1)  # ctf items
    for index in range(nodes):
        out += struct.pack('<ii', index, -1)
        out += struct.pack('<3f', 0.0, 0.0, float(index))
        out += struct.pack('<f', 1.0)
        out += struct.pack('<3f', 0.0, 0.0, 0.0)
        out += struct.pack('<3f', -16.0, -16.0, -24.0)
        out += struct.pack('<3f', 16.0, 16.0, 32.0)
        out += struct.pack('<3f', 0.0, 0.0, 0.0)
        out += struct.pack('<i', 0)
        out += struct.pack('<b', 0)
        out += struct.pack('<h', -2)
        out += struct.pack('<b', -99)
    return bytes(out)


class RouteParseTests(unittest.TestCase):
    def test_version_14_counts_nodes_and_coverage(self):
        info = parse_route(_min_route(nodes=3, coverage=70))
        self.assertEqual(info.version, 14)
        self.assertEqual(info.nodes, 3)
        self.assertEqual(info.coverage, 70)

    def test_rejects_a_non_route(self):
        with self.assertRaises(RouteParseError):
            parse_route(b'<?php echo 1;')

    def test_more_nodes_beats_a_higher_claimed_coverage(self):
        thin = parse_route(_min_route(nodes=2, coverage=100))
        full = parse_route(_min_route(nodes=8, coverage=40))
        self.assertGreater(route_rank(full), route_rank(thin))

    def test_map_name_stays_a_single_file(self):
        self.assertEqual(safe_route_map('Q2DM1'), 'q2dm1')
        with self.assertRaises(RouteParseError):
            safe_route_map('../q2dm1')
        with self.assertRaises(RouteParseError):
            safe_route_map('q2dm1/evil')


class InstallTests(unittest.TestCase):
    def test_richer_download_replaces_and_sets_the_zip_aside(self):
        with TemporaryDirectory() as folder:
            routes = Path(folder)
            thin = _min_route(nodes=2, coverage=10)
            (routes / 'q2dm1.rt3').write_bytes(thin)
            packed = routes / 'q2dm1.rtz'
            with zipfile.ZipFile(packed, 'w') as bundle:
                bundle.writestr('q2dm1.rt3', thin)
            full = _min_route(nodes=6, coverage=80)
            self.assertEqual(install_shared_route(routes, 'Q2DM1', full), 'installed')
            self.assertEqual(parse_route((routes / 'q2dm1.rt3').read_bytes()).nodes, 6)
            self.assertFalse(packed.exists())
            self.assertTrue((routes / 'q2dm1.rtz.bak').is_file())
            self.assertEqual(rt3_from_rtz(routes / 'q2dm1.rtz.bak'), thin)

    def test_thinner_download_is_kept_off_disk(self):
        with TemporaryDirectory() as folder:
            routes = Path(folder)
            full = _min_route(nodes=6, coverage=80)
            (routes / 'q2dm1.rt3').write_bytes(full)
            thin = _min_route(nodes=2, coverage=100)
            self.assertEqual(install_shared_route(routes, 'q2dm1', thin), 'kept')
            _data, info = local_route(routes, 'q2dm1')
            self.assertEqual(info.nodes, 6)


class FolderChoiceTests(unittest.TestCase):
    def test_richer_of_two_folders_is_the_one_to_upload(self):
        with TemporaryDirectory() as folder:
            root = Path(folder)
            pocket, base = game_route_dirs(root)
            pocket.mkdir(parents=True)
            base.mkdir(parents=True)
            (pocket / 'q2dm1.rt3').write_bytes(_min_route(nodes=2, coverage=100))
            rich = _min_route(nodes=8, coverage=10)
            (base / 'q2dm1.rt3').write_bytes(rich)
            data, info = richer_local_route([pocket, base], 'Q2DM1')
            self.assertIsNotNone(info)
            self.assertEqual(info.nodes, 8)
            self.assertEqual(data, rich)
            self.assertEqual(route_save_choice(''), 'pocketbot')
            self.assertEqual(route_save_choice('baseq2'), 'baseq2')
            self.assertEqual(save_route_dir(root, 'pocketbot'), pocket)
            self.assertEqual(save_route_dir(root, 'quake'), base)

    def test_install_writes_only_the_chosen_folder(self):
        with TemporaryDirectory() as folder:
            root = Path(folder)
            pocket, base = game_route_dirs(root)
            pocket.mkdir(parents=True)
            base.mkdir(parents=True)
            thin = _min_route(nodes=2, coverage=10)
            (pocket / 'q2dm1.rt3').write_bytes(thin)
            with zipfile.ZipFile(pocket / 'q2dm1.rtz', 'w') as bundle:
                bundle.writestr('q2dm1.rt3', thin)
            other = _min_route(nodes=3, coverage=20)
            (base / 'q2dm1.rt3').write_bytes(other)
            (base / 'q2dm1.rtz').write_bytes(b'leave-me')
            full = _min_route(nodes=6, coverage=80)
            chosen = save_route_dir(root, 'pocketbot')
            self.assertEqual(install_shared_route(chosen, 'q2dm1', full), 'installed')
            self.assertEqual(parse_route((pocket / 'q2dm1.rt3').read_bytes()).nodes, 6)
            self.assertFalse((pocket / 'q2dm1.rtz').exists())
            self.assertEqual(rt3_from_rtz(pocket / 'q2dm1.rtz.bak'), thin)
            self.assertEqual((base / 'q2dm1.rt3').read_bytes(), other)
            self.assertEqual((base / 'q2dm1.rtz').read_bytes(), b'leave-me')

    def test_upload_body_is_base64_without_a_zero_byte(self):
        raw = _min_route()
        body = route_upload_body(raw)
        self.assertNotIn(0, body)
        self.assertEqual(base64.b64decode(body), raw)


class SessionRouteTests(unittest.TestCase):
    def test_only_files_written_after_launch_are_listed(self):
        with TemporaryDirectory() as tmp:
            folder = Path(tmp)
            old = folder / 'q2dm1.rt3'
            new = folder / 'q2dm2.rt3'
            old.write_bytes(b'old')
            new.write_bytes(b'new')
            os.utime(old, (1000, 1000))
            os.utime(new, (2000, 2000))
            sync = RouteSync(type('App', (), {'vars': {}, 'after': lambda *a, **k: None})())
            sync._session_dir = folder
            sync._session_mark = 1500
            names = {path.name for path in sync.session_route_files()}
            self.assertEqual(names, {'q2dm2.rt3'})
            sync._session_mark = 0
            self.assertEqual(sync.session_route_files(), [])


class SyncLineTests(unittest.TestCase):
    def test_progress_stays_on_the_syncing_line(self):
        self.assertEqual(route_sync_line(0, 216, '', True), 'Syncing routes, 0 of 216.')
        self.assertEqual(
            route_sync_line(4, 216, 'Synced q2dm1.', True),
            'Syncing routes, 4 of 216. Synced q2dm1.',
        )

    def test_a_finished_batch_says_it_finished(self):
        self.assertEqual(route_sync_line(216, 216, '', False), 'Route sync finished.')
        self.assertEqual(
            route_sync_line(1, 1, 'Could not download the route for q2dm1 (no response).', False),
            'Route sync finished. Could not download the route for q2dm1 (no response).',
        )


class RealRouteTests(unittest.TestCase):
    def test_installed_routes_parse(self):
        folder = Path(r'C:\Program Files (x86)\Steam\steamapps\common\Quake 2\pocketbot\routes')
        if not folder.is_dir():
            self.skipTest('no local route folder')
        seen = 0
        for path in folder.glob('*.rt3'):
            parse_route(path.read_bytes())
            seen += 1
            if seen >= 30:
                break
        self.assertGreater(seen, 0)


if __name__ == '__main__':
    unittest.main()
