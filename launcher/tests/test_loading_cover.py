"""Spinner covers stay up until a list has been read."""
from __future__ import annotations

import tempfile
import tkinter as tk
import unittest
from pathlib import Path

from loading_cover import LoadingCover
from pocketbot_tab import read_mod_files


class LoadingCoverTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.root = tk.Tk()
        cls.root.withdraw()

    @classmethod
    def tearDownClass(cls):
        cls.root.destroy()

    def test_cover_hides_the_list_until_dismissed(self):
        host = tk.Frame(self.root, width=220, height=140)
        host.pack()
        host.pack_propagate(False)
        cover = LoadingCover(host, 'Loading maps…')
        self.root.update_idletasks()
        self.assertEqual(cover.frame.winfo_manager(), '')
        cover.show()
        self.root.update_idletasks()
        self.assertEqual(cover.frame.winfo_manager(), 'place')
        self.assertEqual(cover._label.cget('text'), 'Loading maps…')
        cover.show('Loading skins…')
        self.assertEqual(cover._label.cget('text'), 'Loading skins…')
        self.assertIsNotNone(cover._after)
        cover.hide()
        self.root.update_idletasks()
        self.assertEqual(cover.frame.winfo_manager(), '')
        self.assertIsNone(cover._after)
        host.destroy()

    def test_read_mod_files_returns_campaign_maps(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            mod = root / 'pocketbot'
            mod.mkdir()
            (mod / 'loadouts.cfg').write_text(
                '[base1]\nhealth 100\nweapon shotgun\n', encoding='utf-8')
            doc, rescue, skins = read_mod_files(root, 'pocketbot')
        self.assertEqual(doc.all_maps(), ['base1'])
        self.assertEqual(rescue, set())
        self.assertEqual(skins, [])


if __name__ == '__main__':
    unittest.main()
