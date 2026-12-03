# PocketBot

PocketBot is a Quake II bot mod and a launcher for it. The mod is a continuation of Eraser. The launcher runs deathmatch, cooperative campaign play, and challenges on KMQuake2.

Download the playable Windows build from the [latest release](https://github.com/SubCog/PocketBot/releases/latest). The launcher title shows the number in `VERSION`. That number is the GitHub release tag.

Each release includes `PocketBot_Launcher.exe`, the 32-bit and 64-bit PocketBot game DLLs, Eraser's `chat.txt`, route files, and extra player models under `baseq2/players`. It does not include Quake II's commercial game files. You need your own Quake II installation, and KMQuake2 from Knightmare. Use `kmquake2.exe` with `kmq2gamex86.dll`, or `kmquake2_x64.exe` with `kmq2gamex64.dll`.

## Lineage

PocketBot stands on three earlier projects. Their readmes and licenses are still in this tree and are listed at the bottom.

1. **Eraser**, by Ryan Feltrin (Ridah).
2. **Eraser Ultra**, by Anthony Jacques (AnthonyJ).
3. **Eraser Ultra 0.48**, adapted for KMQuake2 by Knightmare.
4. **PocketBot**, by SubCog.

KMQuake2 itself is Knightmare's enhanced Quake II engine. Download it from [his site](https://www.markshan.com/knightmare/). PocketBot's game changes live in the DLL.

Ryan Feltrin required this notice in any modified Eraser:

> The Eraser Bot is a product of Ryan Feltrin, and is available from the Eraser Bot homepage, at http://impact.frag.com.
>
> This program is a modification of the Eraser Bot, and is therefore in NO WAY supported by Ryan Feltrin.
>
> This program MUST NOT be sold in ANY form. If you have paid for this product, you should contact Ryan Feltrin immediately, via the Eraser Bot homepage.

## Get running

1. Install Quake II. PocketBot does not ship `pak0.pak` or any other retail game data.
2. Download KMQuake2 (`kmquake2.exe` or `kmquake2_x64.exe`) from [Knightmare's site](https://www.markshan.com/knightmare/). If the launcher opens and the game folder has neither engine, it offers the latest test build from [kmq2.toastednet.org](http://kmq2.toastednet.org/download_testbuilds.htm).
3. Download the [latest PocketBot release](https://github.com/SubCog/PocketBot/releases/latest). Copy its `pocketbot` folder next to `kmquake2.exe`. That folder holds the game DLL, `chat.txt`, and the route files. Copy each folder inside the release's `baseq2/players` into your Quake II `baseq2/players` directory, and leave the stock `male`, `female`, and `cyborg` folders in place. Those extras are Amber and Faerie by Brian Collins, and Beelzabub by Citrus Frog. Each folder includes its original readme.
4. Start `PocketBot_Launcher.exe` from the release. In Settings → General, choose `kmquake2.exe`. The `pocketbot` folder sits beside it. Settings → Downloads can fetch maps, player models, sounds, environments, textures, and the Q2Max high-res texture pak from tastyspleen.net. Each pack has its own download, and the page remembers when it was installed. Install them into the Quake II folders, or put the baseq2 portion into the pocketbot folder only.

Maps, bot pools, ratings, and challenge progress are stored in `%APPDATA%\EraserUltraLauncher\`. Replacing this folder does not reset them. The launcher writes its own config into the mod folder when you launch. It does not replace Quake II's `config.cfg` or `autoexec.cfg`.

## The launcher

The left side lists Campaign Coop, Arena, Challenges, and Settings. Campaign Coop is first.

**Arena** is deathmatch and CTF. The map library scans the game install, shows route coverage, and can fill the bot count from the map. Families group filename packs such as stock Quake II, Maric, and Le Ray. Authors can be searched and starred. Older copies of the same map can be hidden. Level rating is 5 Excellent down through 1 Bad.

**Campaign Coop** is PocketBot cooperative play: squad companions, rescued prisoners, enemy bots, loadouts, and a leash. Use map loadouts is on by default: every map starts with the shotgun, the machinegun joins at base3, and each later gun stays in the kit. Uncheck it to start with the blaster and keep only weapons you pick up. `pocketbots` is on for this mode. `P` stows or deploys everyone. `O` deploys one. `K` deploys one rescue and `L` stows or deploys rescues. `N` deploys one companion and `M` stows or deploys companions. `+` and `-` change the tether. Keypad `+` and `-` scale the HUD.

**Challenges** are single missions. A tile can be deathmatch, PocketBot coop, or an objectives mission. Stars and best times are kept per difficulty.

Arena uses the PocketBot DLL with `pocketbots 0`, so campaign rescue and the leash stay off and the game plays as Eraser Ultra deathmatch. Settings is in the left nav. General holds the game executable and the update check. Game Settings holds field of view, the frame cap, and player preferences. Downloads fetches Tastyspleen packs and can fetch and share route files. Check for updates looks on GitHub for a newer PocketBot release.

In Arena, bot count is either a fixed number or the map's route score times **Bot density**. Density `1` keeps the map's number. `1.5` is half again as many. `0.5` is half.

## Route building

On a deathmatch map, PocketBot can walk a route before the match. The route file is one `.rt3` per map, shared by single-player and deathmatch. Real pickups count: weapons, ammo, armor, powerups, and large health. Shards, small health, and pickups in lava or slime do not. The percentage uses the original item list.

Fetch and share route files is on by default. Queued maps are checked against the shared collection before launch. Sync reads both `pocketbot/routes` and `baseq2/routes` and uploads the richer copy. A richer shared route is downloaded. Save downloaded routes to, on Settings → Downloads, chooses the PocketBot folder or the Quake II folder. It starts on the PocketBot folder. Download all shared routes pulls the whole collection.

While mapping, bots are held.

| Key | Action |
| --- | --- |
| 1 | Hop between spawn pads. Restarts the 30 second auto-hop. |
| 2 | Pause or resume auto-hop. |
| 3 | Show or hide the node network. |
| 0 | Save and start the match before the route is finished. |
| FIRE | Start the match once both requirements below are met. |

FIRE starts the match when 60% of counted items are linked and every deathmatch spawn pad is on the same walked route. A route that already loads at 60% or more skips the walk. Recording continues in the background until every counted item is linked or the node table is full. Deathmatch stops learning at 100% of counted items. Single-player and coop do not stop at 100%.

After the roster is in, bots may run. Frags and the match clock do not count yet. When the roster is full, a 3 second countdown plays, map items are restored, everyone is respawned, and then the match scores.

The saved route stores a suggested player count. Travel time is the size. Openness lowers the count on maps where a typical node can see too many others. The launcher and the DLL use the same formula. `pb_map_bots 1` applies that bot count, multiplied by `pb_bot_density`, when the match is allowed to start.

## PocketBot cvars

These are the cvars added for PocketBot. The launcher writes the ones it exposes. Defaults below are what the DLL registers.

`pocketbots` is latched. `0` is Arena match mode: Ultra-style deathmatch, no campaign rescue or leash. `1` is campaign coop. While it is on, the DLL turns friendly fire off and turns the observer off.

| Cvar | Default | Role |
| --- | --- | --- |
| `pocketbots` | `0` | `0` match mode, `1` campaign coop |
| `pb_map_bots` | `0` | `1` sets `bot_num` from the route's suggested count |
| `pb_bot_density` | `1` | Multiplier for that count, clamped 0–4 |
| `pb_squad_skill` | `1` | Skill for squad companions |
| `pb_rescue_skill` | `1` | Skill for rescued bots |
| `pb_enemy_skill` | `1` | Skill for enemy bots |
| `pb_loadout` | `1` | `1` uses `loadouts.cfg` player kits. The campaign checkbox writes `0` for a blaster start |
| `pb_carry_default` | `16` | Default carry limit |
| `pb_leash_level` | `3` | Companion leash, 1–10 |
| `pb_leash_min` | `1` | Lowest leash level |
| `pb_leash_max` | `10` | Highest leash level |
| `pb_leash_step` | `200` | Units per leash level |
| `pb_tether_policy` | `0` | `0` is the soft leash |
| `pb_tether_breach_time` | `7` | Seconds outside the leash before it acts |
| `pb_human_items` | `1` | Companions yield nearby pickups to a living human |
| `pb_human_item_radius` | `224` | That yield radius |
| `pb_max_deployed_squad` | `0` | Squad deploy cap. `0` does not add a cap |
| `pb_max_deployed_rescue` | `4` | Rescued-bot deploy cap |
| `pb_fx` | `1` | PocketBot effects |
| `pb_rescue_skins` | `male/grunt` | Skins used for rescued prisoners |
| `pb_rescue_names` | empty | Optional names for rescued bots |
| `pb_rescue_lives` | `1` | `1` is one life. `0` is unlimited |
| `pb_rescue_health` | `100` | Rescued bot health |
| `pb_rescue_inject_min` | `0` | Minimum injections before a prisoner can be rescued |
| `pb_enemy_num` | `0` | Enemy bot count |
| `pb_enemy_leash` | `3` | Enemy leash level |
| `pb_enemy_lives` | `1` | Enemy lives |
| `pb_enemy_health` | `100` | Enemy health |
| `pb_enemy_pickup` | `1` | Enemies may pick up items |

Campaign play also reads `loadouts.cfg` in the mod folder. The copy in `quake2/kmq2_mods/PocketBot/loadouts.cfg` is the stock kit list.

Eraser still owns the general bot cvars: `bot_num`, `bot_free_clients`, `bot_chat`, `bot_calc_nodes`, `bot_auto_skill`, `bot_allow_client_commands`, `bot_show_connect_info`, `bot_debug`, `bot_tarzan`, and `bot_optimize`. Eraser Ultra's offhand grapple uses the `sk_hook_*` cvars. During route mapping the grapple is held so the mapping keys are not also a hook shot.

## Earlier readmes

These files shipped with the earlier projects and are unchanged in this tree.

Eraser and Eraser Ultra:

- Ryan Feltrin's notice is in `quake2/kmq2_mods/PocketBot/bot_ai.c` and is quoted above.
- Id's limited game-source license for the mod tree: `quake2/kmq2_mods/PocketBot/license.txt` and `quake2/kmq2_mods/ultra/license.txt`.

KMQuake2, by Knightmare:

- `quake2/kmquake2.txt`
- `quake2/kmquake2_changelog.txt`
- `quake2/kmquake2_lazarus.txt`
- `quake2/kmq2_hud_scripting.txt`
- `quake2/kmq2_md3_scripting.txt`
- `quake2/kmq2_misc_scripting.txt`
- `quake2/buglist.txt`
- `quake2/todo.txt`

Quake II 3.21 source:

- `quake2/id_readme.txt`
- `quake2/gnu_license.txt`
- `quake2/3.21_Changes.txt`
- `quake2/game/readme.txt`

Launcher notes from the Eraser Ultra launcher, which this launcher grew out of:

- `launcher/README.md`
- `launcher/GAMEPLAY_BALANCE_NOTES.md`
- `launcher/WEAPON_REFERENCES.md`
- `launcher/docs/pb_match_report.md`
- `launcher/docs/pb_objectives.md`
- `launcher/CHANGES_v0.4.md` through `launcher/CHANGES_v0.7.0.md`

Other game mods that came with the KMQuake2 tree keep their own readmes under `quake2/kmq2_mods/` (`3zb2`, `awaken2`, `dday`, `missionpack`, `zaero`). Library licenses stay next to jpeg, png, zlib, ogg, and jsmn.
