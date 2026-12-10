"""Release v0.4 integration tests: tested classic config and map-entity hints."""
import struct
import tempfile
import unittest
import zipfile
from pathlib import Path
from balance import PROFILE_CLASSIC, PROFILE_048, balanced_starters_preset
from core import (Library, make_launch_config, bsp_map_type, compatible_map_type)


def fake_bsp(entities: str) -> bytes:
    encoded=entities.encode('ascii') + b'\0'
    header=b'IBSP'+struct.pack('<i',38)+struct.pack('<ii',160,len(encoded))+b'\0'*(18*8)
    return header + encoded


class V04Tests(unittest.TestCase):
    def test_actual_error_ultra_starting_kit_and_runes(self):
        d=balanced_starters_preset()
        d.update(use_runes=1, game_type='Free-for-all deathmatch', fraglimit='20', timelimit='15')
        c=make_launch_config(d)
        for line in ('set start_blaster "0"', 'set start_shotgun "1"',
                     'set start_machinegun "1"', 'set start_weapon "4"',
                     'set start_health "150"', 'set use_runes "1"',
                     'set ctf "0"', 'set fraglimit "20"', 'set weapon_respawn "7"'):
            self.assertIn(line,c)
        self.assertNotIn('set sk_start_shotgun',c)

    def test_profile_048_and_game_type(self):
        d=balanced_starters_preset()
        d.update(balance_profile=PROFILE_048, game_type='Capture the Flag',
                 ctffraglimit='80', use_runes=0)
        c=make_launch_config(d)
        self.assertIn('set sk_start_shotgun "1"',c)
        self.assertIn('set ctf "1"',c)
        self.assertIn('set ctffraglimit "80"',c)
        self.assertNotIn('set start_weapon ',c)
        self.assertNotIn('set start_shotgun ',c)

    def test_instagib_onegun_shotgun_stays_shotgun_and_one_hit(self):
        d = balanced_starters_preset()
        d.update(instagib=1, use_runes=1, game_type='Free-for-all deathmatch',
                 weapon_mode='Single-weapon', onegun_weapon='2')
        c = make_launch_config(d)
        self.assertEqual([ln for ln in c.splitlines() if ln.startswith('set use_onegun ')][-1],
                         'set use_onegun "2"')
        self.assertEqual([ln for ln in c.splitlines() if ln.startswith('set use_runes ')][-1],
                         'set use_runes "0"')
        self.assertIn('set start_shotgun "1"', c)
        self.assertIn('set sk_start_shotgun "1"', c)
        self.assertIn('set sk_start_blaster "0"', c)
        self.assertIn('set sk_start_shells "30"', c)
        self.assertIn('set sk_shotgun_damage "1000"', c)
        self.assertIn('set sk_bot_shotgun_damage "1000"', c)
        self.assertNotIn('set sk_railgun_damage "1000"', c)
        self.assertNotIn('set sk_start_railgun "1"', c)

    def test_instagib_onegun_shotgun_on_048_profile(self):
        d = balanced_starters_preset()
        d.update(instagib=1, use_runes=1, game_type='Free-for-all deathmatch',
                 weapon_mode='Single-weapon', onegun_weapon='2',
                 balance_profile=PROFILE_048)
        c = make_launch_config(d)
        self.assertEqual([ln for ln in c.splitlines() if ln.startswith('set use_onegun ')][-1],
                         'set use_onegun "2"')
        self.assertIn('set sk_start_shotgun "1"', c)
        self.assertIn('set sk_start_shells "30"', c)
        self.assertIn('set sk_shotgun_damage "1000"', c)
        self.assertIn('set sk_bot_shotgun_damage "1000"', c)

    def test_instagib_normal_arsenal_raises_every_weapon(self):
        d = balanced_starters_preset()
        d.update(instagib=1, use_runes=1, game_type='Free-for-all deathmatch',
                 weapon_mode='Default Arsenal')
        c = make_launch_config(d)
        self.assertEqual([ln for ln in c.splitlines() if ln.startswith('set use_onegun ')][-1],
                         'set use_onegun "0"')
        self.assertIn('set sk_shotgun_damage "1000"', c)
        self.assertIn('set sk_railgun_damage "1000"', c)
        self.assertIn('set sk_rocket_damage "1000"', c)
        self.assertNotIn('set sk_start_shotgun "1"', c)

    def test_instagib_off_leaves_the_normal_kit(self):
        d = balanced_starters_preset()
        d.update(instagib=0, use_runes=1, game_type='Free-for-all deathmatch')
        c = make_launch_config(d)
        self.assertNotIn('set sk_railgun_damage "1000"', c)
        self.assertIn('set use_onegun "0"', c)
        self.assertIn('set use_runes "1"', c)

    def test_freeze_tag_writes_rounds_and_turns_off_frag_scoring(self):
        d = balanced_starters_preset()
        d.update(game_type='Freeze tag', freeze_rounds='7', fraglimit='30', dmflags='0')
        c = make_launch_config(d)
        self.assertIn('set pb_freezetag "1"', c)
        self.assertIn('set pb_freeze_rounds "7"', c)
        self.assertIn('set fraglimit "0"', c)
        self.assertIn('set dmflags "256"', c)
        self.assertIn('set ctf "0"', c)
        self.assertNotIn('set pb_freezetag "0"', c)
        self.assertIn('set pb_cratedm "0"', c)

    def test_crate_deathmatch_forces_the_model_and_a_crate_minimum(self):
        d = balanced_starters_preset()
        d.update(game_type='Crate deathmatch', crate_min='30')
        c = make_launch_config(d)
        self.assertIn('set pb_cratedm "1"', c)
        self.assertIn('set pb_crate_min "30"', c)
        self.assertIn('set ctf "0"', c)
        self.assertIn('set pb_freezetag "0"', c)
        self.assertNotIn('set pb_cratedm "0"', c)

    def test_legacy_automatic_and_missing_game_type_write_ffa_cvars(self):
        d = balanced_starters_preset()
        d['game_type'] = 'Automatic / mod default'
        c = make_launch_config(d)
        self.assertIn('set ctf "0"', c)
        self.assertIn('set pb_freezetag "0"', c)
        c2 = make_launch_config({})
        self.assertIn('set ctf "0"', c2)
        self.assertIn('set lmctf "0"', c2)

    def test_unknown_game_type_filters_like_ffa(self):
        with tempfile.TemporaryDirectory() as root:
            root = Path(root)
            (root / 'baseq2' / 'maps').mkdir(parents=True)
            (root / 'ultra').mkdir()
            ctf = fake_bsp('{"classname" "item_flag_team1"}{"classname" "item_flag_team2"}')
            with zipfile.ZipFile(root / 'baseq2' / 'ctf.pk3', 'w') as f:
                f.writestr('maps/2fort.bsp', ctf)
            lib = Library(root / 'library.json')
            lib.scan(root, 'ultra')
            rec = lib.record('2fort')
            self.assertFalse(compatible_map_type(rec, 'garbage-mode'))

    def test_bad_profile_rejected(self):
        d=balanced_starters_preset()
        d['balance_profile']='not-a-profile'
        with self.assertRaises(ValueError):make_launch_config(d)

    def test_map_classification_and_filtering(self):
        dm=fake_bsp('{"classname" "info_player_deathmatch"}')
        ctf=fake_bsp('{"classname" "item_flag_team1"}{"classname" "item_flag_team2"}')
        self.assertEqual(bsp_map_type(dm), 'Deathmatch')
        self.assertEqual(bsp_map_type(ctf), 'CTF')
        self.assertEqual(bsp_map_type(b'fake'),'Unknown')
        with tempfile.TemporaryDirectory() as root:
            root=Path(root)
            (root/'baseq2'/'maps').mkdir(parents=True)
            (root/'ultra').mkdir()
            (root/'baseq2'/'maps'/'q2dm1.bsp').write_bytes(dm)
            with zipfile.ZipFile(root/'baseq2'/'ctf.pk3','w') as f:
                f.writestr('maps/2fort.bsp',ctf)
            lib=Library(root/'library.json')
            lib.scan(root,'ultra')
            self.assertEqual(lib.record('q2dm1').map_type,'Deathmatch')
            self.assertEqual(lib.record('2fort').map_type,'CTF')
            self.assertFalse(compatible_map_type(lib.record('2fort'),'Free-for-all deathmatch'))
            self.assertTrue(compatible_map_type(lib.record('2fort'),'Capture the Flag'))
            r=lib.record('2fort');r.mode_override='Deathmatch';lib.update(r)
            self.assertTrue(compatible_map_type(lib.record('2fort'),'Free-for-all deathmatch'))

if __name__=='__main__':unittest.main()
