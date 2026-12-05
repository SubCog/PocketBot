"""Tastyspleen pack path safety, extract targets, pak check, and resume."""
import io
import threading
import unittest
import zipfile
from pathlib import Path
from tempfile import TemporaryDirectory

from content_packs import (
    PACKS,
    ContentPack,
    ContentPackError,
    InstallCancelled,
    bytes_required,
    download_file,
    extract_zip,
    format_bytes,
    format_install_time,
    install_pak,
    is_hd_texture_pak_name,
    list_hd_texture_paks,
    lookup_install,
    observed_install,
    placed_path,
    remember_install,
    safe_member,
    set_hd_texture_pak_enabled,
)


class _Body:
    def __init__(self, status, body):
        self.status = status
        self._body = body

    def read(self, n):
        chunk = self._body[:n]
        self._body = self._body[n:]
        return chunk

    def __enter__(self):
        return self

    def __exit__(self, *_exc):
        return False


def _sample_zip() -> bytes:
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, 'w') as archive:
        archive.writestr('baseq2/maps/q2dm1.bsp', b'map')
        archive.writestr('xatrix/maps/extra.bsp', b'xmap')
        archive.writestr('baseq2/players/hidden.pcx', b'nope')
        archive.writestr('baseq2/maps/../../evil.txt', b'nope')
        archive.writestr('../evil.txt', b'nope')
    return buf.getvalue()


class InstallHistoryTests(unittest.TestCase):
    def test_history_is_kept_per_folder_and_destination(self):
        with TemporaryDirectory() as folder:
            root = Path(folder)
            history = {}
            remember_install(history, root, 'quake', 'maps', '2026-12-03T13:04:00')
            self.assertEqual(lookup_install(history, root, 'quake', 'maps'), '2026-12-03T13:04:00')
            self.assertEqual(lookup_install(history, root, 'pocketbot', 'maps'), '')
            self.assertEqual(format_install_time('2026-12-03T13:04:00'), 'December 3, 2026 at 1:04 PM')
            self.assertEqual(format_install_time('not-a-date'), 'not-a-date')

    def test_existing_files_count_as_a_previous_download(self):
        with TemporaryDirectory() as folder:
            root = Path(folder)
            pak = ContentPack('hires', 'Q2Max', 'q2max_hires_textures.pak', 4, 'pak', '', '')
            dest = root / 'pocketbot' / pak.filename
            dest.parent.mkdir()
            dest.write_bytes(b'PACK')
            self.assertTrue(observed_install(root, 'pocketbot', pak))
            self.assertEqual(observed_install(root, 'quake', pak), '')
            players = ContentPack('players', 'Player models', 'all-players.zip', 1, 'zip', 'players', '')
            models = root / 'baseq2' / 'players'
            models.mkdir(parents=True)
            for index in range(3):
                (models / f'm{index}').mkdir()
            self.assertEqual(observed_install(root, 'quake', players), '')
            for index in range(40):
                (models / f'extra{index}').mkdir()
            self.assertTrue(observed_install(root, 'quake', players))


class PathTests(unittest.TestCase):
    def test_pack_list_covers_the_downloads_page(self):
        self.assertEqual(
            [pack.filename for pack in PACKS],
            [
                'all-env.zip', 'all-maps.zip', 'all-players.zip', 'all-sound.zip',
                'all-textures.zip', 'q2max_hires_textures.pak',
            ],
        )
        self.assertEqual(format_bytes(1_721_065_482), '1.6 GB')
        self.assertEqual(format_bytes(810_106_543), '773 MB')

    def test_safe_member_keeps_mod_and_folder(self):
        self.assertEqual(
            safe_member('baseq2/players/amber/amber.pcx', 'players'),
            ('baseq2', Path('players') / 'amber' / 'amber.pcx'),
        )
        self.assertEqual(
            safe_member('XATRIX\\maps\\extra.bsp', 'maps'),
            ('XATRIX', Path('maps') / 'extra.bsp'),
        )

    def test_rejects_escape_and_wrong_folder(self):
        for name in (
            'baseq2/maps/../../evil.txt',
            '/baseq2/maps/abs.bsp',
            'C:/baseq2/maps/abs.bsp',
            'baseq2/players/hidden.pcx',
            'maps/q2dm1.bsp',
            '../evil.txt',
        ):
            self.assertIsNone(safe_member(name, 'maps'), name)

    def test_pocketbot_keeps_baseq2_only(self):
        root = Path('C:/Quake2')
        relative = Path('maps') / 'q2dm1.bsp'
        self.assertEqual(
            placed_path(root, 'baseq2', relative, False),
            root / 'baseq2' / 'maps' / 'q2dm1.bsp',
        )
        self.assertEqual(
            placed_path(root, 'baseq2', relative, True),
            root / 'pocketbot' / 'maps' / 'q2dm1.bsp',
        )
        self.assertIsNone(placed_path(root, 'xatrix', relative, True))

    def test_space_covers_download_and_installed_copy(self):
        self.assertEqual(bytes_required(100, 0), 200)
        self.assertEqual(bytes_required(100, 40), 160)


class ExtractTests(unittest.TestCase):
    def test_quake_folders_and_pocketbot_only(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            zip_path = root / 'maps.zip'
            zip_path.write_bytes(_sample_zip())
            quake = root / 'game'
            count = extract_zip(
                zip_path, quake, folder='maps', pocketbot_only=False,
                cancel=threading.Event(), progress=lambda *_: None,
            )
            self.assertEqual(count, 2)
            self.assertEqual((quake / 'baseq2' / 'maps' / 'q2dm1.bsp').read_bytes(), b'map')
            self.assertEqual((quake / 'xatrix' / 'maps' / 'extra.bsp').read_bytes(), b'xmap')
            self.assertFalse((quake / 'evil.txt').exists())
            self.assertFalse((quake / 'baseq2' / 'players' / 'hidden.pcx').exists())

            pocket = root / 'pocket'
            (pocket / 'pocketbot').mkdir(parents=True)
            count = extract_zip(
                zip_path, pocket, folder='maps', pocketbot_only=True,
                cancel=threading.Event(), progress=lambda *_: None,
            )
            self.assertEqual(count, 1)
            self.assertTrue((pocket / 'pocketbot' / 'maps' / 'q2dm1.bsp').is_file())
            self.assertFalse((pocket / 'xatrix').exists())

    def test_pak_must_be_a_pack_file(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / 'baseq2').mkdir()
            good = root / 'hires.pak'
            good.write_bytes(b'PACK' + b'\x00' * 8)
            dest = install_pak(good, root, pocketbot_only=False)
            self.assertEqual(dest, root / 'baseq2' / 'q2max_hires_textures.pak')
            self.assertFalse(good.exists())
            bad = root / 'nope.pak'
            bad.write_bytes(b'nope')
            with self.assertRaises(ContentPackError):
                install_pak(bad, root, pocketbot_only=True)


class HdTexturePakTests(unittest.TestCase):
    def test_name_filter_keeps_hires_and_skips_stock(self):
        self.assertTrue(is_hd_texture_pak_name('q2max_hires_textures.pak'))
        self.assertTrue(is_hd_texture_pak_name('custom-hi-res.pak'))
        self.assertFalse(is_hd_texture_pak_name('pak0.pak'))
        self.assertFalse(is_hd_texture_pak_name('kmq2_pak00.pk3'))
        self.assertFalse(is_hd_texture_pak_name('maps.pak'))

    def test_toggle_parks_and_restores_without_deleting(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            base = root / 'baseq2'
            pocket = root / 'pocketbot'
            base.mkdir()
            pocket.mkdir()
            payload = b'PACK' + b'\x00' * 8
            active = base / 'q2max_hires_textures.pak'
            active.write_bytes(payload)
            (pocket / 'other_hires.pak').write_bytes(payload)
            (base / 'pak0.pak').write_bytes(b'stock')

            listed = list_hd_texture_paks(root)
            self.assertEqual(
                [(pak.folder, pak.filename, pak.enabled) for pak in listed],
                [
                    ('baseq2', 'q2max_hires_textures.pak', True),
                    ('pocketbot', 'other_hires.pak', True),
                ],
            )

            parked = set_hd_texture_pak_enabled(root, 'baseq2', 'q2max_hires_textures.pak', False)
            self.assertFalse(parked.enabled)
            self.assertFalse(active.exists())
            self.assertEqual(parked.path.read_bytes(), payload)
            observed = ContentPack(
                'hires', 'Q2Max', 'q2max_hires_textures.pak', len(payload), 'pak', '', '',
            )
            self.assertTrue(observed_install(root, 'quake', observed))

            restored = set_hd_texture_pak_enabled(root, 'baseq2', 'q2max_hires_textures.pak', True)
            self.assertTrue(restored.enabled)
            self.assertTrue(active.is_file())
            self.assertEqual(active.read_bytes(), payload)


class DownloadTests(unittest.TestCase):
    def test_resume_appends_on_206_and_restarts_on_200(self):
        with TemporaryDirectory() as tmp:
            dest = Path(tmp) / 'pack.part'
            dest.write_bytes(b'abc')

            def ranged(request, timeout=0):
                self.assertIn('Range', request.headers)
                return _Body(206, b'def')

            download_file(
                'https://example.test/pack.zip', dest, expected_size=6,
                cancel=threading.Event(), progress=lambda *_: None, opener=ranged,
            )
            self.assertEqual(dest.read_bytes(), b'abcdef')
            dest.write_bytes(b'abc')

            def full(_request, timeout=0):
                return _Body(200, b'ABCDEF')

            download_file(
                'https://example.test/pack.zip', dest, expected_size=6,
                cancel=threading.Event(), progress=lambda *_: None, opener=full,
            )
            self.assertEqual(dest.read_bytes(), b'ABCDEF')

    def test_size_mismatch_and_cancel(self):
        with TemporaryDirectory() as tmp:
            dest = Path(tmp) / 'pack.part'
            with self.assertRaises(ContentPackError):
                download_file(
                    'https://example.test/pack.zip', dest, expected_size=8,
                    cancel=threading.Event(), progress=lambda *_: None,
                    opener=lambda *_a, **_k: _Body(200, b'short'),
                )
            cancel = threading.Event()

            def stop(_request, timeout=0):
                cancel.set()
                return _Body(200, b'12345678')

            with self.assertRaises(InstallCancelled):
                download_file(
                    'https://example.test/pack.zip', dest, expected_size=8,
                    cancel=cancel, progress=lambda *_: None, opener=stop,
                )


if __name__ == '__main__':
    unittest.main()
