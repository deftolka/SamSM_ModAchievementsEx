# Serious Sam: Siberian Mayhem Achievement Enabler

A fork of [SamCollection_ModAchievementsEx](https://github.com/flashintv/SamCollection_ModAchievementsEx) adapted for the Steam version of Serious Sam: Siberian Mayhem.

[Русский](README.ru.md)

## How to use

Download the launcher you want from [releases](https://github.com/deftolka/SamSM_ModAchievementsEx/releases/tag/v1) and place it in the game's `Bin\x64` folder:

- **SamSM_Unrestricted_ModAchievementsEx.exe** — play with Workshop mods and Steam achievements; restores the in-game **Extras → Achievements** screen.
- **SamSM_ModAchievementsEx.exe** — play the standard game with achievement support when using built-in cheats.

In Steam, open the game's Properties and set Launch Options. Replace `<library path>` with the drive and folder where your Steam library is installed:

For Workshop mods:

```text
"<library path>\steamapps\common\Siberian Mayhem\Bin\x64\SamSM_Unrestricted_ModAchievementsEx.exe" %command%
```

For the standard game:

```text
"<library path>\steamapps\common\Siberian Mayhem\Bin\x64\SamSM_ModAchievementsEx.exe" %command%
```

For example, if the library is on drive D: in `D:\SteamLibrary`, replace `<library path>` with `D:\SteamLibrary`. Start the game through Steam. Keep the provided file names: the launcher uses its name to select the game mode.

## Launcher information

Each executable contains the mod library, so a separate DLL is not required for installation. At startup the library is extracted to a temporary file and loaded into the game; it is removed after normal exit.

Tested with the Windows x64 Steam build **10392717** (engine 628492). Updates to the game may require updating the mod.

## Project information

The mod restores achievement handling in the moddable game and changes the built-in cheat eligibility checks. The moddable achievements screen displays existing Steam progress. Steam must be available.

Both modes were tested through Steam. The achievements screen and scrolling were checked, and achievements were successfully earned while playing with mods.

## Credits

- Original project: [flashintv / SamCollection_ModAchievementsEx](https://github.com/flashintv/SamCollection_ModAchievementsEx)
- Signature scanning: learn_more
- [SafetyHook](https://github.com/cursey/safetyhook) and [Zydis](https://github.com/zyantific/zydis) contributors
- Croteam and Timelock Studio for Serious Sam: Siberian Mayhem
- Chief engineer: ChatGPT (OpenAI)
