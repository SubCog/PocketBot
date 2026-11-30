# PocketBot / Challenge objective catalog

Objective object shape (extensible):

```json
{"id": "kill", "type": "kill", "value": 10, "required": true}
```

Optional fields: `weapon`, `target`, `params`, `modifiers` (`survive`, `in_a_row`). Missing `required` defaults to `true`.

Launcher grading (`grade_objectives`): **Win** if every required objective has `status: pass`; **Loss** if any required has `fail`; otherwise **None** (missing file, id mismatch, or required objs only `unknown`/missing — caller falls back to UDP/ledger/manual).

---

## Implemented (spike)

| type | Meaning | Needs |
|------|---------|-------|
| `kill` | Reach N kills/frags | player `kills` / `score` |
| `death_limit` | Finish with ≤ N deaths (FFA win context) | `deaths` + FFA win |
| `win_ffa` | Unique fraglimit leader | scores + `end_reason` |
| `map_clear` | Coop exit / level complete | `ExitLevel` / `end_reason: map_clear` |

Sample CZ tile uses `kill` + `death_limit`. Optional `modifiers: ["survive"]` on `kill` is schema-accepted; treat as `deaths==0` only when present.

---

## Planned — CZ-inspired (map to Q2 where honest)

**Ready once current stats exist:** `killwith`, `winfast` (duration), `kill_streak`, `dominance` (margin), `efficiency` (K/D), `weapon_diversity`, `injure` / `injurewith` (damage_dealt + optional weapon damage later).

**Needs more game systems (catalog only until Q2 analogues exist):** `plant`, `defuse`, `preventdefuse`, `killdefuser`, `rescue` / `rescueall` / …, `killvip`, `killblind`, `headshot` / `headshotwith`.

**Multi-round:** modifiers `in_a_row`; brief `match.min_wins` / `match.win_by` for series matches. Single-map spike ignores them.

---

## Planned — PocketBot-proposed

`survive_time`, `weapon_restriction`, `nemesis`, `revenge`, `teamwork`, `protection`, `escort`, `squad_preservation`, `damage_avoidance`, `item_collection`, `powerup_frags`, `exploration`, `navigation`, `territory`, `resource_restriction`, `monster_elimination`, `boss`, `endurance_waves`, `underdog`.

Each will need future counters (accuracy, items, secrets, locations, flag stats, etc.). None required for this spike.

---

## Planned — CTF mission criteria

Types (future): `capture`, `capture_count`, `return_flag`, `defend_flag`, `flag_carrier_kill`, `win_ctf`, `ctf_margin`.

Result `extras` / per-player fields later: `flag_captures`, `flag_returns`, `flag_carrier_frags`. `end_reason: ctf` reserved. Not implemented in this spike.

---

## Future PocketBot game modes (reporting fit only)

| Mode | Notes | Likely `extras` / player fields |
|------|-------|----------------------------------|
| `lms` | Last man standing; lives or single life | `lives_left`, `elimination_order`, `end_reason: last_standing` |
| `battleroyale` | Zone / loot pressure; LMS-style win | `zone_time`, `placement`, `loot`, squad ids |
| `red_rover` | Side-switching / capture-to-team (TBD) | team transfers, convert counts |
| `freeze_tag` | Frozen until thawed | `frozen`, `thaw_count`, `frozen_time`, `end_reason: all_frozen` |

Objective types can follow later (`win_lms`, `placement_at_least`, `thaw`, …). Spike keeps `mode` / `end_reason` / `extras` open so these are not painted into a dm/coop corner.
