import json,tempfile,random,struct,zipfile
from pathlib import Path
from unittest import TestCase
from bot_roster import (Bot,parse_bot_config,safe_random_bot,generate_for_skins,list_installed_skins,
    render_bot_config,write_bot_config,read_skin_cache,write_skin_cache,SKIN_LIST_REVISION)
from core import make_launch_args
from unittest.mock import patch

EXAMPLE = '''// My original Eraser bot setup\n[bots]\n"Cipher" "male/cipher" 2 2 5 8 0 0\n#"Darth" "vader/darth" 4 4 4 7 0 1\n\n[teams]\n"Red" "RED"\n[view weapons]\nmale\n'''

class BotRosterTests(TestCase):
    def test_import_and_inactive_roundtrip_preserves_other_sections(self):
        bots=parse_bot_config(EXAMPLE)
        self.assertEqual(len(bots),2)
        self.assertFalse(bots[1].enabled)
        bots[0].enabled=False;bots[1].enabled=True
        new=render_bot_config(EXAMPLE,bots)
        self.assertIn('#"Cipher" "male/cipher"',new)
        self.assertIn('"Darth" "vader/darth"',new)
        self.assertEqual(new.split('[teams]')[1],EXAMPLE.split('[teams]')[1])
        self.assertEqual(parse_bot_config(new),bots)
        self.assertEqual(render_bot_config(new,bots),new)

    def test_generated_attributes_not_maxed_and_names_unique(self):
        rng=random.Random(9)
        existing=[Bot('Nova-7','male/grunt')]
        skins=['male/grunt','male/recon','tmnt/raphael','vader/vader']
        new=generate_for_skins(skins,existing,rng)
        self.assertEqual(len(new),3)
        self.assertEqual(len(set(b.name.casefold() for b in new)),3)
        self.assertEqual({b.name for b in new}, {'Recon', 'Raphael', 'Vader'})
        self.assertTrue(all(not b.enabled and max(b.attrs[:3])<=4 and b.attrs[3]<=7 for b in new))
        self.assertEqual(generate_for_skins(skins,existing+new,rng),[])

    def test_skin_names_and_duplicate_suffix(self):
        from bot_roster import name_from_skin, apply_skin_names
        used=set()
        self.assertEqual(name_from_skin('astro/astro', used), 'Astro')
        used.add('astro')
        self.assertEqual(name_from_skin('astro/astro', used), 'Astro2')
        used.add('astro2')
        self.assertEqual(name_from_skin('cartman/blue', used), 'Blue')
        renamed=apply_skin_names([
            Bot('Vector-Bot','astro/astro'),
            Bot('Blitz-X','astro/astro'),
            Bot('Pixel-Neo','cartman/eric'),
        ])
        self.assertEqual([b.name for b in renamed], ['Astro', 'Astro2', 'Eric'])

    def test_preserve_cfg_backup_unchanged_no_backup(self):
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)/'bots.cfg';path.write_text(EXAMPLE,encoding='latin1')
            bot=parse_bot_config(EXAMPLE)
            bot[0].enabled=False
            p,backup=write_bot_config(Path(tmp),bot)
            self.assertIsNotNone(backup)
            self.assertEqual(backup.read_text(encoding='latin1'),EXAMPLE)
            self.assertIn('[teams]',p.read_text(encoding='latin1'))
            self.assertEqual(write_bot_config(Path(tmp),bot),(p,None))

    def test_loose_pak_and_pk3_model_skins(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);base=root/'baseq2';base.mkdir();mod=root/'ultra';mod.mkdir()
            (base/'players'/'male').mkdir(parents=True)
            (base/'players'/'male'/'tris.md2').write_bytes(b'')
            (base/'players'/'male'/'grunt.pcx').write_bytes(b'')
            (base/'players'/'male'/'grunt_i.pcx').write_bytes(b'')
            (base/'players'/'male'/'weapon.pcx').write_bytes(b'')
            with zipfile.ZipFile(mod/'skins.pk3','w') as z:
                z.writestr('players/tmnt/tris.md2','')
                z.writestr('players/tmnt/raphael.png','')
                z.writestr('players/tmnt/raphael_i.png','')
            content=[]
            for name in ('players/vader/tris.md2','players/vader/darth.pcx'):
                content.append((name.encode('latin1'),b'AAA'))
            with (base/'models.pak').open('wb') as fp:
                fp.write(b'PACK'+b'\x00'*8)
                offs=[]
                for name,data in content:
                    offs.append((name,fp.tell(),len(data)));fp.write(data)
                index=fp.tell()
                for name,pos,length in offs:
                    fp.write(name.ljust(56,b'\0')+struct.pack('<ii',pos,length))
                fp.seek(4);fp.write(struct.pack('<ii',index,len(offs)*64))
            found=list_installed_skins(root,'ultra')
            self.assertEqual(found,['male/grunt','tmnt/raphael','vader/darth'])
            data=root/'launcher'
            write_skin_cache(data, root, found)
            self.assertEqual(read_skin_cache(data, root), found)
            self.assertIsNone(read_skin_cache(data, root/'elsewhere'))
            cached=json.loads((data/'skins.json').read_text(encoding='utf-8'))
            cached['revision']=SKIN_LIST_REVISION+1
            (data/'skins.json').write_text(json.dumps(cached), encoding='utf-8')
            self.assertIsNone(read_skin_cache(data, root))

    def test_malformed_bot_names_rejected(self):
        with self.assertRaises(ValueError):
            render_bot_config(EXAMPLE,[Bot('unsafe"\nname','male/grunt')])

class FirstMapRandomizationTests(TestCase):
    def test_ordered_starts_first_map(self):
        args=make_launch_args(Path('quake2.exe'),'ultra',{'queue_random':0},['q2dm1','q2dm2','q2dm3'])
        self.assertEqual(args[-1],'q2dm1')

    def test_random_starts_chosen_map_without_mutating_queue(self):
        queue=['q2dm1','q2dm2','q2dm3']
        with patch('core.random.choice', return_value='q2dm3') as choose:
            args=make_launch_args(Path('quake2.exe'),'ultra',{'queue_random':1},queue)
        self.assertEqual(args[-2:],['+map','q2dm3'])
        self.assertEqual(queue,['q2dm1','q2dm2','q2dm3'])
        choose.assert_called_once_with(queue)

    def test_random_rejects_unsafe_map_names(self):
        with self.assertRaises(ValueError):
            make_launch_args(Path('quake2.exe'),'ultra',{'queue_random':1},['q2dm1','invalid;quit'])
