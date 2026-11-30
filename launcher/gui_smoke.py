from pathlib import Path
import tempfile
from unittest.mock import patch
import launcher
from PIL import ImageGrab
with tempfile.TemporaryDirectory() as t, patch.object(launcher,'app_data_path',return_value=Path(t)/'library.json'):
    app=launcher.Launcher()
    app.update_idletasks();app.update()
    assert app.vars['balance_enabled'].get()==0, 'Global toggle changed on initial load'
    assert app.vars['respawn_item_use_defaults'].get()==1
    assert str(app.item_respawn_entry.cget('state'))=='disabled'
    app.vars['respawn_item_use_defaults'].set(0);app._toggle_item_respawn_defaults();app.update()
    assert str(app.item_respawn_entry.cget('state'))=='normal'
    app.vars['respawn_item_use_defaults'].set(1);app._toggle_item_respawn_defaults();app.update()
    assert str(app.item_respawn_entry.cget('state'))=='disabled'
    # preset sets explicitly customized item timing and re-enables entry
    app._apply_balanced_starters();app.update()
    assert app.vars['balance_enabled'].get()==1
    assert app.vars['respawn_item_use_defaults'].get()==0
    assert str(app.item_respawn_entry.cget('state'))=='normal'
    assert app.vars['balance_sk_shotgun_count'].get()=='12'
    assert app.vars['balance_sk_bot_shotgun_count'].get()=='12'
    # changing one of the optional fields with use game checked must be skipped
    assert len(app.extra_damage_widgets)>0
    optional=app.vars['extra_damage_use_game_rocket_damage']
    field=next(f for u,f,c in app.extra_damage_widgets if u is optional)
    assert optional.get()==1
    assert str(field.cget('state'))=='disabled'
    optional.set(0);app.update()
    assert str(field.cget('state'))=='normal'
    app.vars['extra_damage_rocket_damage'].set('100')
    assert 'set rocket_damage "100"' in launcher.make_launch_config(app.get_settings())
    optional.set(1);app.update()
    assert str(field.cget('state'))=='disabled'
    assert 'set rocket_damage "100"' not in launcher.make_launch_config(app.get_settings())
    app.tabs.select(app.balance_tab);app.balance_tabs.select(0)
    app.update_idletasks();app.update()
    ImageGrab.grab(bbox=(0,0,1440,900)).save('/mnt/data/working_v057/screenshot_weapon_roster_v057.png')
    app.balance_tabs.select(3);app.update_idletasks();app.update()
    ImageGrab.grab(bbox=(0,0,1440,900)).save('/mnt/data/working_v057/screenshot_respawn_v057.png')
    print('GUI smoke passed: default, preset, item timer, optional damage, export and tabs')
    app.destroy()
