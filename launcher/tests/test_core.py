import os
import struct
import tempfile
import unittest
import zipfile
from pathlib import Path
from unittest.mock import patch
from core import (Library, LIBRARY_SCAN_REVISION, read_pak_map_names, write_launch_files,
                  make_launch_args, make_launch_config, LogInterpreter, replace_file,
                  arena_skill_level, arena_skill_label)

class CoreTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        (self.root / 'baseq2' / 'maps').mkdir(parents=True)
        (self.root / 'ultra' / 'routes').mkdir(parents=True)
        self.lib = Library(self.root / 'state.json')
    def tearDown(self): self.tmp.cleanup()

    def test_map_discovery_loose_pak_pk3_and_route(self):
        (self.root / 'baseq2' / 'maps' / 'q2dm1.bsp').write_bytes(b'small')
        (self.root / 'ultra' / 'routes' / 'q2dm1.rt2').write_bytes(b'routes')
        with zipfile.ZipFile(self.root / 'baseq2' / 'maps.pk3', 'w') as z:
            z.writestr('maps/coolmap.bsp', 'fake')
            z.writestr('maps/readme.txt', 'bad')
        header = b'PACK' + struct.pack('<ii', 12, 64)
        entry = b'maps/pak_map.bsp'.ljust(56,b'\x00') + struct.pack('<ii', 76, 2)
        (self.root / 'baseq2' / 'pak0.pak').write_bytes(header+entry+b'xx')
        records = self.lib.scan(self.root, 'ultra')
        self.assertEqual({r.name for r in records}, {'q2dm1','coolmap','pak_map'})
        self.assertEqual(self.lib.state['scan_revision'], LIBRARY_SCAN_REVISION)
        self.assertTrue(self.lib.state['scanned_root'])
        self.assertTrue(self.lib.record('q2dm1').route_files)
        self.assertEqual(read_pak_map_names(self.root / 'baseq2' / 'pak0.pak'), {'pak_map'})

    def test_replace_file_waits_out_a_sharing_violation(self):
        src = self.root / 'library.tmp'
        dst = self.root / 'library.json'
        src.write_text('new', encoding='utf-8')
        dst.write_text('old', encoding='utf-8')
        real = os.replace
        calls = {'n': 0}

        def flaky(a, b):
            calls['n'] += 1
            if calls['n'] < 3:
                err = OSError(13, 'locked')
                err.winerror = 32
                raise err
            real(a, b)

        with patch('core.os.replace', flaky), patch('core.time.sleep'):
            replace_file(src, dst)
        self.assertEqual(calls['n'], 3)
        self.assertEqual(dst.read_text(encoding='utf-8'), 'new')

    def test_preserves_map_history_and_backup(self):
        (self.root / 'ultra' / 'maps.txt').write_text('original\n')
        self.lib.mark_played('q2dm1')
        self.lib.mark_favorite('q2dm1')
        write_launch_files(self.root / 'ultra', ['q2dm1','coolmap'], {}, favorite_hotkey=True)
        self.assertEqual((self.root / 'ultra' / 'maps.txt').read_text(), 'original\n')
        self.assertEqual((self.root / 'ultra' / 'eu-mapqueue.txt').read_text(), 'q2dm1\ncoolmap\n')
        self.assertEqual(len(list((self.root / 'ultra').glob('maps.txt.backup-*'))), 0)
        self.assertIn('EU_LAUNCHER_FAVORITE', (self.root / 'ultra' / 'eu_launcher.cfg').read_text())
        self.assertTrue(Library(self.root / 'state.json').record('q2dm1').favorite)
        write_launch_files(self.root / 'ultra', ['q2dm1','coolmap'], {})
        self.assertEqual(len(list((self.root / 'ultra').glob('eu-mapqueue.txt.backup-*'))), 0)

    def test_launch_args_and_injection(self):
        args = make_launch_args(self.root / 'quake2.exe', 'ultra', {'mode':'Public dedicated'}, ['q2dm1'])
        self.assertEqual(args[-2:], ['+map','q2dm1'])
        self.assertIn('1', args)
        cfg = make_launch_config({'hostname':'safe";quit\nNO'})
        self.assertNotIn(';quit', cfg)
        self.assertNotIn('NO', cfg)
        self.assertIn('set hostname ""', make_launch_config({'hostname':''}))
        with self.assertRaises(ValueError):
            make_launch_args(self.root / 'quake2.exe','ultra',{},['q2dm1;quit'])

    def test_named_arena_skill_writes_the_level(self):
        self.assertEqual(arena_skill_level('2 — Hard'), 2)
        self.assertEqual(arena_skill_level('1'), 1)
        self.assertEqual(arena_skill_label(0), '0 — Easy')
        cfg = make_launch_config({'skill': '3 — Nightmare'})
        self.assertIn('set skill "3"', cfg)
        cfg = make_launch_config({'skill': '1'})
        self.assertIn('set skill "1"', cfg)

    def test_saved_registry_skips_a_rescan_until_the_game_folder_changes(self):
        (self.root / 'baseq2' / 'maps' / 'q2dm1.bsp').write_bytes(b'small')
        self.lib.scan(self.root, 'ultra')
        again = Library(self.root / 'state.json')
        self.assertEqual(again.registry_action(self.root), 'ready')
        self.assertEqual([rec.name for rec in again.saved_records()], ['q2dm1'])
        other = self.root / 'other'
        other.mkdir()
        self.assertEqual(again.registry_action(other), 'scan')

    def test_existing_library_is_adopted_without_a_revision(self):
        self.lib.state['maps']['q2dm1'] = {
            'name': 'q2dm1',
            'sources': [str(self.root / 'baseq2' / 'maps' / 'q2dm1.bsp')],
        }
        self.lib.save()
        again = Library(self.root / 'state.json')
        self.assertEqual(again.registry_action(self.root), 'stamp')
        again.adopt_registry(self.root)
        self.assertEqual(again.registry_action(self.root), 'ready')

    def test_empty_library_asks_for_a_scan(self):
        self.assertEqual(self.lib.registry_action(self.root), 'scan')

    def test_attach_route_updates_one_saved_map(self):
        (self.root / 'baseq2' / 'maps' / 'q2dm1.bsp').write_bytes(b'small')
        self.lib.scan(self.root, 'ultra')
        route = self.root / 'ultra' / 'routes' / 'q2dm1.rt3'
        route.write_bytes(b'not-a-route')
        self.assertTrue(self.lib.attach_route(route, active=True))
        saved = self.lib.record('q2dm1')
        self.assertIn(str(route), saved.route_files)
        self.assertIn(str(route), saved.route_active_files)
        self.assertFalse(self.lib.attach_route(self.root / 'ultra' / 'routes' / 'missing.rt3', active=True))

    def test_favorite_and_map_log(self):
        log = LogInterpreter({'q2dm1','q2dm2'}, 'q2dm1')
        self.assertEqual(log.read_line('EU_LAUNCHER_FAVORITE'), ('',None))
        self.assertEqual(log.read_line('SpawnServer: q2dm2'), ('map','q2dm2'))
        self.assertEqual(log.read_line('EU_LAUNCHER_FAVORITE'), ('favorite','q2dm2'))
        self.assertEqual(log.read_line('random text'), ('',None))

if __name__ == '__main__': unittest.main()
