"""Game/client settings and consolidated weapon damage regressions."""
import unittest
from core import make_launch_config, client_config_lines
from balance import balanced_starters_preset, PROFILE_048

class ClientSettingsTests(unittest.TestCase):
    def test_default_sets_fov_wasd_and_mouse_look(self):
        cfg = make_launch_config({})
        self.assertIn('set freelook "1"', cfg)
        self.assertIn('set lookspring "0"', cfg)
        self.assertIn('\n+mlook\n', cfg)
        self.assertIn('set fov "110"', cfg)
        self.assertIn('bind w "+forward"', cfg)
        self.assertIn('bind a "+moveleft"', cfg)
        self.assertIn('bind s "+back"', cfg)
        self.assertIn('bind d "+moveright"', cfg)
        for cvar in ('cl_maxfps','r_maxfps','vid_maxfps','sensitivity','cl_run'):
            self.assertNotIn('set ' + cvar + ' ', cfg)

    def test_client_options_work_and_do_not_change_game_rules(self):
        cfg = make_launch_config({'game_fov':'105', 'game_fps':'125',
                                  'game_sensitivity':'2.75', 'game_crosshair':'2',
                                  'game_always_run':'On', 'game_weapon_hand':'Left',
                                  'game_show_weapon':'Hide', 'game_player_name':'Tester'})
        for expected in ('set fov "105"', 'set cl_maxfps "125"',
                         'set sensitivity "2.75"', 'set crosshair "2"',
                         'set cl_run "1"', 'set hand "1"', 'set cl_gun "0"',
                         'set name "Tester"'):
            self.assertIn(expected,cfg)

    def test_ports_are_configurable_independently_of_mod(self):
        opt={'game_fps':'144','balance_profile':PROFILE_048}
        self.assertIn('set r_maxfps "144"', make_launch_config(opt))
        opt['game_fps_target']='Yamagi Quake II (vid_maxfps)'
        cfg=make_launch_config(opt)
        self.assertIn('set vid_maxfps "144"', cfg)
        self.assertNotIn('set r_maxfps',cfg)
        opt['game_fps_target']='Original Quake II (cl_maxfps)'
        self.assertIn('set cl_maxfps "144"',make_launch_config(opt))

    def test_validation_rejects_injection_and_out_of_range(self):
        for key,value in [('game_fov','90;quit'), ('game_fov','500'),
                          ('game_fps','-1'), ('game_sensitivity','1;quit'),
                          ('game_crosshair','bind F1 quit'), ('game_fps_target','unknown'),
                          ('game_player_name','x'*25)]:
            data={key:value}
            if key=='game_fps_target':data['game_fps']='90'
            with self.subTest(key=key,value=value), self.assertRaises(ValueError):
                client_config_lines(data)

    def test_classic_extra_damage_only_opt_in(self):
        data = balanced_starters_preset()
        cfg=make_launch_config(data)
        self.assertNotIn('set rocket_damage ',cfg)
        data['extra_damage_rocket_damage']='99'
        data['extra_damage_bot_rocket_damage']='101'
        cfg=make_launch_config(data)
        self.assertIn('set rocket_damage "99"',cfg)
        self.assertIn('set bot_rocket_damage "101"',cfg)
        data['balance_profile']=PROFILE_048
        cfg=make_launch_config(data)
        self.assertNotIn('set rocket_damage ',cfg)
        self.assertNotIn('set bot_rocket_damage ',cfg)

if __name__=='__main__': unittest.main()
