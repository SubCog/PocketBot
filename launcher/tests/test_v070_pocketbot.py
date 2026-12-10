"""PocketBot loadouts, launch cfg/args, and challenge tile kinds."""
import tempfile
import unittest
from pathlib import Path

from loadouts_cfg import (
    parse_loadouts, render_loadouts, write_loadouts,
    LoadoutItem, kit_from_items, items_from_kit, match_kit_slot,
)
from bot_roster import Bot
from core import bsp_has_rescues
from pocketbot_launch import (
    CONFIG_NAME, DEFAULT_PREFS, pocketbot_args, pocketbot_config, write_pocketbot_config,
    detect_pocketbot_mods, sanitize_skin_list, OFFICIAL_Q2_SKINS, looks_like_kmquake2,
    build_spawn_roster, dmflags_for_prefs, DF_NO_FRIENDLY_FIRE, DF_ALLOW_EXIT,
    DF_INSTANT_ITEMS, DF_NO_FALLING, skill_from_label, clamp_skill,
)
from rescue_maps import find_rescue_maps
from challenge_campaign import ChallengeCampaign
from pcx_preview import _decode_pcx


SAMPLE = """# PocketBot per-map spawn loadouts
# Keys: health, carry

[default]
health 100
carry 16
weapon blaster

# Unit 1 — base
[base1]
health 100
carry 0
weapon blaster

[base2]
health 100
weapon blaster
weapon shotgun
ammo shells 25

# Unit 2 — bunker
[bunk1]
health 100
carry 0
weapon shotgun
"""


CAMPAIGN_ORDER = [
    'base1', 'base2', 'base3', 'train', 'bunk1', 'ware1', 'ware2',
    'jail1', 'jail2', 'jail3', 'jail4', 'jail5',
    'mine1', 'mine2', 'mine3', 'mine4',
    'fact1', 'fact2', 'fact3',
    'power1', 'power2', 'hangar1', 'hangar2', 'waste1', 'waste2', 'waste3',
    'city1', 'city2', 'city3', 'boss1', 'boss2',
]

WEAPON_INTRODUCED = {
    'shotgun': 'base1',
    'machinegun': 'base3',
    'sshotgun': 'jail1',
    'chaingun': 'mine1',
    'gl': 'fact1',
    'rl': 'power1',
    'hyperblaster': 'waste1',
    'railgun': 'city1',
    'bfg': 'boss1',
}


class LoadoutsTests(unittest.TestCase):
    def test_parse_units_and_chapter_starts(self):
        doc = parse_loadouts(SAMPLE)
        self.assertEqual(len(doc.units), 2)
        self.assertTrue(doc.section('base1').is_chapter_start)
        self.assertFalse(doc.section('base2').is_chapter_start)
        self.assertEqual(doc.section('base2').items[1].name, 'shotgun')
        self.assertEqual(doc.section('default').carry, 16)

    def test_roundtrip_preserves_maps(self):
        doc = parse_loadouts(SAMPLE)
        again = parse_loadouts(render_loadouts(doc))
        self.assertEqual(again.all_maps(), ['base1', 'base2', 'bunk1'])
        self.assertEqual(again.section('base1').carry, 0)

    def test_write_backs_up_and_spares_other_files(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d)
            (p / 'bots.cfg').write_text('DO NOT TOUCH')
            write_loadouts(p, parse_loadouts(SAMPLE))
            self.assertTrue((p / 'loadouts.cfg').is_file())
            write_loadouts(p, parse_loadouts(SAMPLE.replace('carry 0', 'carry 2', 1)))
            backups = list(p.glob('loadouts.cfg.backup-*'))
            self.assertTrue(backups)
            self.assertEqual((p / 'bots.cfg').read_text(), 'DO NOT TOUCH')

    def test_enemy_scenario_roundtrip(self):
        text = SAMPLE + """
[enemy]
weapon railgun
ammo slugs 0

[boss1]
health 80
enemy 6
enemy_leash 2
enemy_lives 1
enemy_health 250
enemy_pickup 0
enemy_weapon shotgun
enemy_ammo shells 25
"""
        doc = parse_loadouts(text)
        self.assertNotIn('enemy', [name.casefold() for name in doc.all_maps()])
        self.assertIn('boss1', [name.casefold() for name in doc.all_maps()])
        boss = doc.section('boss1')
        self.assertTrue(boss.defines_enemy_scenario())
        self.assertEqual(boss.enemy, 6)
        self.assertEqual(boss.enemy_leash, 2)
        self.assertEqual(boss.enemy_health, 250)
        self.assertEqual(boss.enemy_pickup, 0)
        self.assertEqual(boss.enemy_items[0].name, 'shotgun')
        self.assertEqual(boss.enemy_items[1].count, 25)
        self.assertEqual(doc.section('enemy').items[0].name, 'railgun')
        self.assertFalse(doc.section('base1').defines_enemy_scenario())
        again = parse_loadouts(render_loadouts(doc))
        self.assertEqual(again.section('boss1').enemy, 6)
        self.assertEqual(again.section('boss1').enemy_pickup, 0)
        self.assertEqual(again.section('boss1').enemy_items[0].kind, 'weapon')
        self.assertEqual(again.section('enemy').items[1].count, 0)
        self.assertEqual(again.all_maps(), ['base1', 'base2', 'bunk1', 'boss1'])

    def test_kit_checkbox_roundtrip(self):
        items = [
            LoadoutItem('weapon', 'blaster', 1),
            LoadoutItem('weapon', 'shotgun', 1),
            LoadoutItem('ammo', 'shells', 25),
            LoadoutItem('armor', 'combat', 100),
            LoadoutItem('item', 'Quad Damage', 1),
        ]
        enabled, amounts, extras = kit_from_items(items)
        self.assertTrue(enabled['blaster'])
        self.assertTrue(enabled['shotgun'])
        self.assertTrue(enabled['shells'])
        self.assertEqual(amounts['shells'], 25)
        self.assertTrue(enabled['combat'])
        self.assertFalse(enabled['bfg'])
        self.assertEqual(len(extras), 1)
        self.assertEqual(extras[0].name, 'Quad Damage')
        again = items_from_kit(enabled, amounts, extras)
        self.assertEqual(
            [(i.kind, i.name, i.count) for i in again],
            [('weapon', 'blaster', 1), ('weapon', 'shotgun', 1),
             ('ammo', 'shells', 25), ('armor', 'combat', 100),
             ('item', 'Quad Damage', 1)],
        )
        self.assertEqual(match_kit_slot(LoadoutItem('', 'Super_Shotgun', 1)).token, 'sshotgun')

    def test_stock_kits_are_shotgun_first_and_additive(self):
        path = Path(__file__).resolve().parents[2] / 'quake2' / 'kmq2_mods' / 'PocketBot' / 'loadouts.cfg'
        doc = parse_loadouts(path.read_text(encoding='utf-8'))
        self.assertEqual(doc.all_maps(), CAMPAIGN_ORDER)
        for section in doc.sections.values():
            names = [item.name for item in section.items if item.kind == 'weapon']
            self.assertNotIn('blaster', names)
        for weapon, first in WEAPON_INTRODUCED.items():
            start = CAMPAIGN_ORDER.index(first)
            for name in CAMPAIGN_ORDER:
                weapons = [item.name for item in doc.section(name).items if item.kind == 'weapon']
                if CAMPAIGN_ORDER.index(name) >= start:
                    self.assertIn(weapon, weapons, name)
                else:
                    self.assertNotIn(weapon, weapons, name)
        base1 = doc.section('base1')
        shells = next(item.count for item in base1.items if item.name == 'shells')
        self.assertGreaterEqual(shells, 50)
        self.assertEqual(doc.section('base1').items[0].name, 'shotgun')
        self.assertIn('machinegun', [item.name for item in doc.section('base3').items])
        self.assertNotIn('machinegun', [item.name for item in doc.section('base2').items])

    def test_ammo_zero_means_unlimited(self):
        items = [LoadoutItem('ammo', 'shells', 0), LoadoutItem('weapon', 'shotgun', 1)]
        enabled, amounts, extras = kit_from_items(items)
        self.assertTrue(enabled['shells'])
        self.assertEqual(amounts['shells'], 0)
        again = items_from_kit(enabled, amounts, extras)
        shells = next(i for i in again if i.name == 'shells')
        self.assertEqual(shells.count, 0)
        self.assertEqual(shells.line(), 'ammo shells 0')


class PocketBotLaunchTests(unittest.TestCase):
    def test_cfg_sets_pocketbots_and_tether(self):
        cfg = pocketbot_config({
            'pb_leash_level': 3,
            'pb_tether_breach_time': 7,
            'pb_rescue_lives': 0,
            'pb_rescue_health': 25,  # absolute HP (0 = invuln)
            'pb_rescue_mode': 'soldier',
            'pb_bot_rescue': 1,
            'pb_carry_default': 16,
        }, bot_num=4)
        self.assertIn('set pocketbots 1', cfg)
        self.assertIn('set bot_num 4', cfg)
        self.assertIn('set pb_leash_level 3', cfg)
        self.assertIn('set pb_tether_breach_time 7', cfg)
        self.assertIn('set pb_bot_rescue 1', cfg)
        self.assertIn('set pb_no_handgrenade 0', cfg)
        args = pocketbot_args(Path('kmquake2.exe'), 'PocketBot', 'base1', bot_num=2,
                              prefs={'pb_bot_rescue': 1})
        self.assertIn('pb_bot_rescue', args)
        self.assertEqual(args[args.index('pb_bot_rescue') + 1], '1')
        self.assertEqual(args[args.index('pb_no_handgrenade') + 1], '0')
        suppressed = pocketbot_config({'pb_no_handgrenade': 1}, bot_num=1)
        self.assertIn('set pb_no_handgrenade 1', suppressed)
        suppressed_args = pocketbot_args(
            Path('kmquake2.exe'), 'PocketBot', 'base1', bot_num=1,
            prefs={'pb_no_handgrenade': 1})
        self.assertEqual(suppressed_args[suppressed_args.index('pb_no_handgrenade') + 1], '1')
        self.assertIn('set pb_rescue_lives 0', cfg)
        self.assertIn('set pb_rescue_health 25', cfg)
        self.assertIn('set pb_rescue_inject_min 3', cfg)
        self.assertIn('set pb_max_deployed_rescue 10', cfg)
        self.assertIn('set pb_rescue_skins "male/grunt"', cfg)
        self.assertIn('set pb_human_items 1', cfg)
        self.assertIn('set pb_loadout 1', cfg)
        off = pocketbot_config({'apply_loadouts': 0, 'pb_rescue_mode': 'soldier'}, bot_num=1)
        self.assertIn('set pb_loadout 0', off)
        self.assertIn('set pb_bot_rescue 0', off)
        self.assertIn('set pb_rescue_names "', cfg)
        self.assertIn('set use_runes "0"', cfg)
        self.assertIn('set use_hook "0"', cfg)
        self.assertIn('set sk_hook_offhand "0"', cfg)
        self.assertIn('bind p "pb_pokeball"', cfg)
        self.assertIn('bind o "pb_deploy"', cfg)
        self.assertIn('bind k "pb_deploy_rescue"', cfg)
        self.assertIn('bind l "pb_rescues"', cfg)
        self.assertIn('bind n "pb_deploy_companion"', cfg)
        self.assertIn('bind m "pb_companions"', cfg)
        self.assertIn('bind + "pb_leash_up"', cfg)
        self.assertIn('bind - "pb_leash_down"', cfg)
        self.assertIn('bind KP_PLUS "sizeup"', cfg)
        self.assertIn('bind KP_MINUS "sizedown"', cfg)
        self.assertNotIn('unbind p', cfg)

    def test_remapped_controls_unbind_the_old_key(self):
        cfg = pocketbot_config({
            'bind_all_toggle': 'g',
            'bind_leash_up': 'EQUALS',
            'bind_keys_retired': ['p', '+', '='],
        }, bot_num=1)
        self.assertIn('bind g "pb_pokeball"', cfg)
        self.assertIn('unbind p', cfg)
        self.assertNotIn('bind p "pb_pokeball"', cfg)
        self.assertIn('bind EQUALS "pb_leash_up"', cfg)
        self.assertIn('unbind +', cfg)
        self.assertIn('unbind =', cfg)
        self.assertNotIn('bind = "pb_leash_up"', cfg)
        self.assertNotIn('bind + "pb_leash_up"', cfg)

    def test_fun_rescue_skins(self):
        cfg = pocketbot_config({
            'pb_rescue_mode': 'fun',
            'rescue_scope': 'Select by model',
            'pb_rescue_skins': 'male/cipher;female/athena',
            'pb_leash_level': 3,
            'pb_tether_breach_time': 7,
            'pb_rescue_lives': 1,
            'pb_rescue_health': 0,
            'pb_carry_default': 16,
        }, 2)
        self.assertIn('male/cipher;female/athena', cfg)

    def test_quake2_defaults_rescue_skins(self):
        cfg = pocketbot_config({
            'rescue_scope': 'Quake2 defaults',
            'pb_rescue_mode': 'soldier',
            'pb_rescue_skins': 'female/athena;cyborg/oni911',
            'pb_leash_level': 3,
            'pb_tether_breach_time': 7,
            'pb_rescue_lives': 1,
            'pb_rescue_health': 0,
            'pb_carry_default': 16,
        }, 2)
        self.assertIn('set pb_rescue_skins "male/grunt"', cfg)
        self.assertNotIn('female/athena', cfg)

    def test_args_hybrid_mode(self):
        args = pocketbot_args(Path('C:/Games/quake2/kmquake2.exe'), 'PocketBot', 'base1', skill=2, bot_num=3)
        self.assertIn('pocketbots', args)
        self.assertEqual(args[args.index('deathmatch') + 1], '1')
        self.assertEqual(args[args.index('coop') + 1], '0')
        default_flags = DF_ALLOW_EXIT | DF_INSTANT_ITEMS | DF_NO_FRIENDLY_FIRE
        self.assertEqual(args[args.index('dmflags') + 1], str(default_flags))
        self.assertEqual(args[args.index('fraglimit') + 1], '0')
        self.assertEqual(args[args.index('timelimit') + 1], '0')
        self.assertEqual(args[-2:], ['+map', 'base1'])
        self.assertIn(CONFIG_NAME, args)
        self.assertNotIn('eu_launcher.cfg', args)
        self.assertGreaterEqual(int(args[args.index('maxclients') + 1]), 16)
        self.assertEqual(args[args.index('bot_free_clients') + 1], '1')

    def test_client_slots_and_deploy_caps(self):
        cfg = pocketbot_config({
            'bot_free_clients': 2,
            'pb_max_deployed_squad': 3,
            'pb_max_deployed_rescue': 5,
            'pb_rescue_mode': 'soldier',
        }, bot_num=4)
        self.assertIn('set bot_free_clients 2', cfg)
        self.assertIn('set pb_max_deployed_squad 3', cfg)
        self.assertIn('set pb_max_deployed_rescue 5', cfg)
        args = pocketbot_args(
            Path('kmquake2.exe'), 'PocketBot', 'base1', bot_num=4,
            prefs={'maxclients': 24, 'bot_free_clients': 2})
        self.assertEqual(args[args.index('maxclients') + 1], '24')
        self.assertEqual(args[args.index('bot_free_clients') + 1], '2')
        # Headroom: max(pref, bot_num + free + 1)
        args2 = pocketbot_args(
            Path('kmquake2.exe'), 'PocketBot', 'base1', bot_num=20,
            prefs={'maxclients': 8, 'bot_free_clients': 1})
        self.assertGreaterEqual(int(args2[args2.index('maxclients') + 1]), 22)

    def test_friendly_fire_dmflags(self):
        base = DF_ALLOW_EXIT | DF_INSTANT_ITEMS
        self.assertEqual(dmflags_for_prefs({'friendly_fire': 0}), base | DF_NO_FRIENDLY_FIRE)
        self.assertEqual(dmflags_for_prefs({'friendly_fire': 1}), base)
        self.assertEqual(
            dmflags_for_prefs({'friendly_fire': 0, 'no_falling_damage': 1}),
            base | DF_NO_FRIENDLY_FIRE | DF_NO_FALLING,
        )
        args = pocketbot_args(Path('kmquake2.exe'), 'pocketbot', 'base1', prefs={'friendly_fire': 1})
        self.assertEqual(args[args.index('dmflags') + 1], str(base))
        self.assertEqual(skill_from_label('3 — Nightmare'), 3)

    def test_cfg_includes_skill_and_dmflags(self):
        cfg = pocketbot_config({
            'skill': 2, 'friendly_fire': 0,
            'pb_squad_skill': 1, 'pb_rescue_skill': 0, 'pb_enemy_skill': 3,
            'pb_enemy_num': 2, 'pb_enemy_leash': 5, 'pb_enemy_lives': 1,
            'pb_enemy_health': 250,
            'pb_leash_level': 3, 'pb_tether_breach_time': 7,
            'pb_rescue_lives': 1, 'pb_rescue_health': 0,
            'pb_rescue_inject_min': 2,
            'pb_rescue_mode': 'soldier', 'pb_carry_default': 16,
        }, 2)
        self.assertIn('set skill 2', cfg)
        self.assertIn('set pb_squad_skill 1', cfg)
        self.assertIn('set pb_rescue_skill 0', cfg)
        self.assertIn('set pb_enemy_skill 3', cfg)
        self.assertIn('set pb_enemy_num 2', cfg)
        self.assertIn('set pb_enemy_leash 5', cfg)
        self.assertIn('set pb_enemy_lives 1', cfg)
        self.assertIn('set pb_enemy_health 250', cfg)
        self.assertIn('set pb_enemy_pickup 1', pocketbot_config({'pb_enemy_pickup': 1}, 1))
        self.assertIn('set pb_enemy_pickup 0', pocketbot_config({'pb_enemy_pickup': 0}, 1))
        expected = DF_ALLOW_EXIT | DF_INSTANT_ITEMS | DF_NO_FRIENDLY_FIRE
        self.assertIn(f'set dmflags {expected}', cfg)
        self.assertIn('set pb_rescue_inject_min 2', cfg)

    def test_enemy_defaults_and_clamps(self):
        self.assertEqual(DEFAULT_PREFS['pb_enemy_num'], 10)
        self.assertEqual(DEFAULT_PREFS['pb_enemy_skill'], 0)
        self.assertEqual(DEFAULT_PREFS['pb_enemy_lives'], 3)
        self.assertEqual(DEFAULT_PREFS['pb_enemy_health'], 50)
        self.assertEqual(DEFAULT_PREFS['pb_enemy_leash'], 2)
        self.assertEqual(DEFAULT_PREFS['pb_enemy_pickup'], 0)
        self.assertEqual(DEFAULT_PREFS['enemy_models'], ['beelzabub'])
        self.assertEqual(DEFAULT_PREFS['enemy_skins'], ['beelzabub/beelzabub'])
        self.assertEqual(DEFAULT_PREFS['pb_rescue'], 1)
        self.assertEqual(DEFAULT_PREFS['pb_bot_rescue'], 0)
        self.assertEqual(DEFAULT_PREFS['pb_rescue_inject_min'], 3)
        self.assertEqual(DEFAULT_PREFS['pb_rescue_skill'], 1)
        self.assertEqual(DEFAULT_PREFS['pb_rescue_lives'], 1)
        self.assertEqual(DEFAULT_PREFS['pb_rescue_health'], 100)
        self.assertEqual(DEFAULT_PREFS['pb_max_deployed_rescue'], 10)
        fresh = pocketbot_config({'pb_rescue_mode': 'soldier'}, 1)
        self.assertIn('set pb_enemy_num 10', fresh)
        self.assertIn('set pb_enemy_skill 0', fresh)
        self.assertIn('set pb_enemy_lives 3', fresh)
        self.assertIn('set pb_enemy_health 50', fresh)
        self.assertIn('set pb_enemy_leash 2', fresh)
        self.assertIn('set pb_enemy_pickup 0', fresh)
        cfg0 = pocketbot_config({'pb_enemy_num': 0, 'pb_rescue_mode': 'soldier'}, 1)
        self.assertIn('set pb_enemy_num 0', cfg0)
        self.assertIn('set pb_enemy_leash 2', cfg0)
        self.assertIn('set pb_enemy_lives 3', cfg0)
        self.assertIn('set pb_enemy_health 50', cfg0)
        cfg = pocketbot_config({
            'pb_enemy_num': 99, 'pb_enemy_leash': 0, 'pb_enemy_lives': 200,
            'pb_enemy_health': 50000,
            'pb_rescue_mode': 'soldier',
        }, 1)
        self.assertIn('set pb_enemy_num 16', cfg)
        self.assertIn('set pb_enemy_leash 1', cfg)  # 0 clamps to min 1
        self.assertIn('set pb_enemy_lives 99', cfg)
        self.assertIn('set pb_enemy_health 9999', cfg)
        cfg_inv = pocketbot_config({
            'pb_enemy_num': 1, 'pb_enemy_health': 0, 'pb_rescue_mode': 'soldier',
        }, 1)
        self.assertIn('set pb_enemy_health 0', cfg_inv)
        cfg_hi = pocketbot_config({
            'pb_enemy_num': 1, 'pb_enemy_leash': 99, 'pb_rescue_mode': 'soldier',
        }, 1)
        self.assertIn('set pb_enemy_leash 10', cfg_hi)

    def test_enemy_leash_units_migrate_to_level(self):
        from pocketbot_launch import load_prefs
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'pocketbot_prefs.json'
            path.write_text('{"pb_enemy_leash": 400}', encoding='utf-8')
            prefs = load_prefs(Path(tmp))
            self.assertEqual(prefs['pb_enemy_leash'], 2)  # 400 / 200

    def test_bot_skill_migration_and_clamp(self):
        self.assertEqual(clamp_skill(9), 3)
        self.assertEqual(clamp_skill('x', 2), 2)
        from pocketbot_launch import load_prefs
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'pocketbot_prefs.json'
            path.write_text('{"skill": 3}', encoding='utf-8')
            prefs = load_prefs(Path(tmp))
            self.assertEqual(prefs['skill'], 3)
            self.assertEqual(prefs['pb_squad_skill'], 3)
            self.assertEqual(prefs['pb_rescue_skill'], 3)
            self.assertEqual(prefs['pb_enemy_skill'], 3)

    def test_rescue_soldier_migrates_to_quake2_defaults(self):
        from pocketbot_launch import load_prefs
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'pocketbot_prefs.json'
            path.write_text(
                '{"pb_rescue_mode":"soldier","rescue_scope":"Select by model"}',
                encoding='utf-8')
            prefs = load_prefs(Path(tmp))
            self.assertEqual(prefs['rescue_scope'], 'Quake2 defaults')
            path.write_text(
                '{"pb_rescue_mode":"fun","rescue_scope":"Select by model",'
                '"pb_rescue_skins":"female/athena"}',
                encoding='utf-8')
            prefs = load_prefs(Path(tmp))
            self.assertEqual(prefs['rescue_scope'], 'Select by model')

    def test_inject_min_clamped(self):
        cfg = pocketbot_config({'pb_rescue_inject_min': 99, 'pb_rescue_mode': 'soldier'}, 1)
        self.assertIn('set pb_rescue_inject_min 16', cfg)
        cfg0 = pocketbot_config({'pb_rescue_inject_min': 0, 'pb_rescue_mode': 'soldier'}, 1)
        self.assertIn('set pb_rescue_inject_min 0', cfg0)

    def test_bsp_rescue_detection(self):
        import struct
        ent = b'{\n"classname" "misc_insane"\n}\n'
        header = bytearray(160)
        header[0:4] = b'IBSP'
        struct.pack_into('<i', header, 4, 38)
        struct.pack_into('<ii', header, 8, 160, len(ent))
        self.assertTrue(bsp_has_rescues(bytes(header) + ent))
        ent2 = b'{\n"classname" "info_player_start"\n}\n'
        header2 = bytearray(160)
        header2[0:4] = b'IBSP'
        struct.pack_into('<i', header2, 4, 38)
        struct.pack_into('<ii', header2, 8, 160, len(ent2))
        self.assertFalse(bsp_has_rescues(bytes(header2) + ent2))

    def test_pak_rescue_maps_entity_lump_past_2mb(self):
        """Regression: entity lumps after the old 2.2MB trunc cap must still detect rescues."""
        import struct
        ent = b'{\n"classname" "misc_insane"\n}\n'
        ent_at = 2_500_000
        bsp = bytearray(ent_at + len(ent))
        bsp[0:4] = b'IBSP'
        struct.pack_into('<i', bsp, 4, 38)
        struct.pack_into('<ii', bsp, 8, ent_at, len(ent))
        bsp[ent_at:ent_at + len(ent)] = ent
        entry_name = b'maps/bigrescue.bsp'
        dir_entry = entry_name + b'\0' * (56 - len(entry_name)) + struct.pack('<ii', 12, len(bsp))
        # PACK: header(12) + bsp + directory(64)
        offset = 12 + len(bsp)
        pak = b'PACK' + struct.pack('<ii', offset, 64) + bytes(bsp) + dir_entry
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            base = root / 'baseq2'
            base.mkdir()
            (base / 'pak0.pak').write_bytes(pak)
            hits = find_rescue_maps(root, 'PocketBot', ['bigrescue', 'base1'])
            self.assertEqual(hits, {'bigrescue'})

    def test_rejects_injection(self):
        with self.assertRaises(ValueError):
            pocketbot_args(Path('q2.exe'), 'PocketBot', 'base1;quit')
        with self.assertRaises(ValueError):
            sanitize_skin_list('male/grunt;evil;quit')

    def test_write_config_isolated(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d)
            (p / 'autoexec.cfg').write_text('KEEP')
            write_pocketbot_config(p, {
                'pb_leash_level': 3, 'pb_tether_breach_time': 7,
                'pb_rescue_lives': 1, 'pb_rescue_health': 0,
                'pb_rescue_mode': 'soldier', 'pb_carry_default': 16,
            }, 2)
            self.assertTrue((p / CONFIG_NAME).is_file())
            self.assertEqual((p / 'autoexec.cfg').read_text(), 'KEEP')

    def test_detect_prefers_pocket_named(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            (root / 'ultra').mkdir()
            (root / 'PocketBot').mkdir()
            (root / 'PocketBot' / 'loadouts.cfg').write_text(SAMPLE)
            (root / 'other').mkdir()
            (root / 'other' / 'loadouts.cfg').write_text(SAMPLE)
            found = detect_pocketbot_mods(root)
            self.assertEqual(found[0], 'PocketBot')
            self.assertIn('other', found)

    def test_official_skins_nonempty(self):
        self.assertTrue(all('/' in s for s in OFFICIAL_Q2_SKINS))

    def test_coerce_skin_repairs_missing_pcx(self):
        from bot_roster import coerce_player_skin, coerce_skin_list
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            players = root / 'baseq2' / 'players' / 'barny'
            players.mkdir(parents=True)
            for name in ('tris.md2', 'weapon.md2', 'pine.pcx', 'pine_i.pcx'):
                (players / name).write_bytes(b'x')
            # Missing barny.pcx → same-model fallback to pine (has pcx+icon).
            self.assertEqual(coerce_player_skin(root, 'pocketbot', 'barny/barny'), 'barny/pine')
            fixed = coerce_skin_list(root, 'pocketbot', ['barny/barny', 'barny/pine'])
            self.assertEqual(fixed, ['barny/pine'])

    def test_engine_detection(self):
        self.assertTrue(looks_like_kmquake2(Path('C:/Games/kmquake2.exe')))
        self.assertFalse(looks_like_kmquake2(Path('C:/Games/yquake2.exe')))

    def test_spawn_roster_pool_and_clones(self):
        pool = [
            Bot('Flak', 'male/flak', (3, 3, 3, 6, 0, 0), True),
            Bot('Cipher', 'male/cipher', (3, 3, 3, 6, 0, 0), True),
            Bot('Grunt', 'male/grunt', (3, 3, 3, 6, 0, 0), False),
        ]
        self.assertEqual(build_spawn_roster(pool, 0), [])
        small = build_spawn_roster(pool, 1)
        self.assertEqual(len(small), 2)  # full enabled pool; Eraser picks bot_num of them
        self.assertEqual({b.name for b in small}, {'Flak', 'Cipher'})
        big = build_spawn_roster(pool, 5)
        self.assertEqual(len(big), 5)
        self.assertEqual(len({b.name.casefold() for b in big}), 5)
        # Clones use skin-stem names with numeric suffixes (Flak2 / Cipher2), not Flak-.
        self.assertTrue(any(
            n.casefold().startswith('flak') or n.casefold().startswith('cipher')
            for n in (b.name for b in big)
            if n.casefold() not in ('flak', 'cipher')
        ))
        # Eraser matches can ask for more than the PocketBot cap of 32.
        wide = build_spawn_roster(pool, 40, limit=64)
        self.assertEqual(len(wide), 40)
        self.assertEqual(len({b.name.casefold() for b in wide}), 40)
        self.assertTrue(all(b.enabled for b in wide))


class ChallengeKindTests(unittest.TestCase):
    def test_legacy_defaults_to_deathmatch(self):
        c = ChallengeCampaign.normalize_challenge({'title': 'Old', 'map': 'q2dm1', 'bots': 2, 'skill': 1,
                                                   'condition': 'Frag limit', 'target': 10})
        self.assertEqual(c['kind'], 'deathmatch')

    def test_coop_aliases(self):
        self.assertEqual(ChallengeCampaign.normalize_challenge({'kind': 'coop'})['kind'], 'pocketbot')
        self.assertEqual(ChallengeCampaign.normalize_challenge({'kind': 'PocketBot'})['kind'], 'pocketbot')


class PcxSmokeTests(unittest.TestCase):
    def test_rejects_garbage(self):
        self.assertIsNone(_decode_pcx(b'not a pcx file'))


if __name__ == '__main__':
    unittest.main()
