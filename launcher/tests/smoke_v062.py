from pathlib import Path
import tempfile
from unittest.mock import patch
import launcher

with tempfile.TemporaryDirectory() as td:
    root=Path(td);game=root/'quake2';game.mkdir();(game/'baseq2'/'players'/'male').mkdir(parents=True)
    (game/'baseq2'/'players'/'male'/'tris.md2').write_bytes(b'model')
    for skin in ('grunt','recon','major'):(game/'baseq2'/'players'/'male'/f'{skin}.pcx').write_bytes(b'px')
    mod=game/'ultra';mod.mkdir();(game/'yquake2.exe').write_bytes(b'test')
    (mod/'bots.cfg').write_text('[bots]\n"Cipher" "male/grunt" 2 2 5 8 0 0\n"Major" "male/major" 2 2 3 7 0 1\n[teams]\nteamstuff\n')
    with patch.object(launcher,'app_data_path',return_value=root/'settings.json'):
        a=launcher.Launcher();a.update_idletasks();a.update()
        a.vars['exe'].set(str(game/'yquake2.exe'));a.vars['mod'].set('ultra')
        a.scan()
        a.tabs.select(a.bot_tab)
        a.update_idletasks();a.update()
        assert a.match_scope_var.get() == 'Select by model'
        assert a.match_panel.winfo_exists()
        a._on_close()
        assert (mod/'bots.cfg').read_text().startswith('[bots]\n"Cipher"')
        print('Match bot screen opens; game bots.cfg unchanged until launch')
