# Kerosene v0.15.6-alpha

<p align="center">
  <img src="https://github.com/user-attachments/assets/eb4a60bf-39e7-4843-a749-6da4acd803c0" alt="Kerosene.gg" width="55%">
</p>

<p align="center">
  <img src="https://github.com/user-attachments/assets/f621d164-2937-499f-af61-2add7eb7fcc9" alt="Kerosene menu: Main Menu, Search All, Favorites, Vehicle and Wardrobe" width="100%">
</p>

<p align="center">
  <a href="https://www.youtube.com/watch?v=_8GTZNQ_laI"><b>▶ Watch the showcase</b></a>
</p>

<p align="center">A free, open-source story-mode menu for <b>GTA VI</b>, built on <b>ViceHook</b>.</p>

<p align="center">
  <b><a href="https://kerosene.gg/download/">Download</a></b> · <a href="https://kerosene.gg">kerosene.gg</a> · <a href="https://kerosene.gg/docs/">Docs</a> · <b>Source:</b> <a href="https://github.com/ACDevkit/Kerosene">GitHub</a> (mirror: <a href="https://git.kerosene.gg/ACDevKit/Kerosene">git.kerosene.gg</a>)
</p>

<p align="center">
  <b>Community:</b> <a href="https://discord.gg/sDN7XhsYy7">Discord</a> · <a href="https://fluxer.gg/FzUNNmdM">Fluxer</a> · <a href="https://www.youtube.com/@GetKerosene">YouTube</a> · <a href="https://x.com/KEROSENEGG">X</a>
</p>

## Download

Kerosene runs on GTA VI 1.0.2.1 (the Xbox Series build). Pick the zip for your emulator:

| You play on | Download |
|---|---|
| **larp** and its forks (Nerr, larp-more-better, larp-amd, MiniXS, LarpCity, bandaid), **Vodka**, **Vodka Continued**, **Tequila**, **vodka-rdna**, **SHADDER** | [`larp.zip`](https://kerosene.gg/download/) |
| **VIctory**, **foxhound**, **Ocean Drive**, **darner** | [`victory-darner.zip`](https://kerosene.gg/download/victory-darner) |
| **Coroq**, **Suspect**, **Leila**, **DarlingLucia**, **VIctory Bogdy**, **clancy-larp**, **Mandy**, **vcrr**, **Kestrel Next**, **ReVIve** | Either one |

## Install

1. Extract the zip anywhere and double-click **`install.bat`**. It finds your game, and tells you if it's the wrong zip.
2. Start the game. The message at the start shows your menu key (**F4** on most emulators), or press **RB + d-pad left** on a pad.

**To update:** close the game and run **`update.bat`** in your `Kerosene` folder. Your settings and saves are kept.

**On Linux:** run `bash install.sh`, and later `bash update.sh`.

Prefer an app? Get the [Kerosene Installer](https://github.com/ACDevkit/Kerosene-Installer/releases/latest). Every menu key, installing by hand and help: the [install docs](https://kerosene.gg/docs/#install).

## New in 0.15.6

- **Mod Shop Anywhere opens on Tequila 1.0**, by [vulcan-raven](https://github.com/vulcan-raven) ([#646](https://github.com/ACDevkit/Kerosene/pull/646); [#638](https://github.com/ACDevkit/Kerosene/issues/638), reported by [jonaaa20](https://github.com/jonaaa20))
- **No more "Kerosene was just reloaded" every time** you open an Anywhere menu ([#637](https://github.com/ACDevkit/Kerosene/issues/637), reported by [tw1st31337](https://github.com/tw1st31337))
- **No more big FPS drop** when Mod Shop Anywhere opens: it loads at your frame rate now, in about 2 seconds. Barber, Nails, Tattoo and Clothes Anywhere do the same
- **The weather you pick stays:** it no longer changes back by itself on Coroq, Vodka Continued and other launchers with a weather fix of their own, and Keep This Weather puts a changed one back at once ([#644](https://github.com/ACDevkit/Kerosene/issues/644), reported by [IAmZT90](https://github.com/IAmZT90))
- **Training locks** no longer wear out your health and stamina ([#617](https://github.com/ACDevkit/Kerosene/issues/617), found by [RadicalInquisitor](https://github.com/RadicalInquisitor))
- **KERO Radio with VISE** should no longer crash the game, by [Ruslik31](https://github.com/Ruslik31) ([#616](https://github.com/ACDevkit/Kerosene/pull/616); [#614](https://github.com/ACDevkit/Kerosene/issues/614))
- **Make It My Personal Vehicle** no longer makes the car disappear, by [fraustiz](https://github.com/fraustiz) ([#419](https://github.com/ACDevkit/Kerosene/pull/419))
- **Searches** find every Turkish i and accented capitals, by [3150214587](https://github.com/3150214587) ([#610](https://github.com/ACDevkit/Kerosene/pull/610); [#542](https://github.com/ACDevkit/Kerosene/issues/542), reported by [bugycugy](https://github.com/bugycugy))
- **No more false virus alarm** over `install.bat`: VirusTotal finds nothing in it or in `update.bat` (0 of 62)
- **ViceHook 0.38.1** in both zips, with [one crash fix](https://github.com/0x000NULL/vicehook/releases/tag/v0.38.1): the game could close when you loaded a save after a failed spawn

Older versions: the [changelog](CHANGELOG.md), or [kerosene.gg/changelog](https://kerosene.gg/changelog/).

## Features

- **Player:** God Mode, Never Hungry, wanted level, Super Jump, Run Speed, Noclip, First Person, cash
- **Model Changer:** become any of 2,540 peds and animals
- **Wardrobe:** all 6,311 pieces plus 10,001 NPC pieces, saved outfits, and the game's own shops anywhere (EXP)
- **Weapons:** all 130 weapons and their variants, every part and finish, saved loadouts, infinite ammo, Aim Assist
- **Vehicles:** all 327 models with pictures, a full Mod Shop, saved vehicles, Handling Tuner, Drivetrain & Sound, Auto Drive, KERO Radio
- **Spawner:** vehicles, peds, bodyguards and 1,627 items
- **Teleport:** your waypoint, 1,414 named places and your own spots
- **World and missions:** time, weather, traffic, Reveal Map, Skip Cutscenes, Auto-Skip When You Fail
- **Spooner and Sandbox:** build scenes with about 4,800 objects, and 24 toys such as Tornado and Black Hole
- **Director tools:** freecam, screenshots, slow motion, 1,424 animations
- **Menu:** Search All, Favorites, hotkeys, 11 languages, themes, addons and the [Workshop](https://kerosene.gg/workshop/)

**EXP** means not confirmed in game yet. The full list, with each feature's status: [docs/FEATURES.md](docs/FEATURES.md).

## Discord Rich Presence

**Discord Rich Presence is on by default.** Turn it off in **Settings > Advanced** to stop sharing.
If Kerosene can't save the change, it keeps sharing off for this session and warns you.
Change any menu setting after fixing file access to retry the save.
With activity sharing enabled in Discord, friends can see **Grand Theft Auto VI**, a line like
**Playing VODKA with Kerosene**, elapsed time and a [Get Kerosene](https://kerosene.gg) button.

Kerosene uses a known launcher name or **Playing with Kerosene** when it can't identify the launcher.
Discord displays the Kerosene badge over the launcher icon where available, or over the GTA VI logo.

You can start Discord after the game. Kerosene pauses its own card while Multi's Rich Presence is on.
To use Kerosene's card instead, turn off **Addons > Multiplayer > Display > Discord Rich Presence**.
The card never includes a username, local path, lobby code or game location.

Kerosene checks the Discord desktop client's signature on Windows. Under Wine or Proton, you can
allow a trusted IPC bridge by setting `KEROSENE_DISCORD_BRIDGE` to the full Windows path of its
executable before starting the game. The bridge must expose its process ID to Wine.

## Controls

| | Keyboard | Pad (Xbox / PlayStation) |
|---|---|---|
| Open / close | your emulator's key | RB + d-pad left (R1 + left) |
| Move / change a value | Arrows | d-pad |
| Select / back | Enter / Backspace | A / B (cross / circle) |
| Search All / add to Favorites | / and = | in the Main Menu |

Change them in **Settings > Hotkeys**. All of them: the [hotkey docs](https://kerosene.gg/docs/#hotkeys).

## Make something

- **Addons:** the [addons guide](https://kerosene.gg/docs/addons/) and [Street Race](examples/street-race/README.md), a whole example game
- **Themes:** the [themes guide](https://kerosene.gg/docs/themes/)
- **Translations:** [docs/TRANSLATING.md](docs/TRANSLATING.md)
- **Kerosene itself:** install Visual Studio 2022 or newer with **Desktop development with C++** and run `build.bat`. More: [docs/DEVELOPING.md](docs/DEVELOPING.md)

## Credits

Thank you to everyone who sent code, translations and reports: [docs/CREDITS.md](docs/CREDITS.md).

Kerosene runs on [ViceHook](https://github.com/0x000NULL/vicehook) (MIT). It also uses:

- ScriptHook VI's GTA VI NativeDB ([CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)): native names
- [GTA VI Landmarks Data](https://map.gtadb.org) by gtadb.org and contributors ([CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)): places, reformatted with regions and categories added
- [SafetyHook](https://github.com/cursey/safetyhook), [Zydis](https://github.com/zyantific/zydis), [bcpack-rs](https://github.com/Ahmet-Dedeler/bcpack-rs), [silicon-rans](https://github.com/microsoft/silicon-rans), [vicerpf](https://github.com/0x000NULL/vicerpf), the ViceViewerVI / OpenVI-CE name list, and research from [VIper Manual Transmission](https://github.com/viper-mods/mod-manual-transmission)

Details and licences: [release/THIRD-PARTY.txt](release/THIRD-PARTY.txt).

## Licence

[MIT](LICENSE), copyright (c) 2026 ACDevkit and the Kerosene contributors. Forks are welcome: keep the licence and the third-party credits.

Kerosene is for story mode only, has no game files in it, and is not affiliated with Rockstar Games or Take-Two.
