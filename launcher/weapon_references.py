"""Verified original Quake II 1997 deathmatch (not single-player) weapon reference.

Source: id Software original Quake-2/game/p_weapon.c and g_local.h.
These are *comparison references*, never cvars or a claim about Eraser Ultra defaults.
Rocket Launcher direct damage is randomized 100..119; splash has its own value.
BFG is a multi-part attack and its base 200 isn't full effective damage.
Bots in Eraser Ultra can use distinct rules; vanilla references are PLAYER values only.
"""
from __future__ import annotations

# Damage is PER HIT, except the shotgun/SSG values (per pellet) and rockets
# (variable direct damage). Keeping as strings avoids suggesting false precision.
QUAKE2_DM_REFERENCES = {
    'blaster': '15',
    'shotgun': '4 / pellet',
    'sshotgun': '6 / pellet',
    'machinegun': '8 / bullet',
    'chaingun': '6 / bullet',
    'grenadelauncher': '120',
    'rocketlauncher': '100–119 direct',
    'hyperblaster': '15 / bolt',
    'railgun': '100',
    'bfg': '200 base',
}
# Only numeric, compatible quantities can be shown next to an absolute damage
# stepper. The launcher still uses the Eraser Ultra 0.48 reference as stepper base.
QUAKE2_DM_NUMERIC = {
    'blaster': 15, 'shotgun': 4, 'sshotgun': 6,
    'machinegun': 8, 'chaingun': 6, 'hyperblaster': 15,
    'railgun': 100, 'bfg': 200,
}

def quake2_reference(weapon_key: str) -> str | None:
    return QUAKE2_DM_REFERENCES.get(weapon_key)

# Values transcribed from the user's ErrorUltra/configs/Paul.cfg. They are a
# historical *custom balance preset*, not game/DLL factory defaults.
PAUL_PRESET_DAMAGE = {
    'bot_blaster_damage': 35, 'bot_chaingun_damage': 8,
    'rocket_damage': 100, 'bot_rocket_damage': 100,
    'hyperblaster_damage': 12, 'bot_hyperblaster_damage': 17,
    'bot_railgun_damage': 120, 'bfg_damage': 200, 'bot_bfg_damage': 200,
}
