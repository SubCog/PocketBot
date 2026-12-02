"""Name and stat edits, and bots created from a skin pick."""
import unittest

from bot_editor import apply_bot_fields, new_bots_for_skins
from bot_list_view import FULL_COLUMNS, HEADING_TIPS
from bot_roster import Bot


class BotEditTests(unittest.TestCase):
    def test_edit_name_and_stats(self):
        bot = Bot('Nova', 'female/athena', (3, 3, 3, 6, 0, 0), True, None)
        apply_bot_fields(
            bot, [bot],
            name='Nightops',
            attrs=(5, 2, 4, 8, 1, 0),
            ping=40,
        )
        self.assertEqual(bot.name, 'Nightops')
        self.assertEqual(bot.attrs, (5, 2, 4, 8, 1, 0))
        self.assertEqual(bot.ping, 40)
        self.assertEqual(bot.skin, 'female/athena')

    def test_blank_ping_clears_it(self):
        bot = Bot('Nova', 'female/athena', (3, 3, 3, 6, 0, 0), True, 50)
        apply_bot_fields(bot, [bot], name='Nova', attrs=bot.attrs, ping=None)
        self.assertIsNone(bot.ping)

    def test_duplicate_name_is_rejected(self):
        first = Bot('Nova', 'female/athena', (3, 3, 3, 6, 0, 0), True)
        second = Bot('Violet', 'female/voodoo', (3, 3, 3, 6, 0, 0), True)
        with self.assertRaises(ValueError):
            apply_bot_fields(second, [first, second], name='nova', attrs=second.attrs, ping=None)
        self.assertEqual(second.name, 'Violet')

    def test_accuracy_range(self):
        bot = Bot('Nova', 'female/athena', (3, 3, 3, 6, 0, 0), True)
        with self.assertRaises(ValueError):
            apply_bot_fields(bot, [bot], name='Nova', attrs=(0, 3, 3, 6, 0, 0), ping=None)


class NewBotTests(unittest.TestCase):
    def test_each_skin_gets_a_unique_enabled_bot(self):
        existing = [Bot('Astro', 'astro/astro', (3, 3, 3, 6, 0, 0), True)]
        created = new_bots_for_skins(['astro/astro', 'male/grunt'], existing)
        self.assertEqual(len(created), 2)
        self.assertTrue(all(bot.enabled for bot in created))
        names = {bot.name.casefold() for bot in created}
        self.assertNotIn('astro', names)
        self.assertTrue(any(bot.skin == 'male/grunt' for bot in created))

    def test_skips_a_skin_the_config_cannot_store(self):
        self.assertEqual(new_bots_for_skins(['not a skin'], []), [])


class HeadingTipTests(unittest.TestCase):
    def test_every_stat_column_has_a_tip(self):
        stats = ('accuracy', 'aggression', 'combat', 'weapon', 'quad', 'camper', 'ping', 'installed')
        for key in stats:
            self.assertIn(key, FULL_COLUMNS)
            self.assertTrue(HEADING_TIPS[key])
        self.assertNotIn('use', HEADING_TIPS)


if __name__ == '__main__':
    unittest.main()
