"""KMQuake2 detection, downloads-page parsing, and safe extract."""
import io
import os
import stat
import threading
import unittest
import zipfile
from pathlib import Path
from tempfile import TemporaryDirectory

from kmquake2_setup import (
    FALLBACK_URL,
    KMQuake2Error,
    content_length,
    extract_engine,
    fetch_latest_build,
    find_kmquake2,
    latest_build,
    remove_obsolete_pk3,
    safe_member,
)


PAGE = '''
<a href="http://kmq2.toastednet.org/downloads/test_builds/kmquake2_020_update8_nightly_2023-05-27_win32_64.zip">new</a>
<a href="http://kmq2.toastednet.org/downloads/test_builds/kmquake2_020_update8_nightly_2022-09-26_win32_64.zip">old</a>
<a href="http://kmq2.toastednet.org/downloads/test_builds/kmquake2_020_update8_curl_libs.zip">libs</a>
'''


class _Body:
    def __init__(self, body, url, headers=None):
        self._body = body
        self._url = url
        self.headers = headers or {}

    def read(self, n=-1):
        if n < 0:
            n = len(self._body)
        chunk = self._body[:n]
        self._body = self._body[n:]
        return chunk

    def geturl(self):
        return self._url

    def __enter__(self):
        return self

    def __exit__(self, *_exc):
        return False


class SetupTests(unittest.TestCase):
    def test_prefers_64_bit_and_ignores_other_exes(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / 'quake2.exe').write_bytes(b'q')
            self.assertIsNone(find_kmquake2(root))
            (root / 'kmquake2.exe').write_bytes(b'32')
            self.assertEqual(find_kmquake2(root).name, 'kmquake2.exe')
            (root / 'kmquake2_x64.exe').write_bytes(b'64')
            self.assertEqual(find_kmquake2(root).name, 'kmquake2_x64.exe')

    def test_latest_link_is_the_first_win32_64_zip(self):
        url, date = latest_build(PAGE)
        self.assertEqual(date, '2023-05-27')
        self.assertTrue(url.endswith('2023-05-27_win32_64.zip'))
        with self.assertRaises(KMQuake2Error):
            latest_build('<html>no builds</html>')

    def test_page_failure_uses_the_known_build(self):
        def boom(_request, timeout=0):
            raise OSError('offline')

        self.assertEqual(fetch_latest_build(boom), (FALLBACK_URL, '2023-05-27'))

    def test_content_length_refuses_other_hosts(self):
        with self.assertRaises(KMQuake2Error):
            content_length('https://example.test/kmquake2.zip')

    def test_safe_member_rejects_escape(self):
        self.assertEqual(safe_member('kmquake2_x64.exe'), Path('kmquake2_x64.exe'))
        self.assertEqual(safe_member('baseq2/kmq2_pak00.pk3'), Path('baseq2') / 'kmq2_pak00.pk3')
        self.assertIsNone(safe_member('../evil.txt'))
        self.assertIsNone(safe_member('/kmquake2.exe'))
        self.assertIsNone(safe_member('docs/'))

    def test_extract_installs_the_engine_and_removes_old_pk3s(self):
        buf = io.BytesIO()
        with zipfile.ZipFile(buf, 'w') as archive:
            archive.writestr('kmquake2.exe', b'32')
            archive.writestr('kmquake2_x64.exe', b'64')
            archive.writestr('baseq2/kmq2_pak00.pk3', b'pak')
            archive.writestr('steam_wrapper/quake2.exe', b'wrap')
            archive.writestr('../evil.txt', b'nope')
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / 'baseq2').mkdir()
            (root / 'baseq2' / 'kmquake2.pk3').write_bytes(b'old')
            (root / 'baseq2' / 'kmquake2_extras.pk3').write_bytes(b'old')
            zip_path = root / 'build.zip'
            zip_path.write_bytes(buf.getvalue())
            removed = remove_obsolete_pk3(root)
            engine = extract_engine(
                zip_path, root, cancel=threading.Event(), progress=lambda *_: None,
            )
            self.assertEqual(removed, ['kmquake2.pk3', 'kmquake2_extras.pk3'])
            self.assertEqual(engine.name, 'kmquake2_x64.exe')
            self.assertEqual((root / 'kmquake2_x64.exe').read_bytes(), b'64')
            self.assertEqual((root / 'baseq2' / 'kmq2_pak00.pk3').read_bytes(), b'pak')
            self.assertEqual((root / 'steam_wrapper' / 'quake2.exe').read_bytes(), b'wrap')
            self.assertFalse((root.parent / 'evil.txt').exists())
            self.assertFalse((root / 'baseq2' / 'kmquake2.pk3').exists())

    def test_extract_replaces_a_read_only_leftover(self):
        buf = io.BytesIO()
        with zipfile.ZipFile(buf, 'w') as archive:
            archive.writestr('kmquake2_x64.exe', b'64')
            archive.writestr('gnu.txt', b'new license')
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / 'baseq2').mkdir()
            leftover = root / 'gnu.txt'
            leftover.write_bytes(b'old')
            os.chmod(leftover, stat.S_IREAD)
            zip_path = root / 'build.zip'
            zip_path.write_bytes(buf.getvalue())
            skipped: list[str] = []
            engine = extract_engine(
                zip_path, root, cancel=threading.Event(), progress=lambda *_: None,
                skipped=skipped,
            )
            self.assertEqual(engine.name, 'kmquake2_x64.exe')
            self.assertEqual(leftover.read_bytes(), b'new license')
            self.assertEqual(skipped, [])

    def test_extract_skips_one_file_that_cannot_be_replaced(self):
        buf = io.BytesIO()
        with zipfile.ZipFile(buf, 'w') as archive:
            archive.writestr('kmquake2_x64.exe', b'64')
            archive.writestr('gnu.txt', b'license')
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / 'baseq2').mkdir()
            # A directory where the zip expects a file cannot be overwritten.
            (root / 'gnu.txt').mkdir()
            zip_path = root / 'build.zip'
            zip_path.write_bytes(buf.getvalue())
            skipped: list[str] = []
            engine = extract_engine(
                zip_path, root, cancel=threading.Event(), progress=lambda *_: None,
                skipped=skipped,
            )
            self.assertEqual(engine.name, 'kmquake2_x64.exe')
            self.assertEqual((root / 'kmquake2_x64.exe').read_bytes(), b'64')
            self.assertEqual(skipped, ['gnu.txt'])
            self.assertTrue((root / 'gnu.txt').is_dir())


if __name__ == '__main__':
    unittest.main()
