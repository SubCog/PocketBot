"""Single-instance helper smoke tests."""
import unittest

from single_instance import allow_multiple_requested, WINDOW_TITLE_PREFIX, MUTEX_NAME


class SingleInstanceTests(unittest.TestCase):
    def test_allow_multiple_flag(self):
        self.assertFalse(allow_multiple_requested([]))
        self.assertTrue(allow_multiple_requested(['--allow-multiple']))
        self.assertTrue(allow_multiple_requested(['--foo', '--allow-multiple']))

    def test_constants(self):
        self.assertTrue(WINDOW_TITLE_PREFIX.startswith('PocketBot'))
        self.assertIn('EraserUltraLauncher', MUTEX_NAME)


if __name__ == '__main__':
    unittest.main()
