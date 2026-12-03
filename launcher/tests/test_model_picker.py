"""CheckListPanel must stay responsive with large item counts."""
from __future__ import annotations

import tkinter as tk
import unittest

from bot_presets import SCOPE_BY_MODEL, SCOPE_Q2_DEFAULTS
from bot_roster import Bot
from model_picker import CheckListPanel
from pocketbot_tab import _clamp_role_pool, is_ctf_skin, MAX_SAVED_ROLE_SKINS, role_selected_count


class CheckListPanelTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.root = tk.Tk()
        cls.root.withdraw()

    @classmethod
    def tearDownClass(cls):
        cls.root.destroy()

    def test_large_list_rebuilds_without_checkbuttons(self):
        items = [f'model{i}/skin{i}' for i in range(2000)]
        panel = CheckListPanel(self.root, items=items, selected=set(items[:3]))
        self.root.update_idletasks()
        self.assertEqual(len(panel.selected_items()), 3)
        panel.set_selected(set(items[10:20]))
        self.assertEqual(len(panel.selected_items()), 10)
        panel._select_all()
        self.assertEqual(len(panel.selected_items()), 2000)
        panel._clear_all()
        self.assertEqual(len(panel.selected_items()), 0)
        # Treeview rows, not one widget per checkbox.
        self.assertEqual(len(panel._tree.get_children()), 2000)
        # No empty column-header band (Tk may report '' or '()').
        self.assertNotIn('headings', str(panel._tree.cget('show')))
        panel.destroy()

    def test_set_items_does_not_auto_select_all(self):
        panel = CheckListPanel(self.root, items=['a', 'b', 'c'], selected={'a'})
        panel.set_items(['a', 'b', 'c', 'd'], keep_selection=False)
        self.assertEqual(panel.selected_items(), set())
        panel.destroy()

    def test_filter_narrows_visible_keeps_hidden_selection(self):
        items = ['cyborg', 'male', 'female', 'cyborgx']
        panel = CheckListPanel(self.root, items=items, selected={'male', 'cyborg'})
        panel._filter_var.set('cyborg')
        self.root.update_idletasks()
        self.assertEqual(panel._visible, ['cyborg', 'cyborgx'])
        self.assertEqual(len(panel._tree.get_children()), 2)
        # Hidden selection stays put.
        self.assertEqual(panel.selected_items(), {'male', 'cyborg'})
        panel._select_all()
        self.assertEqual(panel.selected_items(), {'male', 'cyborg', 'cyborgx'})
        panel._clear_all()
        self.assertEqual(panel.selected_items(), {'male'})
        panel._clear_filter()
        self.assertEqual(panel._visible, items)
        panel.destroy()


class RolePoolClampTests(unittest.TestCase):
    def test_oversized_collapses_to_male(self):
        models = {f'm{i}' for i in range(500)}
        skins = {f'm{i}/s{j}' for i in range(100) for j in range(30)}
        self.assertGreater(len(skins), MAX_SAVED_ROLE_SKINS)
        m, s, hit = _clamp_role_pool(models, skins)
        self.assertTrue(hit)
        self.assertEqual(m, {'male'})
        self.assertEqual(s, {'male/grunt'})

    def test_small_pool_kept(self):
        m, s, hit = _clamp_role_pool({'male', 'female'}, {'male/grunt', 'female/athena'})
        self.assertFalse(hit)
        self.assertEqual(m, {'male', 'female'})

    def test_ctf_skin_detection(self):
        self.assertTrue(is_ctf_skin('alien/ctf_r'))
        self.assertTrue(is_ctf_skin('alien/ctf_b'))
        self.assertTrue(is_ctf_skin('male/CTF_Blue'))
        self.assertFalse(is_ctf_skin('alien/alien'))
        self.assertFalse(is_ctf_skin('male/grunt'))


class RoleSelectedCountTests(unittest.TestCase):
    def test_by_model_counts_skins_then_models(self):
        self.assertEqual(
            role_selected_count(SCOPE_BY_MODEL, {'male', 'female'}, {'male/grunt'}, []),
            1)
        self.assertEqual(
            role_selected_count(SCOPE_BY_MODEL, {'male', 'female'}, set(), []),
            2)
        self.assertEqual(role_selected_count(SCOPE_BY_MODEL, set(), set(), []), 0)

    def test_defaults_and_preset_roster(self):
        self.assertEqual(role_selected_count(SCOPE_Q2_DEFAULTS, set(), set(), []), 1)
        bots = [
            Bot('A', 'male/grunt', {}, True, 0),
            Bot('B', 'female/athena', {}, False, 0),
            Bot('C', 'cyborg/cyborg', {}, True, 0),
        ]
        self.assertEqual(role_selected_count('Q2 Official', set(), set(), bots), 2)


if __name__ == '__main__':
    unittest.main()
