"""Conservative, session-scoped real-time score ledger from Eraser Ultra obituaries.

Diagnostic: game console lines aren't a canonical scoring feed. Unrecognized
obituaries are counted for review, not silently converted into frag deltas.
"""
from __future__ import annotations
import re
from dataclasses import dataclass
from collections import defaultdict

# Explicit Quake II ClientObituary() phrases (id Software 3.19), plus
# Eraser Ultra phrases observed in the user's actual match diagnostics.
# The console log is not an authoritative scoreboard; unknown phrases remain
# unresolved rather than being assigned to imaginary players.
# Keep the attacker and victim *strictly* validated to reject console noise.
KILL_BY = re.compile(
    r"^(?P<victim>.+?) was (?P<method>cut in half|railed|machinegunned|melted|gunned down|blown away|blasted|popped|shredded|disintegrated) by (?P<source>.+?)\.?$",
    re.I,
)
# These verbs omit 'was ... by' in the original game. Match the weapon suffix
# exactly so e.g. an arbitrary 'feels' console line can't award a frag.
KILL_SUFFIXES = (
    ("ate", "rocket"),
    ("almost dodged", "rocket"),
    ("saw the pretty lights from", "BFG"),
    ("couldn't hide from", "BFG"),
    ("caught", "handgrenade"),
    ("didn't see", "handgrenade"),
    ("feels", "pain"),
    ("tried to invade", "personal space"),
)
SUFFIX_KILLS = tuple(
    re.compile(r"^(?P<victim>.+?) " + re.escape(verb) +
               r" (?P<attacker>.+?)'s " + re.escape(suffix) + r"\.?$", re.I)
    for verb,suffix in KILL_SUFFIXES
)
# Exact original environment, self-damage and generic death messages.
PENALTY_PHRASES = (
    'suicides', 'cratered', 'was squished', 'sank like a rock',
    'melted', 'does a back flip into the lava', 'blew up',
    'found a way out', 'saw the light', 'got blasted',
    'was in the wrong place', 'tried to put the pin back in',
    'tripped on her own grenade', 'tripped on his own grenade',
    'blew herself up', 'blew himself up', 'blew themselves up',
    'should have used a smaller gun', 'killed herself',
    'killed himself', 'killed themselves', 'died',
)
PENALTIES = tuple(re.compile(r"^(?P<victim>.+?) " + re.escape(phrase) + r"\.?$", re.I)
                  for phrase in sorted(PENALTY_PHRASES, key=len, reverse=True))
# Yamagi can concatenate a UDP diagnostic to an obituary without newline.
# Strip only this *specific* known corruption; never promote arbitrary text.
NET_PREFIX = re.compile(r"^NET_GetPacket: WSAECONNRESET from \[127\.0\.0\.1\]:\d+(?=.+? (?:was |almost dodged |ate |caught |feels |tried to invade |saw the pretty lights from |didn't see |couldn't hide from ))", re.I)
VALID_NAME = re.compile(r"^[^\r\n\x00-\x1f:<>]{1,64}$")


def clean_obituary_line(line: str) -> str:
    return NET_PREFIX.sub('', line.strip(), count=1)


@dataclass(frozen=True)
class FragEvent:
    kind: str
    victim: str
    attacker: str = ''
    source: str = ''


def _make_event(victim: str, attacker: str, original: str) -> FragEvent | None:
    victim, attacker = victim.strip(), attacker.strip()
    if not VALID_NAME.fullmatch(victim) or not VALID_NAME.fullmatch(attacker):
        return None
    if attacker.casefold() == victim.casefold():
        return FragEvent('self', victim, attacker, original)
    return FragEvent('kill', victim, attacker, original)


def parse_obituary(line: str) -> FragEvent | None:
    line = clean_obituary_line(line)
    m = KILL_BY.fullmatch(line)
    if m:
        source = m['source'].strip()
        # The suffix is added by original game code for named weapons. Preserve
        # the full player name when the source has no possessive suffix.
        attacker = source.rsplit("'s ", 1)[0] if "'s " in source else source
        return _make_event(m['victim'], attacker, line)
    for pattern in SUFFIX_KILLS:
        m = pattern.fullmatch(line)
        if m:
            return _make_event(m['victim'], m['attacker'], line)
    for pattern in PENALTIES:
        m = pattern.fullmatch(line)
        if m:
            victim = m['victim'].strip()
            if VALID_NAME.fullmatch(victim):
                return FragEvent('self', victim, victim, line)
    return None


# This is a diagnostic flagger, NOT a score parser: be deliberately generous
# here, so unknown mod-specific causes keep auto-win disabled.
POSSIBLE_OBITUARY = re.compile(
    r"\b(?:was |almost dodged |blew (?:himself|herself|themselves) up|"
    r"tripped on |suicides|cratered|sank like a rock|does a back flip|"
    r"found a way out|saw the light|got blasted|saw the pretty lights|"
    r"killed (?:himself|herself|themselves)|tried to put the pin|"
    r"should have used|ate |caught |didn't see |couldn't hide from |"
    r"tried to invade |feels |died\.)",
    re.I,
)

class LiveFragLedger:
    """Applies one line once as delivered by the active log tailer."""
    def __init__(self):
        self.frags=defaultdict(int)
        self.kills=defaultdict(int)
        self.deaths=defaultdict(int)
        self.seen=set()
        self.events=[]
        self.unrecognized=[]
        self.frozen=False

    def feed(self,line: str) -> bool:
        if self.frozen:return False
        event=parse_obituary(line)
        if event is None:
            # Only flag plausible obituaries; normal console chatter ignored.
            if POSSIBLE_OBITUARY.search(line) and len(self.unrecognized)<100 and not line.startswith((']', 'stufftext:')) and not line.startswith(('NET_GetPacket:', 'Packet ')) and not re.match(r'^[^\s:]{1,64}:\s',line):
                self.unrecognized.append(line.strip())
            return False
        self.events.append(event)
        self.seen.add(event.victim)
        self.seen.add(event.attacker)
        self.deaths[event.victim]+=1
        if event.kind=='kill':
            self.frags[event.attacker]+=1
            self.kills[event.attacker]+=1
        elif event.kind=='self':
            self.frags[event.victim]-=1
        return True

    def freeze(self): self.frozen=True

    def standings(self):
        return sorted(((name,self.frags[name],self.kills[name],self.deaths[name]) for name in self.seen),
                      key=lambda row:(-row[1],row[0].casefold()))

    def summary(self):
        return {'net_frag_estimates':dict(self.frags),'kills':dict(self.kills),
                'deaths':dict(self.deaths),'event_count':len(self.events),
                'unrecognized_obituaries':list(self.unrecognized), 'source':'live_console_obituaries_unverified'}
