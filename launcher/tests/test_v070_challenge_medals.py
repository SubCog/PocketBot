"""Star rules, best times, and the mission-select widget."""
import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from campaign_catalog import default_campaign, editor_pool, named
from challenge_medals import (
    best_record,
    describe_stars,
    evaluate_run,
    format_time,
    parse_rules,
    record_best,
    resolve_rules,
    star_glyphs,
)


def _objectives():
    return {
        'id': 'academy',
        'kind': 'objectives',
        'title': 'Academy',
        'target': 10,
        'max_deaths': 5,
    }


def _result(**overrides):
    result = {
        'duration_sec': 153.5,
        'players': [
            {'name': 'Player', 'bot': False, 'score': 10, 'deaths': 0},
            {'name': 'Don', 'bot': True, 'score': 2, 'deaths': 6},
        ],
    }
    result.update(overrides)
    return result


class StarRuleTests(unittest.TestCase):
    def test_deathmatch_place_maps_to_three_stars(self):
        mission = {'kind': 'deathmatch', 'star_place': [3, 2, 1]}
        self.assertEqual(describe_stars(mission)[0], '★  Finish 3rd or better')
        self.assertEqual(describe_stars(mission)[2], '★★★  Finish 1st')
        for place, stars in ((1, 3), (2, 2), (3, 1), (4, 0)):
            earned, _duration = evaluate_run(
                mission, label='Loss', match_result=None,
                scores={'Player': 4 - place, 'A': 3, 'B': 2, 'C': 1},
                human='Player')
            self.assertEqual(earned, stars, place)

    def test_second_place_earns_two_stars_on_a_loss(self):
        mission = {'kind': 'deathmatch'}
        stars, _ = evaluate_run(
            mission, label='Loss', match_result=None,
            scores={'Player': 8, 'Ace': 10, 'Bee': 4}, human='Player')
        self.assertEqual(stars, 2)

    def test_objectives_deaths_and_best_time(self):
        mission = _objectives()
        lines = describe_stars(mission)
        self.assertIn('at most 5 deaths', lines[0])
        self.assertIn('at most 2 deaths', lines[1])
        self.assertIn('at most 0 deaths', lines[2])
        stars, duration = evaluate_run(
            mission, label='Win', match_result=_result(), scores={}, human='Player')
        self.assertEqual(stars, 3)
        self.assertEqual(duration, 153.5)
        progress = record_best({}, 'academy', stars=stars, duration_sec=duration)
        progress = record_best(progress, 'academy', stars=1, duration_sec=90)
        progress = record_best(progress, 'academy', stars=0, duration_sec=10)
        progress = record_best(progress, 'academy', stars=2, duration_sec=200)
        self.assertEqual(best_record(progress, 'academy'), (3, 90.0))
        self.assertEqual(format_time(90), '1:30.0')
        self.assertEqual(star_glyphs(3, ' '), '★ ★ ★')

    def test_clear_with_unknown_deaths_is_one_star(self):
        stars, _ = evaluate_run(
            {'kind': 'pocketbot'}, label='Win', match_result={'duration_sec': 40},
            scores={}, human='Player')
        self.assertEqual(stars, 1)

    def test_lower_stars_inherit_and_can_loosen_one_rule(self):
        mission = {
            'kind': 'objectives',
            'target': 10,
            'star_rules': {
                '3': {'kills': 10, 'deaths': 0},
                '2': {'deaths': 3},
                '1': {'deaths': 6},
            },
        }
        lines = describe_stars(mission)
        self.assertIn('10 kills', lines[0])
        self.assertIn('at most 6 deaths', lines[0])
        self.assertIn('at most 0 deaths', lines[2])
        bruised = _result()
        bruised['players'][0]['deaths'] = 4
        stars, _duration = evaluate_run(
            mission, label='Win', match_result=bruised, scores={}, human='Player')
        self.assertEqual(stars, 1)
        stars, _duration = evaluate_run(
            mission, label='Win', match_result=_result(), scores={}, human='Player')
        self.assertEqual(stars, 3)
        inherited = parse_rules('objectives', {(3, 'kills'): '10', (3, 'deaths'): '5'})
        resolved = resolve_rules(inherited)
        self.assertEqual(resolved[1]['deaths'], 5)
        self.assertEqual(resolved[2]['kills'], 10)
        self.assertNotIn('time', resolved[1])

    def test_coop_stars_use_time_monsters_and_rescues(self):
        mission = {
            'kind': 'pocketbot',
            'star_rules': {
                '3': {'clear': True, 'time': 180, 'monsters': 100, 'rescued': 2},
                '2': {'time': 300, 'monsters': 80, 'rescued': 1},
                '1': {'time': None, 'monsters': None, 'rescued': None},
            },
        }
        result = {
            'duration_sec': 200,
            'extras': {
                'monsters_killed': 18,
                'monsters_total': 20,
                'helpers_rescued_alive': 1,
            },
        }
        stars, _duration = evaluate_run(
            mission, label='Win', match_result=result, scores={}, human='Player')
        self.assertEqual(stars, 2)
        self.assertIn('rescue 2 bots', describe_stars(mission)[2])
        slow = {
            'duration_sec': 400,
            'extras': {
                'monsters_killed': 5,
                'monsters_total': 20,
                'helpers_rescued_alive': 0,
            },
        }
        stars, _duration = evaluate_run(
            mission, label='Win', match_result=slow, scores={}, human='Player')
        self.assertEqual(stars, 1)
        stars, _duration = evaluate_run(
            mission, label='Loss', match_result=result, scores={}, human='Player')
        self.assertEqual(stars, 0)

    def test_difficulty_keeps_separate_medals(self):
        progress = {'academy': {'stars': 2, 'best_time_sec': 80, 'runs': 4}}
        self.assertEqual(best_record(progress, 'academy', 'normal'), (2, 80.0))
        self.assertEqual(best_record(progress, 'academy', 'hard'), (0, None))
        progress = record_best(progress, 'academy', stars=3, duration_sec=70, difficulty='normal')
        progress = record_best(progress, 'academy', stars=1, duration_sec=50, difficulty='Hard')
        self.assertEqual(best_record(progress, 'academy', 'Easy'), (0, None))
        self.assertEqual(best_record(progress, 'academy', 'normal'), (3, 70.0))
        self.assertEqual(best_record(progress, 'academy', 'hard'), (1, 50.0))
        self.assertEqual(progress['academy']['by_difficulty']['normal']['runs'], 5)
        self.assertEqual(progress['academy']['by_difficulty']['hard']['runs'], 1)

    def test_a_lower_star_cannot_be_stricter(self):
        with self.assertRaises(ValueError):
            parse_rules('objectives', {
                (3, 'kills'): '10',
                (3, 'deaths'): '5',
                (2, 'deaths'): '1',
            })

    def test_abort_earns_nothing(self):
        stars, duration = evaluate_run(
            _objectives(), label='Aborted', match_result=_result(), scores={}, human='')
        self.assertEqual((stars, duration), (0, None))


class ArenaCircuitTests(unittest.TestCase):
    def test_seven_missions_climb_without_a_hard_cap(self):
        missions = default_campaign()
        self.assertEqual(len(missions), 7)
        targets = [m['target'] for m in missions]
        skills = [m['skill'] for m in missions]
        self.assertEqual(targets, sorted(targets))
        self.assertEqual(skills, sorted(skills))
        self.assertLessEqual(skills[-1], 2)
        self.assertLessEqual(targets[-1], 15)
        for mission in missions:
            self.assertTrue(str(mission['story']).strip())
            self.assertGreaterEqual(len(mission['opponents']), 2)
            self.assertGreaterEqual(mission['max_deaths'], mission['star2_deaths'])
            self.assertGreaterEqual(mission['star2_deaths'], mission['star3_deaths'])

    def test_editor_pool_checks_only_the_mission_bots(self):
        pool = editor_pool([], named('Grunt', 'Scout'))
        checked = [bot.name for bot in pool if bot.enabled]
        self.assertEqual(checked, ['Grunt', 'Scout'])
        self.assertGreater(len(pool), 2)


class MissionSelectWidgetTests(unittest.TestCase):
    def test_briefing_builds_for_the_sample_mission(self):
        import tkinter as tk
        from tkinter import ttk
        from challenge_campaign import ChallengeCampaign

        root = tk.Tk()
        root.withdraw()
        try:
            with tempfile.TemporaryDirectory() as tmp:
                library = Path(tmp) / 'library.json'

                class Lib:
                    state_path = library

                class App:
                    lib = Lib()
                    vars = {'exe': tk.StringVar(value=''), 'mod': tk.StringVar(value='pocketbot')}
                    records = []
                    bot_roster = []

                parent = ttk.Frame(root)
                parent.pack()
                campaign = ChallengeCampaign(App(), parent)
                self.assertEqual(campaign.campaign_name.get(), 'Arena Circuit')
                self.assertTrue((Path(tmp) / 'campaigns' / 'arena-circuit.json').is_file())
                self.assertEqual(campaign.brief_title.cget('text'), 'Edge Drill')
                self.assertIn('at most 6 deaths', campaign.brief_rules.cget('text'))
                self.assertIn('practice yard', campaign.brief_story.cget('text'))
                self.assertEqual(len(campaign.challenges), 7)
                self.assertTrue(campaign.list_inner.winfo_children())
                labels = []
                def walk(widget):
                    if widget.winfo_class() == 'Label':
                        labels.append(widget.cget('text'))
                    for child in widget.winfo_children():
                        walk(child)
                walk(campaign.list_inner)
                self.assertIn('⋮', labels)
                self.assertNotIn('Edit', labels)
                self.assertNotIn('Delete', labels)
                campaign.challenges[0]['story'] = 'Hold the courtyard.'
                campaign.show_mission()
                self.assertEqual(campaign.brief_story.cget('text'), 'Hold the courtyard.')
                campaign.edit(0)
                checked = [bot.name for bot in campaign._editor_bots if bot.enabled]
                self.assertEqual(checked, ['Grunt', 'Scout'])
                campaign._close_editor()
                mission = dict(campaign.challenges[0])
                mission['kind'] = 'deathmatch'
                stars, note = campaign._apply_run(
                    mission, 'Loss', None, {'Player': 8, 'Ace': 10, 'Bee': 4}, 'Player')
                self.assertEqual(stars, 2)
                self.assertIn('★', note)
        finally:
            root.destroy()


class CampaignLibraryTests(unittest.TestCase):
    def _open(self, root, folder):
        import tkinter as tk
        from tkinter import ttk
        from challenge_campaign import ChallengeCampaign

        library = Path(folder) / 'library.json'

        class Lib:
            state_path = library

        class App:
            lib = Lib()
            vars = {'exe': tk.StringVar(value=''), 'mod': tk.StringVar(value='pocketbot')}
            records = []
            bot_roster = []

        parent = ttk.Frame(root)
        parent.pack()
        return ChallengeCampaign(App(), parent)

    def test_named_campaigns_keep_their_own_medals(self):
        import tkinter as tk

        root = tk.Tk()
        root.withdraw()
        try:
            with tempfile.TemporaryDirectory() as tmp:
                campaign = self._open(root, tmp)
                campaign.progress = {
                    'circuit-1': {'stars': 3, 'best_time_sec': 12, 'runs': 1},
                }
                campaign._save()
                campaign._create_campaign('Night Runs', [], {}, 'hard', switch=True)
                self.assertEqual(campaign.challenges, [])
                self.assertEqual(campaign.campaign_name.get(), 'Night Runs')
                self.assertEqual(best_record(campaign.progress, 'circuit-1'), (0, None))
                campaign._load_campaign('arena-circuit')
                self.assertEqual(len(campaign.challenges), 7)
                self.assertEqual(best_record(campaign.progress, 'circuit-1', 'normal'), (3, 12.0))
                campaign.campaign_name.set('Sunday Night')
                campaign._save()
                folder = Path(tmp) / 'campaigns'
                self.assertEqual(campaign.campaign_id, 'sunday-night')
                self.assertTrue((folder / 'sunday-night.json').is_file())
                self.assertTrue((folder / 'night-runs.json').is_file())
                self.assertFalse((folder / 'arena-circuit.json').is_file())
        finally:
            root.destroy()

    def test_legacy_campaign_file_is_imported(self):
        import tkinter as tk

        root = tk.Tk()
        root.withdraw()
        try:
            with tempfile.TemporaryDirectory() as tmp:
                folder = Path(tmp)
                (folder / 'challenge_campaign.json').write_text(json.dumps([
                    {'id': 'solo-1', 'title': 'Solo', 'kind': 'deathmatch', 'map': 'q2dm1',
                     'bots': 1, 'skill': 1, 'condition': 'Frag limit', 'target': 5},
                ]), encoding='utf-8')
                (folder / 'challenge_progress.json').write_text(json.dumps({
                    'solo-1': {'stars': 2, 'best_time_sec': 40, 'runs': 1},
                }), encoding='utf-8')
                campaign = self._open(root, tmp)
                self.assertEqual(campaign.campaign_name.get(), 'Campaign')
                self.assertEqual(campaign.challenges[0]['title'], 'Solo')
                self.assertEqual(best_record(campaign.progress, 'solo-1', 'normal'), (2, 40.0))
                self.assertEqual(len(campaign._list_campaigns()), 1)
                self.assertTrue((folder / 'campaigns' / 'campaign.json').is_file())
        finally:
            root.destroy()


if __name__ == '__main__':
    unittest.main()
