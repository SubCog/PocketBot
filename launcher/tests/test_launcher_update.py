"""GitHub release checks and the files an update is allowed to write."""
import tempfile
import unittest
import zipfile
from pathlib import Path

from launcher_update import (
    UpdateError, allowed_download_url, extract_release, parse_version,
    release_from_api, safe_release_member, should_offer, updater_script,
)


def _release(**overrides):
    payload = {
        'tag_name': 'v0.8.0',
        'draft': False,
        'prerelease': False,
        'body': 'Notes',
        'assets': [{
            'name': 'PocketBot-Windows-0.8.0.zip',
            'browser_download_url': (
                'https://github.com/SubCog/PocketBot/releases/download/'
                'v0.8.0/PocketBot-Windows-0.8.0.zip'
            ),
            'size': 1200,
        }],
    }
    payload.update(overrides)
    return payload


class VersionTests(unittest.TestCase):
    def test_parse_and_compare(self):
        self.assertEqual(parse_version('v0.7.2'), (0, 7, 2))
        self.assertEqual(parse_version('0.10.0\n'), (0, 10, 0))
        self.assertIsNone(parse_version('0.7'))
        self.assertTrue(should_offer('0.7.2', '0.8.0'))
        self.assertFalse(should_offer('0.7.2', '0.7.2'))
        self.assertFalse(should_offer('0.7.2', '0.7.1'))
        self.assertFalse(should_offer('0.7.2', '0.8.0', skipped='0.8.0'))
        self.assertTrue(should_offer('0.7.2', '0.8.1', skipped='0.8.0'))


class ReleaseDocumentTests(unittest.TestCase):
    def test_accepts_the_windows_zip(self):
        offer = release_from_api(_release())
        self.assertIsNotNone(offer)
        self.assertEqual(offer.version, '0.8.0')
        self.assertEqual(offer.size, 1200)
        self.assertTrue(allowed_download_url(offer.url, offer.version))

    def test_rejects_other_hosts_and_unfinished_releases(self):
        other = _release()
        other['assets'][0]['browser_download_url'] = 'https://example.com/PocketBot-Windows-0.8.0.zip'
        self.assertIsNone(release_from_api(other))
        self.assertIsNone(release_from_api(_release(prerelease=True)))
        self.assertIsNone(release_from_api(_release(draft=True)))
        self.assertFalse(allowed_download_url(
            'https://github.com/SubCog/PocketBot/releases/download/v0.8.0/other.zip', '0.8.0'))


class RestartScriptTests(unittest.TestCase):
    def test_restart_forgets_the_old_unpack_folder(self):
        script = updater_script(Path('C:/stage'), Path('C:/game'), 42)
        self.assertIn('function Start-Clean', script)
        self.assertIn("Remove-Item -Path \"Env:$name\"", script)
        self.assertIn('_PYI_APPLICATION_HOME_DIR', script)
        self.assertIn("$env:PYINSTALLER_RESET_ENVIRONMENT = '1'", script)
        self.assertEqual(script.count('Start-Process'), 1)


class ExtractTests(unittest.TestCase):
    def test_installs_launcher_files_and_skips_escape_paths(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            archive = root / 'release.zip'
            with zipfile.ZipFile(archive, 'w') as zipped:
                zipped.writestr('PocketBot_Launcher.exe', b'x' * 1200)
                zipped.writestr('VERSION', '0.8.0\n')
                zipped.writestr('pocketbot/kmq2gamex64.dll', b'dll')
                zipped.writestr('baseq2/players/amber/tris.md2', b'model')
                zipped.writestr('../outside.txt', b'nope')
                zipped.writestr('pocketbot/../../outside.txt', b'nope')
                zipped.writestr('kmquake2.exe', b'nope')
            stage = root / 'stage'
            extract_release(archive, stage, '0.8.0')
            self.assertTrue((stage / 'PocketBot_Launcher.exe').is_file())
            self.assertEqual((stage / 'VERSION').read_text(encoding='utf-8').strip(), '0.8.0')
            self.assertTrue((stage / 'pocketbot' / 'kmq2gamex64.dll').is_file())
            self.assertTrue((stage / 'baseq2' / 'players' / 'amber' / 'tris.md2').is_file())
            self.assertFalse((root / 'outside.txt').exists())
            self.assertFalse((stage / 'kmquake2.exe').exists())
            self.assertIsNone(safe_release_member('../outside.txt'))
            self.assertIsNone(safe_release_member('pak0.pak'))

    def test_refuses_a_zip_for_a_different_version(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            archive = root / 'release.zip'
            with zipfile.ZipFile(archive, 'w') as zipped:
                zipped.writestr('PocketBot_Launcher.exe', b'x' * 1200)
                zipped.writestr('VERSION', '0.7.1\n')
            with self.assertRaises(UpdateError):
                extract_release(archive, root / 'stage', '0.8.0')


if __name__ == '__main__':
    unittest.main()
