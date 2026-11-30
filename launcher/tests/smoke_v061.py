import tempfile
from pathlib import Path
from unittest.mock import patch
import launcher

with tempfile.TemporaryDirectory() as d:
    settings_path = Path(d) / 'library.json'
    with patch.object(launcher, 'app_data_path', return_value=settings_path):
        app = launcher.Launcher()
        app.update_idletasks()
        app.update()
        def all_children(widget):
            yield widget
            for child in widget.winfo_children():
                yield from all_children(child)
        labels = [w.cget('text') for w in all_children(app)
                  if 'text' in w.keys()]
        assert 'Save balance settings' not in labels, 'obsolete button still present'
        assert 'Saved on launch and exit' in labels, 'auto-save hint not present'
        app.vars['game_fov'].set('108')
        app._on_close()
        assert settings_path.exists(), 'settings not saved when closing'
        lib = launcher.Library(settings_path)
        assert lib.state['settings']['game_fov'] == '108', 'modified setting not persisted'
        print('GUI smoke: no balance save button, footer hint, settings persisted on close')
