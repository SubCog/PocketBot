"""Bounded diagnostic capture for experimental Challenge Campaign scoring.

Raw console lines and status query snapshots are recorded in arrival order. They
are evidence, not authoritative score events. No raw line is silently counted.
"""
from __future__ import annotations
from datetime import datetime, timezone
from collections import Counter
import json
import re
import time

MAX_LINES = 12000
MAX_LINE_LENGTH = 1024
CANDIDATE = re.compile(r"\b(was|blew|killed|died|drowned|fell|cratered|suicide|telefrag|gibbed|squished|slimed|lava|burned|melted|railed|machinegunned|hit|disintegrated|exploded)\b", re.I)

class ScoreDiagnostics:
    def __init__(self):
        self.started = datetime.now(timezone.utc).isoformat()
        self.start = time.monotonic()
        self.raw_lines = []
        self.snapshots = []
        self.truncated = 0
        self.events = []
        self.end_reason = None
        self.last_status = {}

    def line(self, value, event=None, source=None):
        value = str(value).rstrip('\r\n')[:MAX_LINE_LENGTH]
        if len(self.raw_lines) >= MAX_LINES:
            self.truncated += 1
            return
        entry = {'t': round(time.monotonic()-self.start,3), 'line': value}
        if source: entry['log'] = str(source)
        if event:
            entry['parsed'] = {'kind':event.kind,'attacker':event.attacker,'victim':event.victim}
            self.events.append({'line_index':len(self.raw_lines), **entry['parsed']})
        elif CANDIDATE.search(value):
            entry['candidate'] = True
        self.raw_lines.append(entry)

    def snapshot(self, scores, ledger):
        if not scores:return
        scores={str(k):int(v) for k,v in scores.items()}
        # Keep all changes but avoid accumulating thousands of identical polls.
        if scores == self.last_status:return
        self.last_status=dict(scores)
        self.snapshots.append({'t':round(time.monotonic()-self.start,3),
                               'line_index':len(self.raw_lines), 'scores':scores,
                               'ledger_frags':dict(ledger.frags),
                               'differences':{name:score-ledger.frags.get(name,0)
                                              for name,score in scores.items()}})

    def finish(self, reason, human=None, expected_bots=None):
        self.end_reason=reason
        relevant=[{'index':i,**row} for i,row in enumerate(self.raw_lines)
                  if row.get('candidate') and not row.get('parsed')]
        return {'schema':1,'started_utc':self.started,'end_reason':reason,
                'human':human,'expected_bots':expected_bots,
                'lines':self.raw_lines, 'status_snapshots':self.snapshots,
                'unparsed_candidates':relevant, 'parsed_events':self.events,
                'truncated_lines':self.truncated,
                'note':'Diagnostics, not authoritative final scoring. Logs may omit or delay events.'}

    def save(self,path, reason, human, expected_bots):
        path.parent.mkdir(parents=True,exist_ok=True)
        data=self.finish(reason,human,expected_bots)
        path.write_text(json.dumps(data,indent=2,ensure_ascii=False),encoding='utf-8')
        return data
