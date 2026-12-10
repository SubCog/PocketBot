"""Widget checks for the arsenal toggle and game-type sentence."""
import unittest

import tkinter as tk

from core import Library
import pocketbot_tab


def _walk(widget):
    yield widget
    for child in widget.winfo_children():
        yield from _walk(child)


def _under(widget, ancestor) -> bool:
    current = widget
    while current is not None:
        if current == ancestor:
            return True
        current = getattr(current, 'master', None)
    return False


def _label_texts(root) -> list[str]:
    texts = []
    for widget in _walk(root):
        if widget.winfo_class() not in ('Label', 'TLabel'):
            continue
        try:
            texts.append(str(widget.cget('text')))
        except tk.TclError:
            pass
    return texts


class ArsenalUiTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        original_save = Library.save
        original_prefs = pocketbot_tab.save_prefs
        Library.save = lambda self, *args, **kwargs: None
        pocketbot_tab.save_prefs = lambda *args, **kwargs: None
        try:
            from launcher import Launcher
            cls.app = Launcher()
        finally:
            Library.save = original_save
            pocketbot_tab.save_prefs = original_prefs
        cls.app.lib.save = lambda *args, **kwargs: None
        cls.app.pocketbot_tab.save_prefs = lambda *args, **kwargs: None
        try:
            pending = cls.app.tk.call('after', 'info')
        except tk.TclError:
            pending = ()
        for item in pending:
            try:
                cls.app.after_cancel(item)
            except tk.TclError:
                pass

    @classmethod
    def tearDownClass(cls):
        try:
            cls.app.destroy()
        except tk.TclError:
            pass

    def test_game_type_sentence_follows_the_selection(self):
        expected = {
            'Free-for-all deathmatch': 'Everyone fights everyone.',
            'Capture the Flag': 'Two teams. Maps should contain both flag entities.',
            'Crate deathmatch': (
                'Everyone is a crate. Stand still and you blend in. Bots hide, and they notice you when you move or shoot. '
                'cratedm1 is added to the front of the queue. Other deathmatch maps get extra crates.'
            ),
            'Freeze tag': (
                'Two teams on a deathmatch map. Downed players stay frozen until a teammate touches them. '
                'Friendly fire is off.'
            ),
        }
        for mode, sentence in expected.items():
            self.app.vars['game_type'].set(mode)
            self.assertEqual(self.app._game_type_help.cget('text'), sentence)
        blob = '\n'.join(_label_texts(self.app))
        self.assertNotIn('turns ctf', blob.lower())
        self.assertIn('Friendly fire is off.', self.app._game_type_help.cget('text'))

    def test_arsenal_toggle_instagib_and_page_visibility(self):
        labels = set(self.app.arsenal_buttons)
        self.assertEqual(labels, {'Default Arsenal', 'Customize Arsenal', 'Single-weapon'})
        self.assertEqual(
            self.app._instagib_check.master,
            self.app.arsenal_buttons['Default Arsenal'].master,
        )
        self.assertEqual(str(self.app._instagib_check.cget('text')), 'Instagib')
        blob = '\n'.join(_label_texts(self.app))
        self.assertNotIn('Weapon rules', blob)
        self.assertNotIn('Enable custom gameplay settings', blob)
        self.assertNotIn('My balanced starters =', blob)
        self.assertNotIn('using the weapon rules above', blob)
        self.assertNotIn('One hit kills', blob)
        self.assertNotIn('starts with runes off', blob)

        def shown(widget) -> bool:
            return bool(widget.winfo_manager())

        self.app.vars['weapon_mode'].set('Default Arsenal')
        self.assertFalse(shown(self.app._arsenal_custom))
        self.assertFalse(shown(self.app._onegun_box))
        self.assertTrue(shown(self.app._instagib_check))

        self.app.vars['weapon_mode'].set('Customize Arsenal')
        self.app._select_mode('eraser', prompt=False)
        self.app.eraser_tabs.select(self.app.lithium_tab)
        body = self.app.balance_tab.master
        for child in body.winfo_children():
            info = child.grid_info()
            if info.get('row') == '0' and info.get('column') == '1':
                child.grid_forget()
        self.app.balance_tab.grid(row=0, column=1, sticky='nsew')
        self.app.update_idletasks()
        self.assertTrue(shown(self.app._arsenal_custom))
        self.assertTrue(shown(self.app._save_preset_button))
        self.assertTrue(shown(self.app._load_preset_button))
        notebook = self.app.balance_tabs
        last_index = len(notebook.tabs()) - 1
        hits = []
        for y in range(0, 80):
            for x in range(0, notebook.winfo_width(), 3):
                try:
                    if notebook.index(f'@{x},{y}') == last_index:
                        hits.append((x, y))
                except tk.TclError:
                    pass
        self.assertTrue(hits, 'weapon tabs have no visible bounds')
        tab_right = max(x for x, _y in hits)
        tab_top = min(y for _x, y in hits)
        tab_bottom = max(y for _x, y in hits)
        save = self.app._save_preset_button
        load = self.app._load_preset_button
        origin_x = notebook.winfo_rootx()
        origin_y = notebook.winfo_rooty()
        save_x = save.winfo_rootx() - origin_x
        save_mid = save.winfo_rooty() - origin_y + save.winfo_height() / 2
        load_right = load.winfo_rootx() - origin_x + load.winfo_width()
        self.assertGreaterEqual(save_x, tab_right - 2)
        self.assertLess(abs(save_mid - (tab_top + tab_bottom) / 2), 8)
        self.assertGreater(load.winfo_rootx(), save.winfo_rootx())
        self.assertLess(notebook.winfo_width() - load_right, 20)
        self.assertFalse(shown(self.app._onegun_box))
        tabs = [self.app.balance_tabs.tab(i, 'text') for i in range(self.app.balance_tabs.index('end'))]
        self.assertIn(' WEAPON ROSTER ', tabs)
        self.assertIn(' START AMMO ', tabs)
        self.assertNotIn(' HEALTH & SAFETY ', tabs)
        self.assertNotIn(' RESPAWN TIMERS ', tabs)

        self.app.vars['weapon_mode'].set('Single-weapon')
        self.assertTrue(shown(self.app._onegun_box))
        self.assertFalse(shown(self.app._arsenal_custom))
        self.assertTrue(self.app.onegun_choice.winfo_exists())

    def test_health_and_respawn_live_on_arena_other_only(self):
        titles = [
            widget for widget in _walk(self.app)
            if widget.winfo_class() == 'Label' and str(widget.cget('text')) in {
                'Health & safety', 'Item respawn',
            }
        ]
        self.assertEqual(sorted(str(widget.cget('text')) for widget in titles),
                         ['Health & safety', 'Item respawn'])
        for widget in titles:
            self.assertTrue(_under(widget, self.app.lithium_tab))
            self.assertFalse(_under(widget, self.app.pocketbot_tabs))
            self.assertFalse(_under(widget, self.app.balance_tabs))

    def test_load_preset_menu_keeps_the_builtin_balance_presets(self):
        captured = {}

        class CaptureMenu(tk.Menu):
            def __init__(self, *args, **kwargs):
                super().__init__(*args, **kwargs)
                captured['menu'] = self

            def tk_popup(self, *args, **kwargs):
                return None

            def grab_release(self):
                return None

        import launcher
        original = launcher.tk.Menu
        launcher.tk.Menu = CaptureMenu
        try:
            self.app._load_balance_preset_menu()
        finally:
            launcher.tk.Menu = original
        menu = captured['menu']
        labels = []
        last = menu.index('end')
        for index in range(last + 1):
            if menu.type(index) == 'separator':
                continue
            labels.append(menu.entrycget(index, 'label'))
        self.assertEqual(labels[:3], [
            'My balanced starters',
            'Repair weapon roster',
            'Reset balance to 0.48 reference',
        ])


    def test_skill_clients_hotkey_and_redundant_titles(self):
        from core import ARENA_SKILL_LABELS

        bot_labels = _label_texts(self.app.bot_tab)
        self.assertIn('DEATHMATCH BOT SKILL', bot_labels)
        self.assertNotIn('BOT SKILL (0–3)', bot_labels)
        self.assertNotIn('RESERVED HUMAN SLOTS', bot_labels)
        server_labels = _label_texts(self.app.settings_tab)
        self.assertIn('SERVER', server_labels)
        self.assertNotIn('PLAY MODE', server_labels)
        self.assertIn('MAX CLIENTS', server_labels)
        self.assertIn('RESERVED FOR HUMANS', server_labels)
        self.assertIn('Press', server_labels)
        self.assertIn('to favorite a map during gameplay', server_labels)
        self.assertNotIn('In-game favorite hotkey (experimental)', server_labels)
        self.assertNotIn('FAVORITE KEY', server_labels)
        self.assertNotIn('GAME / PLAYER SETTINGS', _label_texts(self.app.game_tab))
        all_labels = _label_texts(self.app)
        self.assertNotIn('HOOK', all_labels)
        self.assertIn('HOOK HEAD', all_labels)
        self.assertNotIn('Grappling hook', all_labels)
        self.assertNotIn('General', all_labels)
        self.assertNotIn('Runes', all_labels)
        found = False
        for widget in _walk(self.app.bot_tab):
            if widget.winfo_class() != 'TCombobox':
                continue
            values = widget.cget('values')
            if '0 — Easy' in values:
                found = True
                self.assertEqual(tuple(values), ARENA_SKILL_LABELS)
        self.assertTrue(found)
        campaign = _label_texts(self.app.pocketbot_tabs)
        self.assertIn('Squad skill', campaign)
        self.assertIn('Rescue skill', campaign)
        self.assertIn('Enemy skill', campaign)
        self.assertIn('Reserved for humans', campaign)
        self.assertIn('Max clients (2–64)', campaign)

    def test_loadout_buttons_sit_in_the_map_loadout_box(self):
        buttons = [
            widget for widget in _walk(self.app.pocketbot_tabs)
            if widget.winfo_class() == 'TButton'
            and str(widget.cget('text')) in {'Load loadouts.cfg', 'Save loadouts.cfg'}
        ]
        self.assertEqual(
            sorted(str(widget.cget('text')) for widget in buttons),
            ['Load loadouts.cfg', 'Save loadouts.cfg'],
        )
        for button in buttons:
            labels = [
                str(child.cget('text')) for child in button.master.winfo_children()
                if child.winfo_class() == 'Label'
            ]
            self.assertIn('MAP LOADOUT', labels)

    def test_shared_copy_and_role_width(self):
        blob = '\n'.join(_label_texts(self.app))
        self.assertIn('Based on Eraser Ultra', blob)
        self.assertNotIn('Hostile Eraser', blob)
        self.assertIn('Hostile bots that fight you and your squad.', blob)
        self.assertNotIn('Maximum clients', blob)
        self.assertIn('MAX CLIENTS', blob)
        self.assertNotIn('*_bots.cfg files', blob)
        self.assertIn('PLAYER RESPAWN PACE', blob)
        coop_tabs = [
            self.app.pocketbot_tabs.tab(i, 'text').strip()
            for i in range(self.app.pocketbot_tabs.index('end'))
        ]
        self.assertIn('GAME RULES', coop_tabs)
        self.assertIn('POCKET CONTROLS', coop_tabs)
        self.assertLess(coop_tabs.index('GAME RULES'), coop_tabs.index('POCKET CONTROLS'))
        self.assertEqual(coop_tabs[-1], 'POCKET CONTROLS')
        self.assertNotIn('LITHIUM', coop_tabs)
        self.assertIn('Customize Pocket Controls', blob)
        self.assertIn('Tether length', blob)
        self.assertIn('Shorten', blob)
        self.assertIn('Lengthen', blob)
        self.assertIn('All Pocketbots', blob)
        self.assertIn('Deploy 1 bot', blob)
        self.assertIn('Deploy/Recall all', blob)
        self.assertIn('Rescued Bots', blob)
        self.assertIn('Squad Companions', blob)
        self.assertEqual(self.app.gear_summaries, {})
        self.assertNotIn('no PocketBot mod', blob)
        self.assertNotIn('no exe', blob)
        self.assertNotIn('Other Lithium options', blob)
        self.assertNotIn('Faster respawn as players join', blob)
        intros = [
            widget for widget in _walk(self.app.pocketbot_tabs)
            if widget.winfo_class() == 'Label'
            and str(widget.cget('text')).startswith('These bots are your companions')
        ]
        self.assertEqual(len(intros), 1)
        self.assertEqual(int(intros[0].cget('wraplength')), 400)

    def test_controls_intro_closes_before_the_update_offer(self):
        from pocketbot_tab import ControlsIntroDialog
        app = self.app
        previous = app.lib.state.get('controls_intro_seen')
        app.lib.state.pop('controls_intro_seen', None)
        calls = []
        dialog = ControlsIntroDialog(app, on_close=lambda: calls.append('update'))
        labels = '\n'.join(_label_texts(dialog.window))
        self.assertIn('You can enjoy PocketBot with only the P key.', labels)
        self.assertIn('Tether length is how far your bots will wander.', labels)
        self.assertIn('Pocket Controls tab.', labels)
        dialog._close()
        self.assertEqual(calls, ['update'])
        self.assertEqual(app.lib.state.get('controls_intro_seen'), 1)
        dialog._close()
        self.assertEqual(calls, ['update'])
        if previous is None:
            app.lib.state.pop('controls_intro_seen', None)
        else:
            app.lib.state['controls_intro_seen'] = previous


if __name__ == '__main__':
    unittest.main()
