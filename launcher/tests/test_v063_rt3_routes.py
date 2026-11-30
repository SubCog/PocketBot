"""Regression coverage for legacy ErrorUltra .rt3 route files."""
import tempfile
import unittest
import zipfile
from pathlib import Path
from core import Library, ROUTE_SUFFIXES, discover_route_files


class Rt3RouteDiscoveryTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name) / 'quake2'
        (self.root / 'ultra' / 'maps').mkdir(parents=True)
        (self.root / 'ultra' / 'routes').mkdir(parents=True)
        (self.root / 'eraser' / 'routes').mkdir(parents=True)

    def tearDown(self):
        self.tmp.cleanup()

    def test_rt3_is_supported_and_matched_with_maps(self):
        self.assertIn('.rt3', ROUTE_SUFFIXES)
        (self.root / 'ultra' / 'maps' / '0fear.bsp').write_bytes(b'placeholder')
        (self.root / 'ultra' / 'routes' / '0fear.rt3').write_bytes(b'original 2019 route')
        record = {m.name: m for m in Library(self.root / 'library.json').scan(self.root, 'ultra')}['0fear']
        self.assertTrue(any(x.endswith('0fear.rt3') for x in record.route_files))
        self.assertTrue(any(x.endswith('0fear.rt3') for x in record.route_active_files))

    def test_rt3_in_old_error_ultra_mod_is_elsewhere(self):
        (self.root / 'eraser' / 'routes' / '2fort5wf.RT3').write_bytes(b'old routes')
        matches = discover_route_files(self.root, 'ultra')
        self.assertTrue(any(name == '2fort5wf' and not active for name, _source, active in matches))

    def test_rt3_in_custom_folder(self):
        ext = Path(self.tmp.name) / 'old-collection'
        ext.mkdir()
        (ext / 'jstress.rt3').write_bytes(b'route')
        matches = discover_route_files(self.root, 'ultra', [ext])
        self.assertTrue(any(name == 'jstress' and not active for name, _source, active in matches))

    def test_rt3_in_pk3_archive(self):
        with zipfile.ZipFile(self.root / 'ultra' / 'bots.pk3', 'w') as zf:
            zf.writestr('routes/jslug.rt3', b'route data')
        matches = discover_route_files(self.root, 'ultra')
        self.assertTrue(any(name == 'jslug' and active and 'bots.pk3 :: routes/jslug.rt3' in source
                            for name, source, active in matches))

    def test_other_unknown_extensions_are_ignored(self):
        (self.root / 'ultra' / 'routes' / 'q2dm1.txt').write_bytes(b'not a route')
        matches = discover_route_files(self.root, 'ultra')
        self.assertFalse(any(name == 'q2dm1' for name, _source, _active in matches))

if __name__ == '__main__':
    unittest.main()
