"""Read-only local Quake II status probing and conservative log-based score estimates."""
from __future__ import annotations
import re
import socket
from event_ledger import parse_obituary

PLAYER_RE = re.compile(r'^\s*(-?\d+)\s+(-?\d+)\s+"([^"\r\n]{1,128})"\s*$')
# This is NOT a complete obituary grammar. Only count unambiguous opponent kills.
OBITUARY_RE = re.compile(
    r'^(.{1,64}?) was (?:cut in half|railed|machinegunned|melted) by (.{1,100})$',
    re.IGNORECASE,
)

def parse_status_packet(data: bytes) -> dict[str, int]:
    if not data.startswith(b'\xff\xff\xff\xff'):
        return {}
    content = data[4:].decode('latin1', errors='replace')
    if not (content.startswith('print\n') or content.startswith('statusResponse\n')):
        return {}
    players = {}
    for line in content.splitlines()[1:]:
        match = PLAYER_RE.fullmatch(line)
        if match:
            score, _ping, name = match.groups()
            players[name] = int(score)
    return players

def query_quake2_status(port: int, timeout: float = .20) -> dict[str, int]:
    """One localhost-only status request; no gameplay commands sent."""
    if not (1024 <= int(port) <= 65535):
        return {}
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.settimeout(timeout)
        sock.sendto(b'\xff\xff\xff\xffstatus\n', ('127.0.0.1', int(port)))
        try:
            data, (host, _port) = sock.recvfrom(8192)
        except (socket.timeout, OSError):
            return {}
        if host != '127.0.0.1':
            return {}
        return parse_status_packet(data)

def obituary_attacker(line: str) -> str | None:
    """Reuse the event ledger grammar so human and bot counts agree."""
    event = parse_obituary(line)
    return event.attacker if event and event.kind == 'kill' else None

def estimated_scores(snapshot: dict[str,int], observed_since_snapshot: dict[str,int]) -> dict[str,int]:
    """Only adjust players present in the last status snapshot.

    This is an estimate: event-log timing may lag status polling; missing bots,
    environmental deaths, and score penalties are not recovered.
    """
    return {name:score + observed_since_snapshot.get(name,0)
            for name,score in snapshot.items()}

def has_complete_roster(scores: dict[str,int], expected_bots: int, human: str) -> bool:
    """Require a human and at least the configured number of distinct bots."""
    return bool(human and human in scores and len(scores)>=expected_bots+1)

def assess_result(scores: dict[str, int], player_name: str, end_reason: str,
                  fraglimit: int, expected_bots: int = 0) -> str | None:
    """Only authoritative, full-roster snapshots can automatically decide a match."""
    if not end_reason or not has_complete_roster(scores,expected_bots,player_name):
        return None
    max_score=max(scores.values())
    leaders=[name for name,value in scores.items() if value==max_score]
    if len(leaders)!=1:
        return None
    if end_reason=='fraglimit' and (fraglimit<=0 or max_score<fraglimit):
        return None
    return 'Win' if leaders[0]==player_name else 'Loss'


def assess_ledger_fraglimit(ledger, player_name: str, end_reason: str,
                            fraglimit: int, last_server_scores: dict[str,int] | None = None) -> str | None:
    """Conservative FFA winner detection from an uninterrupted event ledger.

    Validates that the unique leader reached the configured frag limit, no
    plausible scoring message went unparsed, and network snapshots do not
    contradict the event-derived human score. Other match types remain manual.
    """
    if end_reason != 'fraglimit' or fraglimit <= 0 or not player_name:
        return None
    if not ledger.frozen or ledger.unrecognized or not ledger.events:
        return None
    standings=ledger.standings()
    if len(standings)<2:
        return None
    scores={name:net for name,net,_,_ in standings}
    human=next((name for name in scores if name.casefold()==player_name.casefold()),None)
    if human is None:
        return None
    # A higher authoritative snapshot means an obituary was missed.
    for name,score in (last_server_scores or {}).items():
        if name.casefold()==human.casefold() and score > scores[human]:
            return None
    high=max(scores.values())
    leaders=[name for name,value in scores.items() if value == high]
    if len(leaders)!=1 or high != fraglimit:
        return None
    # A frag-limit message plus a unique ledger leader on the threshold is
    # sufficient for a provisional FFA result, not for team or custom modes.
    return 'Win' if leaders[0]==human else 'Loss'
