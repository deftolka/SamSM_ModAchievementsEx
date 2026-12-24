# Serious Sam: Siberian Mayhem Achievement Enabler

A fork of [SamCollection_ModAchievementsEx](https://github.com/flashintv/SamCollection_ModAchievementsEx) adapted for the Steam version of Serious Sam: Siberian Mayhem.

[Русский](README.ru.md)

## How to use

Download the launcher you need from [downloads](downloads/) and place it in the game's `Bin\x64` folder:

- **SamSM_Unrestricted_ModAchievementsEx.exe** — play with Workshop mods and Steam achievements; restores the in-game **Extras → Achievements** screen.
- **SamSM_ModAchievementsEx.exe** — play the standard game with achievement support when using built-in cheats.

In Steam, open the game's Properties and set Launch Options to the full path of the launcher, followed by `%command%`. Adjust the path to your library:

```text
"D:\SteamLibrary\steamapps\common\Siberian Mayhem\Bin\x64\SamSM_Unrestricted_ModAchievementsEx.exe" %command%
```

Start the game through Steam. To switch modes, change the executable in Launch Options. Keep the provided file names: the launcher uses its name to select the game mode.

## Launcher information

Each executable contains the mod library, so a separate DLL is not required for installation. At startup the library is extracted to a temporary file and loaded into the game; it is removed after normal exit. An abnormal launcher termination may leave the temporary file behind.

Tested with the Windows x64 Steam build **10392717** (engine 628492). Updates to the game may require updating the mod.

## Project information

The mod restores achievement handling in the moddable game and changes the built-in cheat eligibility checks. The moddable achievements screen displays existing Steam progress. Steam must be available.

Both modes were started through Steam. The achievements screen and scrolling were checked; the cheat checks were verified with DryRun. The actual award of a new Steam achievement was not tested.

The release has no diagnostic HTTP bridge. An optional developer build exists separately in the source. Executables are unsigned; antivirus software may flag their runtime modification of the game.

## Building

Build `SamCollection_ModAchievementsEx.sln` for `Release|x64` with Visual Studio/MSVC v145, MSBuild, Windows SDK and Steamworks SDK. Obtain the Steamworks SDK separately from Valve. Place its headers under `dll/thirdparty/steamworks/steam` and `steam_api64.lib` under `dll/thirdparty/steamworks`. In a Visual Studio Developer Command Prompt run `MSBuild.exe SamCollection_ModAchievementsEx.sln -p:Configuration=Release -p:Platform=x64`.

## Credits

- Original project: [flashintv / SamCollection_ModAchievementsEx](https://github.com/flashintv/SamCollection_ModAchievementsEx)
- Signature scanning: learn_more
- [SafetyHook](https://github.com/cursey/safetyhook) and [Zydis](https://github.com/zyantific/zydis) contributors
- Croteam and Timelock Studio for Serious Sam: Siberian Mayhem
- Development assistance: OpenAI Codex (ChatGPT)

This is an unofficial fan project, not affiliated with Croteam, Timelock Studio or Valve. Upstream and third-party licensing and permissions should be verified before redistribution.
