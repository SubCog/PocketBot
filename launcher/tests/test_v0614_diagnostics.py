import sys,unittest,tempfile,json
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from score_diagnostics import ScoreDiagnostics
from event_ledger import LiveFragLedger,parse_obituary

class ScoreDiagnosticsTests(unittest.TestCase):
    def test_raw_unrecognized_and_timestamped(self):
        d=ScoreDiagnostics();l=LiveFragLedger()
        a='Recruit-1 was railed by Player'
        b='Player was blasted into orbit'
        d.line(a,parse_obituary(a),'log1')
        d.line(b,parse_obituary(b),'log1')
        self.assertEqual(len(d.events),1)
        self.assertEqual(d.finish('fraglimit')['unparsed_candidates'][0]['line'],b)
        self.assertEqual(d.raw_lines[0]['log'],'log1')
    def test_changed_snapshots_include_comparison(self):
        d=ScoreDiagnostics();l=LiveFragLedger()
        d.snapshot({'Player':1},l)
        d.snapshot({'Player':1},l)
        l.feed('Recruit-1 was railed by Player')
        d.snapshot({'Player':2},l)
        self.assertEqual(len(d.snapshots),2)
        self.assertEqual(d.snapshots[-1]['differences']['Player'],1)
    def test_save(self):
        d=ScoreDiagnostics()
        with tempfile.TemporaryDirectory() as tmp:
            file=Path(tmp)/'results.json'
            d.save(file,'fraglimit','Player',3)
            self.assertEqual(json.loads(file.read_text())['expected_bots'],3)
    def test_bounded_capture(self):
        d=ScoreDiagnostics()
        from score_diagnostics import MAX_LINES
        d.raw_lines=[{'line':'x'}]*MAX_LINES
        d.line('ignored')
        self.assertEqual(d.truncated,1)
        self.assertEqual(len(d.raw_lines),MAX_LINES)

if __name__=='__main__':unittest.main()
