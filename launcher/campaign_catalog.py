"""The built-in seven-mission arena circuit.

Stock Quake II skins, modest bot stats, and frag targets that climb without
jumping to the hardest skill.
"""
from __future__ import annotations

import copy

from bot_roster import Bot


def opponent(name, skin, *, aim=2, aggr=2, combat=2, weapon=2) -> dict:
    return {
        'name': name,
        'skin': skin,
        'attrs': [aim, aggr, combat, weapon, 0, 0],
        'enabled': True,
    }


# A small cast the mission editor can offer when the launcher roster is empty.
CATALOG = [
    opponent('Grunt', 'male/grunt', aim=1, aggr=1, combat=1, weapon=2),
    opponent('Scout', 'male/scout', aim=1, aggr=2, combat=1, weapon=2),
    opponent('Athena', 'female/athena', aim=2, aggr=2, combat=2, weapon=2),
    opponent('Pointman', 'male/pointman', aim=2, aggr=2, combat=2, weapon=2),
    opponent('Flak', 'male/flak', aim=2, aggr=2, combat=2, weapon=3),
    opponent('Major', 'male/major', aim=2, aggr=2, combat=2, weapon=2),
    opponent('Razor', 'male/razor', aim=2, aggr=3, combat=2, weapon=5),
    opponent('Stiletto', 'female/stiletto', aim=3, aggr=2, combat=2, weapon=7),
    opponent('Viper', 'male/viper', aim=2, aggr=2, combat=2, weapon=5),
    opponent('Cobalt', 'female/cobalt', aim=2, aggr=2, combat=2, weapon=3),
    opponent('Howitzer', 'male/howitzer', aim=2, aggr=3, combat=2, weapon=5),
    opponent('Ensign', 'female/ensign', aim=2, aggr=2, combat=2, weapon=2),
    opponent('Psycho', 'male/psycho', aim=2, aggr=3, combat=3, weapon=5),
    opponent('Rampage', 'male/rampage', aim=2, aggr=3, combat=3, weapon=3),
    opponent('Jezebel', 'female/jezebel', aim=3, aggr=2, combat=3, weapon=7),
    opponent('Claymore', 'male/claymore', aim=2, aggr=3, combat=3, weapon=5),
    opponent('Nightops', 'male/nightops', aim=3, aggr=2, combat=3, weapon=7),
    opponent('Lotus', 'female/lotus', aim=3, aggr=2, combat=3, weapon=2),
    opponent('Tyger', 'cyborg/tyger', aim=2, aggr=3, combat=3, weapon=5),
    opponent('Recon', 'male/recon', aim=3, aggr=2, combat=3, weapon=7),
    opponent('Cipher', 'male/cipher', aim=3, aggr=3, combat=3, weapon=7),
    opponent('Venus', 'female/venus', aim=3, aggr=2, combat=3, weapon=5),
    opponent('Sniper', 'male/sniper', aim=3, aggr=2, combat=3, weapon=7),
    opponent('PS9000', 'cyborg/ps9000', aim=3, aggr=3, combat=3, weapon=5),
    opponent('Brianna', 'female/brianna', aim=2, aggr=3, combat=3, weapon=3),
]


def named(*names) -> list[dict]:
    wanted = [str(name).casefold() for name in names]
    by_name = {row['name'].casefold(): row for row in CATALOG}
    missing = [name for name in wanted if name not in by_name]
    if missing:
        raise KeyError('Unknown catalog bot: ' + ', '.join(missing))
    return [copy.deepcopy(by_name[name]) for name in wanted]


def _mission(*, mid, title, map_name, skill, target, deaths, star2, star3, story, bots):
    roster = named(*bots)
    return {
        'id': mid,
        'title': title,
        'kind': 'objectives',
        'map': map_name,
        'bots': len(roster),
        'skill': skill,
        'condition': 'Frag limit',
        'target': target,
        'max_deaths': deaths,
        'star2_deaths': star2,
        'star3_deaths': star3,
        'story': story,
        'objectives': [
            {'id': 'kill', 'type': 'kill', 'value': target},
            {'id': 'death_limit', 'type': 'death_limit', 'value': deaths},
        ],
        'opponents': roster,
    }


def default_campaign() -> list[dict]:
    """Seven arena matches. Each step adds people or asks for a few more frags."""
    return [
        _mission(
            mid='circuit-1', title='Edge Drill', map_name='q2dm1', skill=0,
            target=5, deaths=6, star2=3, star3=0,
            bots=('Grunt', 'Scout'),
            story='The Edge is the practice yard. Two rookies, plenty of room, and a railgun if you can reach it. Put five of them down and walk out.',
        ),
        _mission(
            mid='circuit-2', title='Close Quarters', map_name='q2dm2', skill=0,
            target=8, deaths=6, star2=3, star3=1,
            bots=('Athena', 'Pointman', 'Flak'),
            story='Claustrophobia is all corridors. They will be on you before the shotgun finishes echoing. Keep moving, and do not stop to admire a kill.',
        ),
        _mission(
            mid='circuit-3', title='Pipe Dream', map_name='q2dm3', skill=1,
            target=10, deaths=5, star2=2, star3=0,
            bots=('Major', 'Razor', 'Stiletto'),
            story='The frag pipe dumps everyone into the same three rooms. Hold the middle. Chasing someone into the dark is how this map wins.',
        ),
        _mission(
            mid='circuit-4', title='Open Floor', map_name='q2dm8', skill=1,
            target=10, deaths=6, star2=3, star3=1,
            bots=('Viper', 'Cobalt', 'Howitzer', 'Ensign'),
            story='The warehouse has long sightlines and a rocket on the catwalk. Four of them can see you before you see them. Take height, then take the fight.',
        ),
        _mission(
            mid='circuit-5', title='Down in the Pits', map_name='q2dm5', skill=1,
            target=12, deaths=6, star2=3, star3=1,
            bots=('Psycho', 'Rampage', 'Jezebel', 'Claymore'),
            story='The pits are a bad place to land second. Drop in, grab what you need, and climb out before the pack does. Twelve frags and you are still in the medals.',
        ),
        _mission(
            mid='circuit-6', title='Mind the Lava', map_name='q2dm6', skill=2,
            target=12, deaths=7, star2=3, star3=1,
            bots=('Nightops', 'Lotus', 'Tyger', 'Recon'),
            story='The floor is the extra opponent. Stay on the stone. A kill that drops you in the glow is not clever, and the lava does not give the frag back.',
        ),
        _mission(
            mid='circuit-7', title='The Cistern', map_name='q2dm7', skill=2,
            target=15, deaths=8, star2=4, star3=1,
            bots=('Cipher', 'Venus', 'Sniper', 'PS9000', 'Brianna'),
            story='Last match of the circuit. The cistern is wet, vertical, and crowded. Fifteen frags, a medal of any color, and the week is yours.',
        ),
    ]


def editor_pool(roster, mission_opponents) -> list[Bot]:
    """Bots shown in the mission editor. Checked rows are the ones who spawn."""
    pinned: list[Bot] = []
    seen: set[str] = set()
    if isinstance(mission_opponents, list):
        for row in mission_opponents:
            if not isinstance(row, dict):
                continue
            try:
                bot = Bot.from_record(row)
            except (TypeError, ValueError, KeyError):
                continue
            key = bot.name.casefold()
            if key in seen:
                continue
            bot.enabled = True
            pinned.append(bot)
            seen.add(key)
    source = list(roster or [])
    if not source:
        for row in CATALOG:
            try:
                source.append(Bot.from_record(copy.deepcopy(row)))
            except (TypeError, ValueError, KeyError):
                continue
    pool = list(pinned)
    for bot in source:
        key = bot.name.casefold()
        if key in seen:
            continue
        pool.append(Bot(bot.name, bot.skin, bot.attrs, False, bot.ping))
        seen.add(key)
    return pool
