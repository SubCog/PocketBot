"""Route file parsing and the choice to keep the richer copy."""
import struct
import unittest
import zipfile
from pathlib import Path
from tempfile import TemporaryDirectory

from route_sync import (
    RouteParseError,
    install_shared_route,
    local_route,
    parse_route,
    route_rank,
    rt3_from_rtz,
    safe_route_map,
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
