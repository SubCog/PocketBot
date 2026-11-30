# PocketBot

One download for the launcher and the KMQuake2 engine source.

```text
Start Launcher.bat    opens the launcher
launcher/             PocketBot launcher
quake2/               KMQuake2 engine and game-mod source
```

The PocketBot game mod inside the engine tree is `quake2/kmq2_mods/PocketBot`.

## Play

1. Install Python 3.10 or newer, including Tkinter.
2. Install Quake II and a KMQuake2-style engine yourself. This download does not include the commercial game files.
3. Double-click `Start Launcher.bat`.
4. In Setup, choose your Quake II executable and the `pocketbot` mod folder beside it.

Saved maps, bots, and settings stay in `%APPDATA%\EraserUltraLauncher\`. Replacing this folder does not reset them.

## Build the game DLL

Open `quake2/kmq2_mods/PocketBot/pocketbot_2010.sln` and build **Release | Win32**. That produces `kmq2gamex86.dll` next to the project. Copy it into the `pocketbot` mod folder of your Quake II install. The engine projects under `quake2/projects` are separate and are not required to build this DLL.
