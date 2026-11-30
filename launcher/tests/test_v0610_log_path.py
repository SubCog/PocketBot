import sys
import tempfile
import unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from challenge_campaign import game_log_candidates, initial_log_positions, match_end_signal

class CampaignLogDiscoveryTests(unittest.TestCase):
    def test_yamagi_user_documents_ultra_log_is_monitored(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d)
            paths=game_log_candidates(root/'Games'/'Quake2'/'yquake2.exe', 'ultra',
                                      home=root,documents=root/'Documents')
            expected=root/'Documents'/'YamagiQ2'/'ultra'/'qconsole.log'
            self.assertIn(expected, paths)
            self.assertNotIn(root/'Documents'/'YamagiQ2'/'errorultra'/'qconsole.log',paths)
    def test_existing_log_skips_previous_match_signals(self):
        with tempfile.TemporaryDirectory() as d:
            log=Path(d)/'qconsole.log'
            log.write_bytes(b'Fraglimit hit.\n')
            pos=initial_log_positions([log])[str(log)]
            self.assertEqual(pos, len(b'Fraglimit hit.\n'))
            with log.open('ab') as output:
                output.write(b'Fraglimit hit.\n')
            with log.open('rb') as incoming:
                incoming.seek(pos)
                self.assertEqual(match_end_signal(incoming.readline().decode().strip()),'fraglimit')
    def test_missing_log_is_watched_from_zero(self):
        with tempfile.TemporaryDirectory() as d:
            log=Path(d)/'not-yet-created.log'
            self.assertEqual(initial_log_positions([log])[str(log)],0)
