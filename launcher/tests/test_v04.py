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
