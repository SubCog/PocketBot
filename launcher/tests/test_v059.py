"""0.5.9 regression tests for routes outside current mod and optional damage controls."""
import tempfile, zipfile, struct
import unittest
from pathlib import Path
from core import Library, discover_route_files
from weapon_references import PAUL_PRESET_DAMAGE
from balance import balanced_starters_preset
from core import make_launch_config


def make_pak(path, entries):
    contents=b''
    toc=b''
    for name,payload in entries.items():
        offset=12+len(contents)
        contents+=payload
        toc+=name.encode('latin1').ljust(56,b'\0') + struct.pack('<ii',offset,len(payload))
    path.write_bytes(b'PACK'+struct.pack('<ii',12+len(contents),len(toc))+contents+toc)

class RouteDiscoveryTests(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root=Path(self.tmp.name)/'Quake2'
        for dirname in ['baseq2','ultra','eraser','othermod']:
            (self.root/dirname).mkdir(parents=True)
        (self.root/'ultra'/'maps').mkdir()
        (self.root/'ultra'/'maps'/'q2dm1.bsp').write_bytes(b'not BSP test')
        (self.root/'ultra'/'maps'/'q2dm2.bsp').write_bytes(b'test')
        (self.root/'ultra'/'maps'/'q2dm3.bsp').write_bytes(b'test')
        (self.root/'ultra'/'maps'/'q2dm4.bsp').write_bytes(b'test')
        (self.root/'ultra'/'maps'/'q2dm5.bsp').write_bytes(b'test')
        (self.root/'ultra'/'maps'/'q2dm6.bsp').write_bytes(b'test')

    def test_route_in_legacy_mod_is_elsewhere_and_active_route_is_active(self):
        (self.root/'eraser'/'routes').mkdir()
        (self.root/'eraser'/'routes'/'q2dm1.rtz').write_text('route')
        (self.root/'ultra'/'routes').mkdir()
        (self.root/'ultra'/'routes'/'q2dm2.rtz').write_text('route')
        lib=Library(self.root/'library.json')
        records={r.name:r for r in lib.scan(self.root,'ultra')}
        self.assertEqual(len(records['q2dm1'].route_files),1)
        self.assertEqual(records['q2dm1'].route_active_files,[])
        self.assertEqual(len(records['q2dm2'].route_active_files),1)

    def test_nested_routes_and_archives_in_sibling_mods(self):
        target=self.root/'othermod'/'backup'/'2020'/'routes'
        target.mkdir(parents=True)
        (target/'q2dm3.rtz').write_bytes(b'route')
        make_pak(self.root/'eraser'/'pak0.pak',{'routes/q2dm4.rtz':b'route data'})
        with zipfile.ZipFile(self.root/'ultra'/'maps.pk3','w') as z:
            z.writestr('routes/q2dm5.RT2','route')
        lib=Library(self.root/'library.json')
        records={r.name:r for r in lib.scan(self.root,'ultra')}
        self.assertTrue(records['q2dm3'].route_files)
        self.assertTrue(records['q2dm4'].route_files)
        self.assertTrue(records['q2dm5'].route_active_files)
        self.assertFalse(records['q2dm4'].route_active_files)

    def test_custom_external_route_dir_and_no_copy(self):
        external=Path(self.tmp.name)/'external'/'routing'
        external.mkdir(parents=True)
        (external/'q2dm6.rtz').write_bytes(b'route')
        before=list(external.iterdir())
        lib=Library(self.root/'library.json')
        records={r.name:r for r in lib.scan(self.root,'ultra',extra_dirs=[external])}
        self.assertTrue(records['q2dm6'].route_files)
        self.assertFalse(records['q2dm6'].route_active_files)
        self.assertEqual(before,list(external.iterdir()))

    def test_stale_route_inventory_gets_cleared_on_rescan(self):
        route=self.root/'eraser'/'q2dm1.rtz';route.write_bytes(b'route')
        lib=Library(self.root/'library.json')
        self.assertTrue(next(r for r in lib.scan(self.root,'ultra') if r.name=='q2dm1').route_files)
        route.unlink()
        self.assertFalse(next(r for r in lib.scan(self.root,'ultra') if r.name=='q2dm1').route_files)

class DamageReferenceTests(unittest.TestCase):
    def test_historical_values_not_mislabeled_as_factory_defaults(self):
        self.assertEqual(PAUL_PRESET_DAMAGE['bot_hyperblaster_damage'],17)
        self.assertEqual(PAUL_PRESET_DAMAGE['rocket_damage'],100)
    def test_optional_cvar_not_emitted_until_selected(self):
        settings=balanced_starters_preset()
        settings['extra_damage_rocket_damage']='101'
        settings['extra_damage_use_game_rocket_damage']=1
        self.assertNotIn('set rocket_damage',make_launch_config(settings))
        settings['extra_damage_use_game_rocket_damage']=0
        self.assertIn('set rocket_damage "101"',make_launch_config(settings))

if __name__=='__main__':unittest.main()

class YamagiDirectoryTests(unittest.TestCase):
    def test_yamagi_documents_active(self):
        from unittest.mock import patch
        with tempfile.TemporaryDirectory() as base:
            root=Path(base)/'game';root.mkdir()
            (root/'yquake2.exe').touch()
            docs=Path(base)/'Documents'/'YamagiQ2'/'ultra'/'routes';docs.mkdir(parents=True)
            (docs/'q2dm1.rtz').write_bytes(b'route')
            with patch('core.Path.home',return_value=Path(base)):
                matches=discover_route_files(root,'ultra')
            self.assertTrue(any(name=='q2dm1' and active for name,src,active in matches))
