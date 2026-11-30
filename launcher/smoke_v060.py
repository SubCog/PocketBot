from pathlib import Path
import tempfile
from unittest.mock import patch
import launcher
from PIL import ImageGrab

with tempfile.TemporaryDirectory() as t, patch.object(launcher,'app_data_path',return_value=Path(t)/'library.json'):
    app=launcher.Launcher()
    app.update_idletasks();app.update()
    assert app.vars['bot_same_shotgun'].get()==1
    app.tabs.select(app.balance_tab);app.balance_tabs.select(0);app.update()
    checkbox=app.bot_same_rows['shotgun'][2]
    row=app.bot_same_rows['shotgun'][1]
    assert not row.winfo_ismapped(), 'Same as player should hide controls'
    checkbox.invoke();app.update()
    assert app.vars['bot_same_shotgun'].get()==0
    assert row.winfo_ismapped(), 'Unchecking should reveal bot-only controls'
    app.vars['balance_sk_shotgun_damage'].set('9')
    app.vars['balance_sk_bot_shotgun_damage'].set('7')
    cfg=launcher.make_launch_config(app.get_settings())
    assert 'set bot_shotgun_damage "7"' in cfg
    checkbox.invoke();app.update()
    assert app.vars['bot_same_shotgun'].get()==1
    assert not row.winfo_ismapped()
    cfg=launcher.make_launch_config(app.get_settings())
    assert 'set bot_shotgun_damage "9"' in cfg
    ImageGrab.grab(bbox=(0,0,1440,900)).save('/mnt/data/working_v060/screenshot_roster_v060.png')
    # Synthetic installed map fixtures to show the real author controls in a screenshot.
    sample_root=Path(t)/'quake2';(sample_root/'baseq2'/'maps').mkdir(parents=True)
    (sample_root/'ultra').mkdir()
    game=sample_root/'yquake2.exe';game.touch()
    for name,author in [('jslug','Steve Veihl (Jester)'),('jschzm','Jester'),('q2dm1','id Software')]:
        (sample_root/'baseq2'/'maps'/(name+'.bsp')).write_bytes(b'test BSP fixture')
        (sample_root/'baseq2'/'maps'/(name+'.txt')).write_text('Title: fixture\nAuthor: '+author+'\n')
    app.vars['exe'].set(str(game));app.vars['mod'].set('ultra')
    app.scan();app.update()
    app.author_filter_var.set('Jester');app.refresh_maps()
    app.map_tree.selection_set('jschzm');app._select_map();app.update()
    app.tabs.select(app.map_tab);app.update()
    ImageGrab.grab(bbox=(0,0,1440,900)).save('/mnt/data/working_v060/screenshot_authors_v060.png')
    app.destroy()
    print('GUI smoke passed: same-as-player toggles and config matches, map authors view renders')
