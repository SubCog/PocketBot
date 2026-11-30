# Eraser Ultra Launcher v0.5.3 — launch crash fix

## Fixed

- Pressing **Launch Quake II** with the classic config profile and gameplay balance enabled no longer throws `UnboundLocalError: cannot access local variable 'PROFILE_CLASSIC'`.
- Root cause: a redundant `from balance import PROFILE_CLASSIC` statement inside `Launcher.launch()` caused Python to treat an already imported constant as a local name throughout the function. Removed the redundant local import.

## Verification

- All 32 automated tests pass, including two new callback regression tests:
  - A missing executable now shows its normal error instead of crashing.
  - A fake Quake II installation successfully exercises the real launch callback through config writing, map-queue creation, and the (mocked) game-process invocation.
- Tk window startup smoke test.

## Upgrade

Unzip the new release to a fresh folder and run `Start Launcher.bat`. Existing map library, saved settings, favorites, and queue are kept separately in `%APPDATA%\EraserUltraLauncher\library.json`.

The game itself is not included. Actual in-game mechanics still require a working mod installation to verify. This is a targeted hotfix; the previously discussed integration of player/bot damage fields into the Weapon Roster is not included yet.
