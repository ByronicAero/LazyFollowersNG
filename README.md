# Lazy Followers NG

An SKSE plugin that replaces [Lazy Followers](https://www.nexusmods.com/skyrimspecialedition/mods/43312) 0.42.3 by [LazyGirl](https://www.nexusmods.com/profile/LazyGirl?gameId=1704): its Papyrus scripts and MCM are now C++ and **SKSE Menu Framework** pages.
It uses its own modified copy of `LazyFollowers.esp` and the same files and folders as the original mod, so presets, NPC files and the config carry over.

Version 1.5.7. Built and tested on Skyrim **AE 1.6.1170**, and also tested on **SE 1.5.97** and **AE 1.7.104** (CommonLibSSE-NG 20.1 with Address Library, which also reads the 1.7.99+ format). What runs where:

| Part | 1.5.97 | 1.6.1170 | 1.7.104 |
|---|---|---|---|
| Followers, presets, voices, Storage, NFF, Keep Clothes | yes | yes | yes |
| Every-item inventory lists + Equip / Unequip Key | no | yes | yes |
| Modded voices in the talk menu (greetings / answers) | no | yes | no |
| Erin Preset | yes | yes | switched off (see Known issues) |
| Clearing a taken-over NPC's race-change face on Remove | no | yes | no |

## Requirements

| Mod | Version (tested) |
|---|---|
| Skyrim Special Edition / Anniversary Edition | 1.6.1170 (also tested: 1.5.97, 1.7.104) |
| SKSE64 | the one for your game version (1.6.1170: 2.2.6; 1.7.104: 2.3.x) |
| Address Library for SKSE Plugins | the one for your game version (1.6.1170: 13.0 All in one; 1.7.104: its 1.7.104 files) |
| SKSE Menu Framework | 3.23 |
| RaceMenu | the one for your game version (1.6.1170: 0.4.20; 1.7.104: 0.5.0.0 beta, see Known issues) |

Optional:

| Mod | Version (tested) | For |
|---|---|---|
| Erin Race | 1.4.28 (its interface version 6 or newer) | the Erin Preset row (Erin race extra presets; switched off on 1.7.104, see Known issues) |

Recommended:

| Mod | For |
|---|---|
| Relationship Dialogue Overhaul - RDO SE | more and better follower dialogue |
| Relationship Dialogue Overhaul - Update and MCM | the RDO update and its MCM |

Both work with Lazy Followers NG's followers: they get RDO's follower lines in their own voice.

The original Lazy Followers mod is **not** needed: this mod brings its own esp.
No longer needed: SkyUI / MCM, JContainers, PapyrusUtil, powerofthree's Papyrus Extender, Mu Dynamic NPC Replacer.

## Features

**Pages** (SKSE Menu Framework section "Lazy Followers", or their own window with a hotkey):

- **Followers**
  - The Follower list shows only followers in use: name and base form ID, searchable. Add Follower takes the next free slot.
  - Distance and location of the selected follower.
  - Appearance: name, preset, race and Female / Male / Other Voice, all searchable drop-downs. Races and voices from mods show their plugin, e.g. "Nord UBE [UBE_AllRace.esp]"; base-game ones have no tag. Female / Male Voice list the original mod's voices, every other voice is under Other Voice. Picking a preset switches Race to the race it was made for. Apply Settings applies the preset, then brings the follower to you (not when it is already next to you). A green "Applied" shows next to Apply Settings while the choices match what the follower has, and on the follower's current entry in every drop-down (search "Applied" to find it).
  - The follower's sex follows the preset; when the preset doesn't say, the picked voice decides.
  - Erin Preset (with the Erin race installed, only for Erin-race followers): loads an Erin race extra preset (extra tints, eye colour set, skin, head-part adjust) on the follower.
  - Keep in New Game (with Pre Summon): the follower comes back in a new game once RaceMenu closes.
  - With Nether's Follower Framework (NFF) installed, Summon also recruits the follower in NFF (like saying "Follow me"), so NFF's menu shows at once: outfits, "I need a moment of your time (NFF)" and the rest. Not for an NPC with her own follower system (e.g. Sofia).
  - NFF's talk option **"Add to Framework (Import)"** is NFF's way to take over a follower that has her own follower system (e.g. Sofia), which NFF can't recruit normally. Lazy Followers' followers don't need it: they are normal NFF followers ("Follow me", or Summon). On an NPC with her own follower system, Import makes NFF and her own mod both manage her - only use it if you want that.
  - NPC Preset, Actions (Summon, Teleport, Storage, Remove, Copy Kit with Auto Equip and Include Equipment), Apply to All / Summon All, Combat Style and Class.
  - Storage: sends a follower to storage without losing anything (preset, name, voice, stats, spells, gear); Summon brings her back as she was. A taken-over NPC is sent home instead and stays taken over: she is dismissed in the follower system she follows you through (Nether's Follower Framework, her own mod or the game's), keeps her outfit and the clothes she wore, and Summon recruits her there again. If another follower mod still holds her, a notice names it.
- **Stats**: stats and skills, each with Reset (back to the value before you changed it) and Reset All.
- **Spells**: a folder per magic school with search, and a list of added spells (right-click removes one).
- **Combat Styles**: the 10 Lazy Followers combat styles with all their values, and a Follower section that opens that follower's style.
- **Settings**:
  - Nearby Actors with Save Actor Preset: saves any nearby actor's RaceMenu look and face tint, no console needed. The actor selected in the console, or else the actor you look at, is ticked by itself.
  - RaceMenu Mode, behaviour options, Config / NPC data files, logging. RaceMenu Mode adds up what a preset brings over (1 overlays, 2 body, 4 bone sizes such as head size and height, 8 skin); the default 11 is the original mod's and leaves out bone sizes - set 15 to bring everything over.
  - Keep Clothes (on by default): followers keep the clothes you leave them in. The game no longer puts the best clothes they carry back on when they load in, change area or are summoned (also after Storage). Mods that dress followers themselves (outfit managers) are not stopped.
  - Presets: one table of all RaceMenu presets (search, tick any number). Right-click: Hide (its .jslot, .dds and .nif are renamed to .hidden, nothing deleted), Unhide, Delete. Hidden ones are greyed out. ShowRaceMenu NPC's working files (`SRMNPC_...`) are left out of this table and the Preset list (their files are not touched).
  - Hotkeys (each with Clear and Reset; one key per hotkey): open the pages as tabs in a window of their own; summon the selected follower; summon all followers; save your own look as a preset (asks a name, like `skee preset-save`); open the inventory of the ticked actor (an NPC's as a trade window, your own as normal; the hotkey again closes it); open Nearby Actors in a window of its own; send the follower you look at to Storage.

Stats, Combat Styles and Settings have a search box at the top.

**Inventory: every item**

- Open NPC Inventory (hotkey) on an NPC lists everything it carries, also items the game hides: non-playable items (skins, body / physics add-ons, mod items) and its outfit pieces. Your side of that trade window lists everything too. A child's trade window keeps the game's normal lists. Chests, looting, pickpocketing and trading through dialogue stay as in the game.
- Your own inventory (Tab / I, or Open NPC Inventory on yourself) always lists every item, non-playable ones included.
- Settings > Inventory: Full Inventory Player and Full Inventory NPC turn either part off (back to the game's normal lists). With ShowRaceMenu NPC installed, its own Full Inventory boxes decide and these two are greyed out.
- Settings > Plugin Status: version, the mods it works with (green = installed) and every warning / error since the game started (details in LazyFollowersNG.log). It also warns when RaceMenu 0.5.0 (beta) is installed.
- Equip / Unequip Key (Settings > Hotkey, Ctrl by default): hold it and click an item (or Take / Give) in a living NPC's trade window. On the NPC's side the NPC puts the weapon / armor / ammo / torch on or takes it off; on your side it is given and put on. The NPC may switch back to its own outfit later.
- Taking a follower's outfit pieces makes the game put her outfit back on her.

**Modded follower voices**

- A follower given the voice type of a voiced-follower mod (for example Sofia or Severa) says that mod's own lines: greetings, Follow / Wait / Trade / Part ways answers and its "Can I talk to you?" topics. Lines the mod has no recording for are silenced.
- Override: with that voice picked, the mod's real NPC can take the follower's place. She gets the follower's preset, race and name, and keeps her own voice, quests and dialogue. Stats, spells, combat style and class can be set on her like on a slot follower. Remove gives back her own look, name, outfit, style, class and her own armor / weapons, dismisses her in her own mod or Nether's Follower Framework (so it doesn't bring her back) and sends her back to her own place. Override can move from one follower to another. Picking a voice that is not hers (e.g. EvenToned) hides the Override box; Apply Settings then gives her back and a normal follower slot takes the preset with that voice.
- Override also works with a base-game voice that belongs to one single NPC, such as Serana's (`DLC1SeranaVoice`): the real Serana becomes the follower with all her own dialogue. She is part of the Dawnguard questline, so taking her over while a quest still needs her can clash with it.
- An NPC with her own follower system (e.g. Sofia) is recruited, told to wait and dismissed with her own dialogue; follower frameworks like NFF don't list her, and the Followers page says so. With Walk With Me installed she is registered with it while she follows you, so its Party page lists her.
- When a follower gets two talk options with the same text from different mods (e.g. "Follow me. I need your help." from the game and from Relationship Dialogue Overhaul), the one from the mod gets the mod's short name: "Follow me. I need your help. (RDO)".

**Known issues**

- Skyrim 1.7.104 with RaceMenu 0.5.0 (beta): RaceMenu puts no paints / overlays on anyone and writes no face tint .dds with a preset. Lazy Followers NG writes the tint .dds itself (Save Player Preset), so faces get the right colours; paints stay missing until RaceMenu is fixed.
- Skyrim 1.7.104: Erin Race crashes when an Erin preset goes on an NPC (inside Erin Race; the same preset works on 1.6.1170), so the Erin Preset row is switched off on Skyrim 1.7 and with RaceMenu 0.5. A follower keeps the Erin preset you picked for when it's fixed.
- Nether's Follower Framework on a **new game**: the follower is in NFF, but NFF's own talk options ("I need a moment of your time (NFF)", outfits) show only after saving and loading once.

**Changes from the original mod**

- 100 follower slots; any slot can be male or female (the sex follows the applied preset).
- New races and voices show up right away (the old lists lived in the save and went out of date).
- "Save Actor Preset" can no longer crash the game (the old `skee preset-save` console route could).
- A body preset applied later (OBody etc.) is kept: the preset's body is only applied by Apply Settings / Apply to All / NPC Preset, not on every load.
- Settings are global (one file for every save), like other SKSE Menu Framework mods.
- The Shouts page is left out (the MCM itself warned it could corrupt saves).

## The esp

`data/LazyFollowers.esp` is LazyGirl's original esp, modified for this plugin:

- all Papyrus scripts removed (the DLL does their work)
- 20 follower slots added (100 in all)
- ESL-flagged (ESPFE, takes no load order slot): its form IDs were renumbered to 0x800-0x8FD

The file name is unchanged, so it replaces the original esp. Because the form IDs changed, a game save with followers already in slots does not carry them over: export them to NPC files first and load them back after switching. NPC files and the co-save written with the old esp are translated to the new IDs. It is used and modified under the original mod's permissions (modify and re-release with credit). The build packs it into the zip.

## Installing

1. If you have the old Lazy Followers installed, disable it in your mod manager. Keep its Overwrite / output files: presets, NPC files and the config live there.
2. Install the zip (the plugin DLL plus the modified esp).

Existing saves: the old scripts kept each follower's preset and name in the save, so that part is lost. Re-apply presets on the Followers page, or save your followers with the old MCM's "Save each NPC separately" before switching and load them with NPC Preset.

Files the mod writes (paths in `Data`; with MO2 new files go to Overwrite): `SKSE/Plugins/LazyFollowers/LazyFollowersNGSettings.json` (settings + hotkeys) and `LazyFollowersNGKeep.json` (Keep in New Game), the old mod's config / NPC files in the same folder, presets in `SKSE/Plugins/CharGen/Exported` + `Textures/CharGen/Exported`, and two helper files: `SKSE/Plugins/CharGen/LazyFollowers/Clean.jslot` (an empty RaceMenu preset) and `SKSE/Plugins/LazyFollowers/ErinReset.ini`. Up to 1.5.3 these were in folders named `LazyFollowersNG` (`SKSE/Plugins/LazyFollowersNG`, `SKSE/Plugins/CharGen/LazyFollowersNG`); those old folders are no longer used and can be deleted. Log: `Documents\My Games\Skyrim Special Edition\SKSE\LazyFollowersNG.log`.

## Building

Needs:

- Visual Studio 2022 or 2026 (or its Build Tools) with "Desktop development with C++" (includes CMake and Ninja)
- Git for Windows
- [vcpkg](https://github.com/microsoft/vcpkg), with the `VCPKG_ROOT` environment variable pointing to it:
  ```
  git clone https://github.com/microsoft/vcpkg
  vcpkg\bootstrap-vcpkg.bat -disableMetrics
  set VCPKG_ROOT=<full path to that vcpkg folder>
  ```

Then, in an **x64 Native Tools Command Prompt** opened in this folder:

```
cmake --preset release
cmake --build --preset release
```

CommonLibSSE-NG, spdlog, nlohmann-json, rapidcsv and zlib are downloaded on the first run. The ready-to-install mod folder (`SKSE\Plugins\LazyFollowersNG.dll` + `LazyFollowers.esp`) is `build/release/package/`; zip its contents to install it with a mod manager. The folder path must not contain `&`.

## Layout

| Folder | What |
|---|---|
| `src` | `main.cpp` (SKSE messages); the follower logic split by feature: `LFInternal.h` (shared declarations), `LF.cpp` (setup, menu, settings), `LFCore.cpp` (slot state, helpers), `LFAppearance.cpp` (presets, face tint, Erin preset), `LFOtherMods.cpp` (NFF, own follower systems, Wayfarer), `LFSlots.cpp` (reset, summon, lists), `LFSave.cpp` (co-save, settings, Keep in New Game), `LFActions.cpp` (Apply Settings, Summon / Storage / Dismiss, Copy Kit), `LFInventory.cpp` (Open NPC Inventory, every-item lists, Keep Clothes), `LFFiles.cpp` (combat styles, config / NPC files, Nearby Actors, Save Actor Preset); `Files.cpp` (JSON files, presets), `Papyrus.cpp` (safe Papyrus calls), `Tint.cpp` (face tint to .dds), `Menu.cpp` (the pages and the windows), `Hotkey.cpp` (hotkeys), `Status.cpp` (Plugin Status), `Voice.cpp` (modded follower voices), `LipLog.cpp` (lip-sync diagnostics) |
| `include` | precompiled header, SKSE Menu Framework header |
| `data` | the modified `LazyFollowers.esp` (packed into the zip) |

## Credits

- [LazyGirl](https://www.nexusmods.com/profile/LazyGirl?gameId=1704), creator of [Lazy Followers](https://www.nexusmods.com/skyrimspecialedition/mods/43312): the original mod, its esp, and the scripts and MCM this plugin re-implements.
- CommonLibSSE-NG, SKSE, SKSE Menu Framework, RaceMenu, Erin Race (its extra preset interface).
- Written with the help of Claude (Anthropic), an AI assistant.
