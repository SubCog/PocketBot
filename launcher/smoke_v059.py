from pathlib import Path
import tempfile
from unittest.mock import patch
import launcher
from PIL import ImageGrab

with tempfile.TemporaryDirectory() as t, patch.object(launcher,'app_data_path',return_value=Path(t)/'library.json'):
    app=launcher.Launcher()
    app.update_idletasks();app.update()
    assert app.vars['route_extra_paths'].get()==''
    app._apply_balanced_starters();app.update()
    # Target newly redesigned missing-reference controls.
    rocket = next(widget for use,widget,c in app.extra_damage_widgets if widget.variable is app.vars['extra_damage_rocket_damage'])
    assert rocket.use_game.get()==1
    rocket.adjust(1);app.update()
    assert rocket.use_game.get()==0
    assert app.vars['extra_damage_rocket_damage'].get()=='101'
    assert 'set rocket_damage "101"' in launcher.make_launch_config(app.get_settings())
    rocket.reset();app.update()
    assert rocket.use_game.get()==1
    assert 'set rocket_damage "101"' not in launcher.make_launch_config(app.get_settings())
    app.tabs.select(app.balance_tab)
    app.balance_tabs.select(0)
    app.update_idletasks();app.update()
    ImageGrab.grab(bbox=(0,0,1440,900)).save('/mnt/data/working_v059/screenshot_roster_v059.png')
    app.tabs.select(app.map_tab);app.update_idletasks();app.update()
    ImageGrab.grab(bbox=(0,0,1440,900)).save('/mnt/data/working_v059/screenshot_routes_v059.png')
    app.destroy()
    print('GUI smoke passed (historical baseline damage, no override, reset, and map controls)')
