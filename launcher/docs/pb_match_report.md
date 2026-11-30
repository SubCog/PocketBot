# PocketBot match report schema (v1)

Fixed filenames in the PocketBot mod folder (`GameDirRelativePath`):

| File | Direction | Role |
|------|-----------|------|
| `pb_challenge.json` | Launcher → DLL | Mission brief |
| `pb_match_result.json` | DLL → launcher | Authoritative outcome **and** match-end signal |

**Compatibility:** bump `schema` only on breaking renames/removals. Readers ignore unknown keys; writers may add fields without a bump. Do not hard-enum `mode` or `end_reason` in parsers.

## Brief envelope (`pb_challenge.json`)

| Field | Type | Notes |
|-------|------|-------|
| `schema` | int | `1` |
| `challenge_id` | string | Tile index + title slug + unix ms |
| `kind` | string | `deathmatch` \| `pocketbot` \| `objectives` |
| `map` | string | Map basename |
| `fraglimit` | int | 0 = none |
| `timelimit` | int | Minutes; 0 = none |
| `bot_num` | int | Bot count |
| `match` | object? | Optional `{ min_wins?, win_by? }` (series; unused by FFA spike) |
| `objectives` | array | Objective objects (see `pb_objectives.md`) |

Objective object: `id`, `type`, optional `value` / `weapon` / `target` / `params` / `modifiers`, `required` (default `true`).

## Result envelope (`pb_match_result.json`)

| Field | Type | Notes |
|-------|------|-------|
| `schema` | int | `1` |
| `challenge_id` | string | Must match brief |
| `mode` | string | Writers may emit `dm` \| `coop`; readers accept any |
| `map` | string | |
| `end_reason` | string | Open string (`fraglimit`, `timelimit`, `map_clear`, `ctf`, …) |
| `duration_sec` | number | |
| `objectives` | array | `[{id, type, status, progress?, value?}]` — unknown types → `status: unknown` |
| `players` | array | Per-player stats |
| `extras` | object | Mode-specific bags (LMS/BR/freeze/CTF later) |

### Per-player fields

- Identity: `name`, `bot`, `team`
- Core: `score`, `kills`, `deaths`, `suicides`
- Streaks: `kill_streak_max`, `kill_streak_end`
- Weapons: `weapon_kills` map (`blaster`, `shotgun`, `sshotgun`, `machinegun`, `chaingun`, `grenade`, `grenadelauncher`, `rocket`, `hyperblaster`, `railgun`, `bfg`, `telefrag`, `other`)
- Damage: `damage_dealt`, `damage_taken`
- Health: `health_end`
- `extras`: `{}` for later counters

## Atomic write

DLL writes `pb_match_result.json.tmp` then renames to `pb_match_result.json` so the launcher poller never reads a half-written JSON. Launcher clears any stale result before writing a new brief.

## Mode extensibility

Alternate PocketBot modes hang mode-specific data under top-level `extras` and optional per-player `extras` so LMS / battle royale / freeze tag / CTF do not force a schema bump. See `pb_objectives.md` for planned mode notes.

## Campaign progress store (launcher AppData)

The mod folder stays a **mailbox only** (`pb_challenge.json` / `pb_match_result.json`). Durable PocketBot campaign clears live next to `library.json`:

`%APPDATA%/EraserUltraLauncher/pocketbot_campaign_progress.json` (or `~/.config/EraserUltraLauncher/` on non-Windows).

On a successful freeplay / campaign `map_clear` whose `challenge_id` matches the brief, the launcher merges into `mods.<ModName>.units.<id>.maps.<map>`: sets `cleared`, increments `plays` / `clears`, updates `best.*` (min duration/deaths; max secrets / monster / rescue counts), and replaces `continue` from `result.extras.continue` or `result.continue` when present. Challenge Campaign match-result polling is unchanged and takes priority when `awaiting_result` is set.
