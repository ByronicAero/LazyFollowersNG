# Lazy Followers NG

A rewrite of [Lazy Followers](https://www.nexusmods.com/skyrimspecialedition/mods/43312) 0.42.3 by [LazyGirl](https://www.nexusmods.com/profile/LazyGirl?gameId=1704) as an SKSE plugin. The old Papyrus scripts and MCM are gone. Everything now runs in C++, and the menus live in **SKSE Menu Framework**.

It comes with its own updated copy of `LazyFollowers.esp` and uses the same files and folders as the original, so your presets, NPC files and config carry over.

Version 1.5.11. Made and tested on Skyrim **AE 1.6.1170**, and also tested on **SE 1.5.97** and **AE 1.7.104**.

## Requirements

| Mod | Version I tested with |
|---|---|
| Skyrim Special Edition / Anniversary Edition | 1.6.1170 (also works on 1.5.97 and 1.7.104) |
| SKSE64 | the one for your game version (1.6.1170: 2.2.6, 1.7.104: 2.3.x) |
| Address Library for SKSE Plugins | the one for your game version (1.6.1170: 13.0 All in one, 1.7.104: its 1.7.104 files) |
| SKSE Menu Framework | 3.23 |
| RaceMenu | the one for your game version (1.6.1170: 0.4.20, 1.7.104: 0.5.0.0 beta, see Known issues) |

Optional:

| Mod | Version | What it adds |
|---|---|---|
| Erin Race | 1.4.28 (interface version 6 or newer) | the Erin Preset option (Erin's extra presets). New on 1.7.104, see Known issues |

Recommended:

| Mod | Why |
|---|---|
| Relationship Dialogue Overhaul - RDO SE | lots more follower dialogue |
| Relationship Dialogue Overhaul - Update and MCM | the RDO update and its MCM |

Both work fine with Lazy Followers NG. Your followers get RDO's lines in their own voice.

You **don't** need the original Lazy Followers, since this mod brings its own esp. You also don't need SkyUI / MCM, JContainers, PapyrusUtil, powerofthree's Papyrus Extender or Mu Dynamic NPC Replacer for it any more.

## Features

**Pages.** You'll find them in SKSE Menu Framework under "Lazy Followers", or in their own window with a hotkey.

- **Followers**
  - The list only shows followers you're using, by name and base form ID, and you can search it. Add Follower takes the next free slot.
  - Shows how far away the selected follower is and where she is.
  - Appearance: name, preset, race and voice, all as searchable drop-downs. Races and voices from mods show which plugin they come from, like "Nord UBE [UBE_AllRace.esp]". Female / Male Voice have the original mod's voices, and every other voice is under Other Voice.
  - Picking a preset also picks the race it was made for, marked with a blue "Recommended" in the Race list. Some older presets don't show their race (UBE ones, for example). Save them again to add it. Apply Settings puts the preset on and brings the follower to you, unless she's already next to you. A green "Applied" shows when your choices match what she has, and marks her current pick in every drop-down (search "Applied" to find it).
  - Her sex follows the preset. If the preset doesn't say, the voice decides.
  - Erin Preset (only with Erin Race installed, and only for Erin-race followers): puts one of Erin's extra presets on her: extra tints, eye colours, skin and face part tweaks. It goes on or off after you close the menu.
  - With ShowRaceMenu NPC (1.0.66 or newer), a look you edit there shows on your follower while that mod is on. Her own preset and race are kept, so she goes back to them when you turn it off.
  - Keep in New Game (with Pre Summon): she comes back in a new game once you close RaceMenu.
  - With Nether's Follower Framework (NFF) installed: Summon makes her your follower, but doesn't add her to NFF. To get NFF's menu (outfits, "I need a moment of your time (NFF)" and so on), talk to her and pick "Follow me".
  - NFF's **"Add to Framework (Import)"** is for followers with their own follower system, like Sofia, that NFF can't recruit the normal way. It's hidden on normal Lazy Followers followers, because "Follow me" is all they need. If you Import an NPC that has her own follower system, NFF and her own mod will both manage her, so only do it if that's what you want.
  - NFF 2.8.6b has a bug where its talk options don't show on a **new game** until you save and load. Lazy Followers NG fixes that while the game starts. NFF's own files aren't changed.
  - Also on this page: NPC Preset, the actions (Summon, Teleport, Storage, Remove, Copy Kit with Auto Equip and Include Equipment), Apply to All / Summon All, Combat Style and Class.
  - Storage sends a follower away without losing anything: preset, name, voice, stats, spells and gear all stay. Summon brings her back exactly as she was. A taken-over NPC goes home instead and stays taken over. She's dismissed from whatever she follows you through (NFF, her own mod or the base game), keeps her outfit and clothes, and Summon recruits her there again. If another follower mod still has her, you'll get a message saying which one.
- **Stats**: stats and skills. Each one has a Reset (back to what it was before you changed it), plus Reset All.
- **Spells**: a folder per magic school with search, and the list of spells you added (right-click one to remove it).
- **Combat Styles**: the 10 Lazy Followers combat styles with all their values. The Follower section opens that follower's style.
- **Settings**
  - Nearby Actors with Save Actor Preset: save the RaceMenu look and face tint of anyone nearby, no console needed. The race is saved with it, so picking that preset later also picks the right race (Save Player Preset does the same). Whoever you selected in the console, or else whoever you're looking at, is ticked for you.
    - Saving under a name you already used overwrites that preset. If you edited it with ShowRaceMenu NPC, that edit is replaced too, and you're told before you save. Press Apply Settings to see the new look on your follower.
  - RaceMenu Mode, behaviour options, Config / NPC files and logging. RaceMenu Mode decides what a preset brings over, and you add the numbers up: 1 overlays, 2 body, 4 bone sizes like head size and height, 8 skin. The default 11 is the original mod's and leaves out bone sizes. Set it to 15 to get everything.
  - Safe Mode (off by default): followers come back without their presets. Use it when a save or a new game crashes because of a follower's look. You can turn it on at the main menu before loading, and everyone gets their look back when you turn it off.
    - Followers with Keep in New Game don't come into a new game you start in Safe Mode. They stay on the list for your next new game. The Followers page shows who was left out; right-click one to take it off the list.
    - Or hold Alt + R, load the save or start a new game, and let go once the loading screen shows. That's Safe Mode for that game only: the box is ticked and greyed out until you load again. You can change the key under Hotkeys. With ShowRaceMenu NPC, this also keeps looks you edited there off your followers. Its own Safe Mode key (Alt + F) covers the other NPCs.
  - Keep Clothes (on by default): followers keep wearing what you left them in. The game stops putting the best clothes they carry back on when they load in, change area or get summoned (also after Storage). Outfit manager mods that dress followers themselves still work as usual.
  - Presets: one table with all your RaceMenu presets. Search it and tick as many as you like. Right-click to Hide (renames the .jslot, .dds and .nif to .hidden, nothing gets deleted), Unhide or Delete. Hidden ones are greyed out. ShowRaceMenu NPC's working files (`SRMNPC_...`) aren't listed here or in the Preset list, and their files are never touched.
  - Hotkeys (each with Clear, one key each):
    - open the pages as tabs in their own window
    - summon the selected follower
    - summon all followers
    - save your own look as a preset (it asks for a name, like `skee preset-save`)
    - open the ticked actor's inventory (an NPC's as a trade window, your own as normal; press it again to close it)
    - open Nearby Actors in its own window
    - send the follower you're looking at to Storage
    - Safe Mode (Alt + R by default, with a Reset button): hold it while loading a save or starting a new game

Stats, Combat Styles and Settings have a search box at the top.

**Seeing every item**

These lists are **off by default**. Turn them on in Settings > Inventory: Full Inventory NPC and Full Inventory Player.

- With Full Inventory NPC on, Open NPC Inventory (a hotkey) shows everything an NPC carries, including what the game normally hides: non-playable items like skins, body and physics add-ons, mod items, and her outfit pieces. Your side of that trade window does the same with Full Inventory Player on. Children keep the normal lists. Chests, looting, pickpocketing and trading through dialogue work like in the base game.
- With Full Inventory Player on, your own inventory (Tab / I, or Open NPC Inventory on yourself) shows every item, non-playable ones too. That includes things other mods hide on purpose, like body physics objects.
- If you have ShowRaceMenu NPC, its own Full Inventory boxes and its own Open NPC Inventory and Inventory Equip Toggle hotkeys are used. The ones here are greyed out and do nothing.
- Settings > Plugin Status: the version, the mods it works with (green means installed) and every warning or error since the game started (the details are in LazyFollowersNG.log). It also warns you if RaceMenu 0.5.0 (beta) is installed.
- Inventory Equip Toggle (Settings > Hotkey, Ctrl by default): hold it and click an item, or Take / Give, in a living NPC's trade window. On her side she puts the weapon, armor, ammo or torch on or takes it off. On your side it's given to her and she puts it on. She may switch back to her own outfit later.
- If you take a follower's outfit pieces, the game puts her outfit back on her.

**Modded follower voices**

- Give a follower the voice of a voiced-follower mod (Sofia or Severa, for example) and she says that mod's own lines: greetings, her answers to Follow / Wait / Trade / Part ways, and the mod's "Can I talk to you?" topics. Lines the mod never recorded stay silent.
- Override: with that voice picked, the mod's real NPC can take the follower's place. She gets the follower's preset, race and name, and keeps her own voice, quests and dialogue. You can set her stats, spells, combat style and class like any other follower. Remove gives her back her own look, name, outfit, style, class, armor and weapons, dismisses her from her own mod or NFF (so it won't bring her back), and sends her home. Override can move from one follower to another. Pick a voice that isn't hers (EvenToned, say) and the Override box disappears. Apply Settings then gives her back, and a normal follower slot takes the preset with that voice.
- Override also works with a base-game voice that only one NPC has, like Serana's (`DLC1SeranaVoice`). The real Serana becomes your follower with all her own dialogue. She's part of the Dawnguard questline though, so taking her over while a quest still needs her can cause trouble.
- An NPC with her own follower system (like Sofia) is recruited, told to wait and dismissed with her own dialogue. Follower frameworks like NFF won't list her, and the Followers page tells you that. With Walk With Me installed she's registered with it while she follows you, so she shows up on its Party page.
- If a follower gets two talk options with the same text from different mods (like "Follow me. I need your help." from the base game and from Relationship Dialogue Overhaul), the mod's one gets its short name added: "Follow me. I need your help. (RDO)".

**Known issues**

- Skyrim 1.7.104 with RaceMenu 0.5.0 (beta): RaceMenu doesn't put paints or overlays on anyone, and doesn't save a face tint .dds with a preset. Lazy Followers NG saves the tint itself when you use Save Player Preset, so faces get the right colours. Paints stay missing until RaceMenu gets fixed.
- Skyrim 1.7.104: Erin presets on followers are new there. Erin Race used to crash when one went on an NPC, and Lazy Followers NG now works around that. RaceMenu for 1.7.104 is still a beta, so if a save keeps crashing, turn on Safe Mode (Settings > Behaviour, also at the main menu), load it and take the Erin preset off. On other 1.7 versions, and with RaceMenu 0.5 on any other Skyrim, the Erin Preset option is still off.
- Face colours of a preset you overwrote can stay the old ones until you restart the game, because Skyrim keeps textures it already loaded.
- Presets saved from an Erin character before 1.5.10 can leave a follower without a head after a restart. Save the preset again to fix it.

**What's different from the original mod**

- 100 follower slots, and any slot can be male or female (it follows the preset).
- New races and voices show up straight away. The old lists were stored in your save and went out of date.
- Save Actor Preset can't crash the game any more (the old `skee preset-save` console way could).
- A body you set later (OBody and so on) stays. The preset's body only goes on with Apply Settings, Apply to All or NPC Preset, not on every load.
- Settings are shared by all your saves (one file), like other SKSE Menu Framework mods.
- There's no Shouts page. The old MCM itself warned it could corrupt saves.

## The esp

`data/LazyFollowers.esp` is LazyGirl's original esp with a few changes for this plugin:

- all Papyrus scripts removed (the DLL does their job now)
- 20 more follower slots (100 in total)
- ESL-flagged (ESPFE), so it doesn't take up a load order slot. Its form IDs were renumbered to 0x800-0x8FD.

It keeps the same file name, so it replaces the original esp. Because the form IDs changed, followers already in slots in an existing save don't carry over. Export them to NPC files first and load them back after switching. NPC files and the co-save from the old esp are converted to the new IDs automatically. The esp is used and changed under the original mod's permissions (modify and re-release with credit), and the build puts it in the zip.

## Installing

1. If you have the old Lazy Followers, disable it in your mod manager. Keep its Overwrite / output files, because your presets, NPC files and config are in there.
2. Install the zip (the plugin DLL plus the updated esp).

About existing saves: the old scripts stored each follower's preset and name in the save, and that part is lost. Re-apply the presets on the Followers page. Or, before switching, save your followers with the old MCM's "Save each NPC separately" and load them back with NPC Preset.

Files the mod writes (paths are inside `Data`; with MO2 new files end up in Overwrite):

- `SKSE/Plugins/LazyFollowers/LazyFollowersNGSettings.json` (settings and hotkeys) and `LazyFollowersNGKeep.json` (Keep in New Game)
- the old mod's config and NPC files, in the same folder
- presets, in `SKSE/Plugins/CharGen/Exported` and `Textures/CharGen/Exported`
- two helper files: `SKSE/Plugins/CharGen/LazyFollowers/Clean.jslot` (an empty RaceMenu preset) and `SKSE/Plugins/LazyFollowers/ErinReset.ini`

Up to 1.5.3 these were in folders called `LazyFollowersNG` (`SKSE/Plugins/LazyFollowersNG` and `SKSE/Plugins/CharGen/LazyFollowersNG`). Those aren't used any more and you can delete them.

The log is at `Documents\My Games\Skyrim Special Edition\SKSE\LazyFollowersNG.log`.

## Crashing

If your save or a new game keeps crashing, a follower's look could be the cause. Try Safe Mode:

1. At the main menu, hold **Alt + R**.
2. Load your save or start a new game while holding it.
3. Let go once the loading screen shows.

In a save, your followers are still there, just without their presets. In a new game, followers with Keep in New Game stay out. They stay on the list for your next new game.

You can also tick Safe Mode at the main menu: SKSE Menu Framework > Lazy Followers > Settings. It stays on until you untick it.

If your save loads with Safe Mode on:

- Pick another preset for the follower that caused it and press Apply Settings, or remove them.
- Save, then load that save without the key. Everyone gets their look back.

If a new game only works with Safe Mode on:

- On the Followers page, right-click the follower under Left Out and take them off the list.

If it still crashes, it's probably something else, like another mod, a follower's gear, or a follower from another mod. Try an older save.

## Building

You need:

- Visual Studio 2022 or 2026 (or its Build Tools) with "Desktop development with C++" (that includes CMake and Ninja)
- Git for Windows
- [vcpkg](https://github.com/microsoft/vcpkg), with the `VCPKG_ROOT` environment variable pointing to it:
  ```
  git clone https://github.com/microsoft/vcpkg
  vcpkg\bootstrap-vcpkg.bat -disableMetrics
  set VCPKG_ROOT=<full path to that vcpkg folder>
  ```

Then open an **x64 Native Tools Command Prompt** in this folder and run:

```
cmake --preset release
cmake --build --preset release
```

It uses CommonLibSSE-NG 20.1, which also reads the Address Library format of Skyrim 1.7.99 and newer. The first run downloads CommonLibSSE-NG, spdlog, nlohmann-json, rapidcsv and zlib. The finished mod folder (`SKSE\Plugins\LazyFollowersNG.dll` plus `LazyFollowers.esp`) ends up in `build/release/package/`. Zip what's inside to install it with a mod manager. Don't use a folder path with `&` in it.

## Layout

| Folder | What's in it |
|---|---|
| `src` | `main.cpp` (SKSE messages). The follower logic, split by feature: `LFInternal.h` (shared declarations), `LF.cpp` (setup, menu, settings), `LFCore.cpp` (slot state, helpers), `LFAppearance.cpp` (presets, face tint, Erin preset), `LFOtherMods.cpp` (NFF, followers' own follower systems, Wayfarer), `LFSlots.cpp` (reset, summon, lists), `LFSave.cpp` (co-save, settings, Keep in New Game), `LFActions.cpp` (Apply Settings, Summon / Storage / Dismiss, Copy Kit), `LFInventory.cpp` (Open NPC Inventory, every-item lists, Keep Clothes), `LFFiles.cpp` (combat styles, config / NPC files, Nearby Actors, Save Actor Preset). Then `Files.cpp` (JSON files, presets), `Papyrus.cpp` (safe Papyrus calls), `Tint.cpp` (face tint to .dds), `Menu.cpp` (the pages and windows), `Hotkey.cpp` (hotkeys), `Status.cpp` (Plugin Status), `Voice.cpp` (modded follower voices), `LipLog.cpp` (lip-sync diagnostics) |
| `include` | precompiled header, SKSE Menu Framework header |
| `data` | the updated `LazyFollowers.esp` (goes into the zip) |

## Credits

- [LazyGirl](https://www.nexusmods.com/profile/LazyGirl?gameId=1704), who made [Lazy Followers](https://www.nexusmods.com/skyrimspecialedition/mods/43312): the original mod, its esp, and the scripts and MCM this plugin is based on.
- CommonLibSSE-NG, SKSE, SKSE Menu Framework, RaceMenu, and Erin Race (for its extra preset interface).
- Written with the help of Claude (Anthropic), an AI assistant.
