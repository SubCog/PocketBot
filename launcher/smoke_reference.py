from pathlib import Path
import tempfile
from unittest.mock import patch
import launcher
from PIL import ImageGrab
with tempfile.TemporaryDirectory() as td, patch.object(launcher, 'app_data_path', return_value=Path(td)/'library.json'):
    app=launcher.Launcher()
    app.geometry('1420x900+0+0')
    app.vars['balance_enabled'].set('1')
    app.tabs.select(app.lithium_tab)
    app.balance_tabs.select(0)
    app.update_idletasks();app.update()
    ImageGrab.grab(bbox=(0,0,1440,930)).save('/mnt/data/working_v058/screenshot_weapon_references_v058.png')
    print('reference labels',app.damage_steppers['balance_sk_shotgun_damage'].reference['text'],app.damage_steppers['balance_sk_blaster_damage'].reference['text'])
    print('screenshot saved')
    app.destroy()
