"""0.6.0: explicit same-as-player damage; credible local map author credits."""
import tempfile,struct,zipfile
from pathlib import Path
import unittest
from balance import balanced_starters_preset, mirror_bot_damage, PROFILE_048
from core import (Library, make_launch_config, map_author, parse_readme_author, bsp_author,
                   bsp_credit, title_author, author_menu_entries, library_menu_entries,
                   map_library_category, lookup_tastyspleen_author)


def fake_bsp(author=None, message=None):
    bits = '{"classname" "worldspawn" '
    if author:
        bits += f'"author" "{author}" '
    if message:
        bits += f'"message" "{message}" '
    entity = bits + '}\n{"classname" "info_player_deathmatch"}'
    payload=entity.encode('latin1')
    header=bytearray(160)
    header[:4]=b'IBSP'
    struct.pack_into('<i',header,4,38)
    struct.pack_into('<ii',header,8,160,len(payload))
    return bytes(header)+payload

class BotSameTests(unittest.TestCase):
    def test_same_shotgun_overwrites_only_export_not_saved_values(self):
        s=balanced_starters_preset()
        s['balance_sk_shotgun_damage']=9
        s['balance_sk_bot_shotgun_damage']=5
        s['balance_sk_shotgun_count']=14
        s['balance_sk_bot_shotgun_count']=7
        s['bot_same_shotgun']=1
        settings_before=dict(s)
        cfg=make_launch_config(s)
        self.assertIn('set shotgun_damage "9"',cfg)
        self.assertIn('set bot_shotgun_damage "9"',cfg)
        self.assertIn('set bot_shotgun_count "14"',cfg)
        self.assertEqual(s,settings_before)
        s['bot_same_shotgun']=0
        cfg=make_launch_config(s)
        self.assertIn('set bot_shotgun_damage "5"',cfg)
        self.assertIn('set bot_shotgun_count "7"',cfg)

    def test_optional_bot_cvar_mirrors_numeric_player(self):
        s=balanced_starters_preset();s.update({'bot_same_rocketlauncher':1,
            'extra_damage_rocket_damage':'118', 'extra_damage_use_game_rocket_damage':0,
            'extra_damage_bot_rocket_damage':'83', 'extra_damage_use_game_bot_rocket_damage':0})
        cfg=make_launch_config(s)
        self.assertIn('set rocket_damage "118"',cfg)
        self.assertIn('set bot_rocket_damage "118"',cfg)
        s['bot_same_rocketlauncher']=0
        self.assertIn('set bot_rocket_damage "83"',make_launch_config(s))

    def test_game_value_for_optional_player_does_not_invent_default(self):
        s=balanced_starters_preset();s.update({'bot_same_rocketlauncher':1,
            'extra_damage_use_game_rocket_damage':1,
            'extra_damage_use_game_bot_rocket_damage':0,'extra_damage_bot_rocket_damage':'83'})
        cfg=make_launch_config(s)
        self.assertNotIn('set rocket_damage ',cfg)
        self.assertNotIn('set bot_rocket_damage ',cfg)

    def test_048_does_not_fabricate_optional_bot_cvar(self):
        s=balanced_starters_preset();s.update({'balance_profile':PROFILE_048,'bot_same_blaster':1})
        cfg=make_launch_config(s)
        self.assertNotIn('set bot_blaster_damage',cfg)
        self.assertIn('set sk_blaster_damage',cfg)

class AuthorTests(unittest.TestCase):
    def test_author_regex_and_no_guess(self):
        self.assertEqual(parse_readme_author('Title : Test\nAuthor : Gavin "FifthElephant" Edgington\n'), 'Gavin "FifthElephant" Edgington')
        self.assertEqual(parse_readme_author('Map name: demo\nEmail: someone@test.net'), '')
        self.assertEqual(bsp_author(fake_bsp('Mapper Joe')), 'Mapper Joe')
        self.assertEqual(title_author('Goldeneye 007 Bunker by Electric9'), 'Electric9')
        self.assertEqual(title_author('187 City by Qru, Winter edition :)'), 'Qru')
        self.assertEqual(title_author('Stroggos Outpost: By Zorilla and Acid-Jazz'), 'Zorilla and Acid-Jazz')
        self.assertEqual(title_author('the first by adsa... hence the name'), 'adsa')
        self.assertEqual(title_author('Stand by Me'), '')
        self.assertEqual(title_author('Arena\\n by Mapper\\n logos by Someone'), 'Mapper')
        self.assertEqual(title_author('Stronghold Reserve by     -     {QSF}Exorcism'), '{QSF}Exorcism')
        self.assertEqual(title_author('Foo by Maric music by Tom Aragon'), 'Maric')
        self.assertEqual(title_author('The ghetto year 3012   ~~~by KILLER'), 'KILLER')
        self.assertEqual(title_author('Schizm by Jester --'), 'Jester')
        self.assertEqual(title_author('Map by Nephilim (modified for MP1 by Dragonne'), 'Nephilim')
        self.assertEqual(title_author('(by Lockdown)'), 'Lockdown')
        self.assertEqual(title_author('Castle   (by  Mrpibb)'), 'Mrpibb')
        self.assertEqual(title_author('[BY]  *4LCH3M1ST*'), '4LCH3M1ST')
        self.assertEqual(title_author('Pit\\n\\n        |by|\\n\\n      4Lch3M1st'), '4Lch3M1st')
        self.assertEqual(title_author('Night by The HUNTER(Jason) idea from Talon'), 'The HUNTER(Jason)')
        self.assertEqual(title_author('pro-q2tourney4  (by PLooToN editing)'), 'PLooToN')
        self.assertEqual(title_author('Tour by snake [http://quake2.com.ru]'), 'snake')
        self.assertEqual(title_author('Map e textures by Byte'), 'Byte')
        self.assertEqual(title_author('Lava tube by the gimp'), 'the gimp')
        self.assertEqual(title_author('Village by the Sea - By Tipper B. Squakin'), 'Tipper B. Squakin')
        self.assertEqual(title_author('Ho Ho Yo (Village by the Sea) - By BotanikA'), 'BotanikA')
        names = ['Le Ray', 'Maric', 'the gimp']
        self.assertEqual(author_menu_entries(names, ''), ['All authors', 'Le Ray', 'Maric', 'the gimp'])
        self.assertEqual(author_menu_entries(names, 'ray'), ['Le Ray'])
        self.assertEqual(author_menu_entries(names, 'zzz'), [])
        self.assertEqual(author_menu_entries(names, '', ['the gimp']),
                         ['All authors', 'the gimp', 'Le Ray', 'Maric'])
        self.assertEqual(map_library_category('q2dm1'), 'Stock Q2 deathmatch')
        self.assertEqual(map_library_category('q2dm8'), 'Stock Q2 deathmatch')
        self.assertIsNone(map_library_category('base1'))
        self.assertEqual(map_library_category('base64'), '64-player')
        self.assertEqual(map_library_category('city64'), '64-player')
        self.assertIsNone(map_library_category('q2dm1a'))
        menu = library_menu_entries(names, '', ['the gimp'])
        self.assertEqual(menu[:4], ['All maps', 'Stock Q2 deathmatch', '64-player', 'the gimp'])
        self.assertEqual(library_menu_entries(names, '64'), ['64-player'])
        self.assertEqual(library_menu_entries(names, 'stock'), ['Stock Q2 deathmatch'])
        self.assertEqual(library_menu_entries(names, 'ray'), ['Le Ray'])
        self.assertEqual(bsp_author(fake_bsp(message='Hijack! by TIGEReye{PaGaN}')), 'TIGEReye{PaGaN}')
        colored = ''.join(chr(ord(c) | 128) for c in 'Maric')
        self.assertEqual(title_author('Arena by ' + colored), 'Maric')
        self.assertEqual(bsp_credit(fake_bsp(author='Key Person', message='Bunker by Other')), ('Key Person', 'BSP author key'))
        self.assertEqual(bsp_credit(fake_bsp(message='Bunker by Electric9')), ('Electric9', 'BSP map title'))
    def test_jester_readme_credit_and_opt_in_online_lookup(self):
        sample='Map  Name:  "Schizm" jschzm.bsp DM level for Quake 2\n   by Jester\nContact: test'
        self.assertEqual(parse_readme_author(sample),'Jester')
        class DummyResponse:
            def __enter__(self):return self
            def __exit__(self,*args):pass
            def read(self,n):return sample.encode()
        def fake_open(request,timeout):
            self.assertEqual(request.full_url,'https://tastyspleen.net/~quake2/baseq2/maps/jschzm.txt')
            self.assertLessEqual(timeout,8)
            return DummyResponse()
        author,url=lookup_tastyspleen_author('jschzm',opener=fake_open)
        self.assertEqual(author,'Jester')
        self.assertTrue(url.endswith('jschzm.txt'))
        with self.assertRaises(ValueError):
            lookup_tastyspleen_author('../bad',opener=fake_open)

    def test_local_readme_and_override_persist(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);mdir=root/'baseq2'/'maps';mdir.mkdir(parents=True);(root/'ultra').mkdir()
            (mdir/'mapalpha.bsp').write_bytes(fake_bsp('BSP Mapper'))
            (mdir/'mapalpha.txt').write_text('Title : A\nAuthor : Readme Mapper\n')
            (mdir/'mapbeta.bsp').write_bytes(fake_bsp('BSP Mapper'))
            (mdir/'mystery.bsp').write_bytes(fake_bsp())
            (mdir/'bunk.bsp').write_bytes(fake_bsp(message='Bunker by Electric9'))
            (mdir/'titled.bsp').write_bytes(fake_bsp(message='Bunker by Electric9'))
            (mdir/'titled.txt').write_text('Author : Readme Wins\n')
            lib=Library(root/'records.json')
            found={r.name:r for r in lib.scan(root,'ultra')}
            self.assertEqual(map_author(found['mapalpha']),'Readme Mapper')
            self.assertIn('Readme:',found['mapalpha'].author_source)
            self.assertEqual(map_author(found['mapbeta']),'BSP Mapper')
            self.assertIn('BSP author key', found['mapbeta'].author_source)
            self.assertEqual(map_author(found['bunk']),'Electric9')
            self.assertIn('BSP map title', found['bunk'].author_source)
            self.assertEqual(map_author(found['titled']),'Readme Wins')
            self.assertEqual(map_author(found['mystery']),'Unknown')
            rec=found['mystery'];rec.author_override='My favorite author';lib.update(rec);lib.save()
            lib2=Library(root/'records.json')
            self.assertEqual(map_author(lib2.record('mystery')),'My favorite author')
    def test_pk3_readme(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);(root/'baseq2').mkdir();(root/'ultra').mkdir()
            with zipfile.ZipFile(root/'ultra'/'maps.pk3','w') as z:
                z.writestr('maps/mapgamma.bsp', fake_bsp())
                z.writestr('maps/mapgamma.txt', 'Author : PAK Author')
            lib=Library(root/'records.json')
            rec={r.name:r for r in lib.scan(root,'ultra')}['mapgamma']
            self.assertEqual(map_author(rec),'PAK Author')
            self.assertIn('PK3 readme',rec.author_source)
            with zipfile.ZipFile(root/'ultra'/'titled.pk3','w') as z:
                z.writestr('maps/bunkpk.bsp', fake_bsp(message='Bunker by Electric9'))
            rec2={r.name:r for r in lib.scan(root,'ultra')}['bunkpk']
            self.assertEqual(map_author(rec2),'Electric9')
            self.assertIn('BSP map title', rec2.author_source)

if __name__=='__main__': unittest.main()
