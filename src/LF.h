#pragma once

// LF - Lazy Followers' logic, moved from its Papyrus scripts (_LazyFollowersActorScript, _MCMScript,
// _ConfigManager, _PlayerScript) into C++. LazyFollowers.esp still provides the follower slots (100
// since NG 1.1: Tools/add_slots.py added 20 to the FLST),
// form lists, globals, faction, sandbox package and storage cell; its scripts are stripped.
// State that the scripts kept in the save (preset, name, race, voice...) is kept in the SKSE co-save.
// Threads: the menu (render thread) reads a Snapshot and queues actions; all game work runs on the main
// thread (SKSE tasks) or the Papyrus VM (Papyrus.h).

namespace LF
{
    constexpr int kStyles = 10;       // _LazyFollowersCombatStyles: LazyFollowersCS1..CS10
    constexpr int kStyleValues = 24;  // values per combat style (same order as the MCM's getCombatStyleData)

    // One entry of a drop-down list: a form and its display name. group = the spell's magic school (Spells
    // page folders, see kSpellSchools), 0 for other lists.
    struct Choice
    {
        RE::FormID  id = 0;
        std::string name;
        int         group = 0;
    };

    // Spells page folders: the school of a spell's costliest effect; the last one = everything else.
    constexpr std::array<const char*, 6> kSpellSchools{ "Alteration", "Conjuration", "Destruction", "Illusion", "Restoration", "Other" };

    // A follower slot (one of the 100 actors). Empty preset = unused slot, like the scripts' myPreset == "".
    // female = the sex in use (NG: set from the applied preset, any slot can be male or female);
    // defaultFemale = the esp's, restored by Remove.
    struct Slot
    {
        RE::FormID  ref = 0;         // the slot's actor reference (ACHR in LazyFollowers.esp)
        RE::FormID  base = 0;        // its base NPC (shown in the Follower drop-down)
        std::string defaultName;     // the esp values, restored by Remove
        RE::FormID  defaultRace = 0;
        RE::FormID  defaultVoice = 0;
        RE::FormID  defaultStyle = 0;
        RE::FormID  defaultClass = 0;
        bool        defaultFemale = false;
        bool        female = false;

        std::string             name;      // preset name = the follower's name
        std::string             preset;    // RaceMenu preset, "../Exported/<file without .jslot>"
        std::string             headMesh;  // "" or the preset's .nif (then RaceMenu's head-mesh functions are used)
        RE::FormID              race = 0;
        RE::FormID              voice = 0;
        RE::FormID              style = 0;
        RE::FormID              npcClass = 0;
        std::vector<RE::FormID> spells;
        bool                    added = false;  // NG: in the Followers list (Add Follower) but no preset applied yet
        bool                    keep = false;   // NG (user): "Keep in New Game" - written to the keep file, back in a new game
        bool                    preSummon = false;  // NG (user): "Pre Summon" - a new game brings the kept follower to the player
        std::vector<RE::FormID> dress;  // (142, user: gear off after Storage / summon) worn before our move rebuilt its 3D - put back after (co-save DRES)
        bool                    home = false;  // NG (user): a taken-over NPC sent home by Storage (no Storage button) until a summon (co-save HOME)
        // NG (user: Vicky kept following after Storage): the follower system Storage dismissed a taken-over NPC from -
        // Summon NPC recruits it there again (co-save RJIN). Kind 0 = none, 1 = NFF RecruitFollower, 2 = quest script SetFollower.
        std::uint8_t            rejoinKind = 0;
        RE::FormID              rejoinQuest = 0;
        std::string             rejoinScript;
        std::string             rejoinAlias;  // kind 2: the alias property that held it (must be free for the re-recruit)
        std::string             erinPreset;  // NG (user): Erin race extra preset "<file>.ini" in Data/SKSE/Plugins/ErinRace/Preset ("" = none)
        // NG 1.2 (user, like PROTEUS): a real NPC of the game (e.g. Sofia) instead of a Lazy Followers slot actor -
        // made by Apply Settings when a slot gets a modded voice whose own NPC is in the game. It gets preset, race
        // and sex (and a nickname if one is applied later) - it keeps its own voice, name, dialogue, scripts and
        // follower quest. ref = 0: free entry. Defaults = the NPC's own values when it was added (Remove).
        bool real = false;
        RE::FormID defaultSkin = 0;  // NG 1.2: a real NPC's own skin (WNAM), off while it has a preset (ApplyRealSkin)
        RE::FormID defaultHair = 0;   // NG 1.2: the base NPC's own hair colour form (Remove; real NPCs: RestoreHeadData)
        bool       moddedVoice = false;  // NG 1.2: snapshot only - a real NPC whose own voice is modded (e.g. Sofia: the Override box is shown)
        RE::FormID defaultOutfit = 0;  // NG 1.2: its own default outfit (DOFT), off while it has a preset (it wears the follower's gear)
        std::map<std::string, float> statDefaults;  // NG: Stats page values changed -> their value before (Reset)
        // NG (SKSE source, PapyrusWornObject.cpp: SetDisplayName with force empties the name's message / quest link):
        // a real NPC's own reference name data (ExtraTextDisplayData) from before it was taken over, put back exactly
        // on give-back. textSaved = captured (ClaimReal; co-save RTXT).
        bool         textSaved = false;
        bool         textHad = false;      // it had a reference name at all (else the extra data is removed again)
        std::string  textName;
        RE::FormID   textMessage = 0;      // BGSMessage the name comes from (quest alias names)
        RE::FormID   textQuest = 0;        // quest that owns the name
        std::int32_t textInstance = -1;
        float        textTemper = 1.0f;

        // NG (user video 2026-11-21 15-36-10: Sofia naked after a give-back): a real NPC's own armor / weapons / ammo
        // taken off at the take-over (TransferGear) - form + count, and which of them it wore; given back on give-back
        // (RestoreRealLook). Co-save OWNG.
        std::vector<std::pair<RE::FormID, std::int32_t>> ownGear;
        std::vector<RE::FormID>                          ownWorn;

        bool Active() const { return !preset.empty(); }
        bool Listed() const { return Active() || added; }  // shown in the Follower drop-down
    };

    // What the menu shows about a slot right now (read on the main thread).
    struct SlotLive
    {
        bool enabled = false;    // not disabled (= not in storage)
        bool loaded = false;     // 3D loaded (near the player)
        bool following = false;  // CurrentFollowerFaction rank >= 1
    };

    // Lists for the drop-downs, rebuilt when a game loads and when the Followers page opens.
    struct Lists
    {
        std::vector<Choice>      races;         // every playable race in the load order + races met
        std::vector<Choice>      femaleVoices;  // _LazyFollowersFemaleVoices + voices met
        std::vector<Choice>      maleVoices;
        std::vector<Choice>      otherVoices;   // NG: every other voice type of the load order (modded voices...)
        std::unordered_set<RE::FormID> ownSystemVoices;  // NG (user, 136): owned voices whose NPC's plugin has its own follower system (Sofia's) - the line under Apply Settings
        std::unordered_set<RE::FormID> ownedVoices;  // NG (user): modded voices a unique NPC of the game uses (e.g. Sofia's) - the Override box shows for them
        std::vector<Choice>      classes;       // _LazyFollowersClasses
        std::vector<Choice>      spells;        // _LazyFollowersSpells (+ all playable spells when loaded)
        std::vector<std::string> presets;       // Data/SKSE/Plugins/CharGen/Exported/*.jslot
        std::unordered_map<std::string, RE::FormID> presetRaces;  // NG (user): "<name>.jslot" -> the race it was made for (only known ones)
        std::vector<std::string> hiddenPresets; // NG: the same folder's *.jslot.hidden (Settings > Presets > Unhide)
        std::vector<std::string> npcPresets;    // Data/SKSE/Plugins/LazyFollowers/LazyFollowersNPCs/*.json
        std::vector<std::string> erinPresets;   // NG (user): Data/SKSE/Plugins/ErinRace/Preset/*.ini - empty when the Erin race is not installed
        bool                     erinBlocked = false;  // (173) Erin Preset off on this game (Skyrim 1.7+ or RaceMenu 0.5): Erin Race crashes
        std::unordered_set<RE::FormID> erinRaces;  // NG (user): the Erin races (ErinRace.esm / editor ID "ErinRace...") - Erin Preset shows only for them
    };

    constexpr int kStatCount = 12;   // WeaponSpeedMult ... MagickaRate (Stats page, left column)
    constexpr int kSkillCount = 18;  // the MCM's skillNames

    struct Snapshot
    {
        bool                         valid = false;
        std::vector<Slot>            slots;
        std::vector<SlotLive>        live;
        std::shared_ptr<const Lists> lists;
        std::array<std::string, kStyles> styleNames;
        std::array<float, kStatCount>    stats{};   // the selected slot's actor values
        std::array<float, kSkillCount>   skills{};
        float       selDistance = -1.0f;  // NG: the selected follower's distance to you in metres (-1 = not near you)
        std::string selLocation;          // NG: its location / cell / worldspace ("" = unknown)
        RE::FormID  consoleRef = 0;    // console-selected actor (0 = none)
        bool        consoleBusy = false;  // NG: anything selected in the console (then the crosshair does not pick)
        RE::FormID  crosshairRef = 0;  // last actor under the crosshair (0 = none)
        bool        raceMenu = false;  // CharGen script found (RaceMenu installed)
        bool        fgt = false;       // Follower Goes on a Trip installed
        bool        po3 = false;
    };

    // One actor of the Settings page's Nearby Actors table (Actor Control's scan): the player first, then
    // loaded actors within the scan radius, nearest first.
    struct NearbyActor
    {
        RE::FormID  id = 0;
        std::string name;
        float       meters = 0.0f;
    };

    // ---- setup (main.cpp) ----
    void LoadForms();          // kDataLoaded
    bool FormsFound();
    void InstallSinks();       // kDataLoaded: crosshair + 3D loaded events
    // NG 1.3.3: ShowRaceMenu NPC's Reset Lazy Follower set a follower's race back (SKSE message 'SRRR'): the
    // followers' races become their slots' races, like after RaceMenu closes. Any thread.
    void RaceResetByShowRaceMenu();
    // NG 1.3.4: every follower with a preset (actor ref, RaceMenu preset, Erin preset) - ShowRaceMenu NPC's 'SRLQ'
    // question. Any thread (under the slot lock).
    void ForEachFollowerPreset(const std::function<void(RE::FormID, const std::string&, const std::string&)>& a_fn);
    void RegisterCosave();     // SKSEPluginLoad
    void OnGameLoaded();       // kPostLoadGame / kNewGame
    void OnNewGame(bool a_safe);  // a_safe as in OnLeaveGame; kNewGame: OnGameLoaded + Keep in New Games waits for RaceMenu to close
    void OnGameSaved();        // kSaveGame: Keep in New Games file
    void OnLeaveGame(bool a_safe);  // kPreLoadGame; a_safe: the Safe Mode key is held (203)
    void InitErin();           // kPostPostLoad: the Erin race's interface (MuErinRace.dll), for Erin Preset
    bool InGame();

    // ---- menu ----
    void                     RequestSnapshot(int a_selected);
    std::shared_ptr<const Snapshot> GetSnapshot();     // the latest snapshot (rebuilt at most ~10 times a second)
    int                      SlotCount();
    void                     OnFollowersPageOpened();  // the MCM's OnConfigOpen: crosshair NPC -> select / add race + voice
    int                      TakeSelect(bool* a_moved = nullptr);  // slot to select (from OnFollowersPageOpened / a load), -1 = none; a_moved: a take-over / give-back moved the follower there
    unsigned                 GameLoads();              // counts loads / new games (menu: forget unapplied edits)
    void                     AddFollower();            // NG: first unlisted slot -> Followers list, selected
    constexpr int            kRealSlots = 20;          // NG 1.2: real NPC entries (after the esp's slots, see Apply)
    // NG 1.2: a_ref is a real NPC entry with a preset and a nickname: its original name and the nickname
    // (subtitles, Voice.cpp). Any thread.
    bool Nickname(RE::FormID a_ref, std::string& a_from, std::string& a_to);
    void                     RebuildLists();
    std::string              Notice(bool& a_error);
    unsigned                 NoticeSerial();  // NG: counts every SetNotice (the page restarts its 10 s on a new one, even with the same text)
    void                     ClearNotice();
    void                     SetNotice(std::string a_text, bool a_error = false);

    // ---- settings (globals live in the esp + save; the rest in the co-save) ----
    enum class Global
    {
        kDelay,     // _LazyFollowersRMDelay: no longer used (NG, user: Apply Delay removed; fixed 1 s, see ScheduleUpdate)
        kFullMode,  // _LazyFollowersRMFullMode: no longer used (NG: merged into RaceMenu Mode, user)
        kLiteMode,  // _LazyFollowersRMLiteMode: "RaceMenu Mode" - flags for every preset apply
        kTrace,     // _LazyFollowersTraceMode: Logging toggle - 1 (or the old 0) on, 2 off = warnings / errors only
        kSandbox,   // _LazyFollowersSandboxEnable: idle followers sandbox (package condition)
        kCount
    };
    int  GetGlobal(Global a_g);
    void SetGlobal(Global a_g, int a_value, bool a_save = true);  // a_save false: no file write (slider still dragged)
    void SaveSettingsFile();                                       // writes the settings file now (slider released)
    int  GlobalDefault(Global a_g);

    bool StylesEnabled();
    void SetStylesEnabled(bool a_on);
    bool ClassesEnabled();
    void SetClassesEnabled(bool a_on);
    bool SpellsEnabled();      // new: off greys out the Spells page (spells already added stay)
    void SetSpellsEnabled(bool a_on);
    bool FullInventoryPlayer();  // NG (user): your inventory lists every item (non-playable / outfit items too; default off, 185)
    void SetFullInventoryPlayer(bool a_on);
    bool FullInventoryNPC();     // NG (user): an NPC's side of Open Inventory lists every item (default off, 185)
    void SetFullInventoryNPC(bool a_on);
    bool KeepClothes();          // NG (150, user): the game's outfit re-dress is skipped for active followers (default on)
    void SetKeepClothes(bool a_on);
    bool HasShowRaceMenuNPC();   // (192, user): ShowRaceMenu NPC is installed - its inventory options / hotkeys are used, ours are off
    bool SafeMode();             // (190, user): followers come back without their presets (default off); also set from the main menu
    void SetSafeMode(bool a_on);
    // (203, user) A Keep in New Game follower that Safe Mode left out of this new game; the values find it in the keep file.
    struct KeptFollower
    {
        std::string name;
        std::string preset;     // as in the file
        std::string actor;      // its "Actor" value
        int         slot = -1;  // its "slotId"
    };
    std::vector<KeptFollower> KeptHeldBack();
    void ForgetKept(const KeptFollower& a_who);  // off the list: it doesn't come back in the next new game
    bool SafeModeForced();       // (203, user): on for this load only, its key was held (the option itself stays off)
    bool AutoEquip();
    void SetAutoEquip(bool a_on);
    bool IncludeEquipment();   // NG (user): Copy Kit copies the worn armor / weapons too (default on)
    void SetIncludeEquipment(bool a_on);
    void SetKeep(int a_slot, bool a_on);  // NG (user): Keep in New Game per follower (written at each save, back after RaceMenu)
    void SetPreSummon(int a_slot, bool a_on);  // NG (user): with Keep in New Game - summoned to the player in the new game
    bool AllSpellsLoaded();
    constexpr float kDefaultScanRadius = 20.0f;
    constexpr int   kDefaultNearbyRows = 10;
    float ScanRadius();        // Nearby Actors scan radius in metres
    void  SetScanRadius(float a_meters);
    int   NearbyRows();        // Nearby Actors table: rows before it scrolls (its grip)
    void  SetNearbyRows(int a_rows);
    void  ResetSettings();     // Settings page "Reset All": every Settings value back to its default (not the hotkey)
    std::vector<float> NearbyWidths();  // Nearby Actors table column widths as the user dragged them (empty = default)
    void               SetNearbyWidths(const std::vector<float>& a_widths);
    std::vector<float> PresetWidths();  // NG (user): Settings > Presets table column widths (empty = default)
    void               SetPresetWidths(const std::vector<float>& a_widths);
    int                PresetRows();    // ... and its rows before it scrolls (its grip)
    void               SetPresetRows(int a_rows);

    // NG 1.1 (user): the Settings page's hotkey that opens / closes the Lazy Followers window. vk = Windows
    // virtual key (0 = none), mods = Ctrl / Shift / Alt that must be held with it.
    constexpr std::uint32_t kModCtrl = 1;
    constexpr std::uint32_t kModShift = 2;
    constexpr std::uint32_t kModAlt = 4;
    struct KeyBinding
    {
        std::uint32_t vk = 0;
        std::uint32_t mods = 0;
        bool          IsSet() const { return vk != 0; }
    };
    KeyBinding OpenWindowKey();  // any thread
    void       SetOpenWindowKey(KeyBinding a_key);
    KeyBinding SummonKey();      // NG (user): Summon hotkey - brings the follower selected in the pages to you
    void       SetSummonKey(KeyBinding a_key);
    KeyBinding SummonAllKey();   // NG (user): Summon All hotkey - every follower not following you (like Summon All)
    void       SetSummonAllKey(KeyBinding a_key);
    KeyBinding StoreKey();       // NG (user): Storage hotkey - sends a follower to storage, its settings kept
    void       SetStoreKey(KeyBinding a_key);
    KeyBinding SavePresetKey();  // NG (user): Save Player Preset hotkey - name dialog, then RaceMenu's player save
    void       SetSavePresetKey(KeyBinding a_key);
    KeyBinding OpenInventoryKey();  // NG (user): Open Inventory hotkey - the inventory of the actor ticked in Nearby Actors
    void       SetOpenInventoryKey(KeyBinding a_key);
    KeyBinding NearbyWindowKey();   // NG (user): Nearby Actors Window hotkey - Nearby Actors in a window of its own
    void       SetNearbyWindowKey(KeyBinding a_key);
    KeyBinding EquipKey();          // NG 1.5.5 (user): Inventory Equip Toggle - held while clicking in an NPC's trade window (Ctrl default)
    void       SetEquipKey(KeyBinding a_key);
    KeyBinding SafeKey();           // (203, user): held while a save loads = Safe Mode for that load (Alt + R default)
    KeyBinding SafeKeyDefault();
    void       SetSafeKey(KeyBinding a_key);
    void       LoadEarlySettings();  // kPostLoad: the hotkey + table widths from the settings file (no game needed)

    // ---- follower actions (queued to the main thread) ----
    struct ApplyRequest
    {
        std::string name;
        RE::FormID  race = 0;
        RE::FormID  voice = 0;
        std::string presetFile;  // "<name>.jslot"
        bool        takeOver = false;  // NG 1.2 (user, option 3): a modded voice's own NPC becomes the follower (else voice only);
                                       // on a taken-over real NPC: false = give it back, a slot follower gets its voice
        bool        keep = false;      // NG (user): Keep in New Game ticked on the result (a new game's kept take-over)
        bool        summon = true;     // NG (user): false = no summon after the apply (a kept take-over without Pre Summon)
        int         tries = 0;         // NG: waits so far for the NPC's give-back to finish (Apply retries every 0.5 s)
        std::string erinPreset;        // NG (user): Erin race extra preset "<file>.ini" ("" = none)
    };
    void Apply(int a_slot, ApplyRequest a_req);
    // NG (user): the voice's NPC is already the Override of a_holder (a taken-over real NPC entry): a_holder gives it
    // back (its follower goes to a free slot with that voice, like unticking there), then a_slot takes it over with a_req.
    void MoveOverride(int a_holder, int a_slot, ApplyRequest a_req);    // the MCM's "Apply settings" (full preset apply; NG 1.2: takeOver + modded voice -> its real NPC takes over)
    void SetStyle(int a_slot, int a_style);
    void SetClass(int a_slot, RE::FormID a_class);
    void Summon(int a_slot);
    void SummonSelected();                         // the Summon hotkey: the pages' selected follower (else the first listed)
    void Store(int a_slot);                        // NG (user): to storage, settings kept (dismissed, moved to the storage cell, disabled)
    void StoreSelected();                          // NG (user): Storage hotkey - the slot follower you look at, else the pages' selected one
    std::string_view InventoryMenuFor(RE::FormID a_ref);  // InventoryMenu for the player, else ContainerMenu
    void ResetPovHold();                           // NG: a window closed - the game's "Toggle POV held" (fovSlideMode) off (its key release went to the window)
    void OpenInventory(RE::FormID a_ticked, int a_tries = 0);  // NG (user): Open Inventory hotkey - the ticked actor (an open one is closed first)
    RE::FormID InventoryOpenFor();                 // the actor whose inventory Open Inventory has open now (0 = none)
    void InstallInventoryHook();                   // kDataLoaded: Open Inventory shows every item (ContainerMenu filter hook, 1.6.1170 / 1.7.104)
    void InstallOutfitHook();                      // kDataLoaded: Keep Clothes (NPC outfit update hook, 1.5.97 / 1.6.1170 / 1.7.104)
    void InstallNffSeqFix();                       // (193) kPostLoad: NFF's talk options on a new game (its SEQ file's wrong plugin number)
    void LogNffSeqFix();                           // (193) kDataLoaded: what it did
    void TeleportTo(int a_slot);
    void Dismiss(int a_slot);                      // reset + back to storage
    void CopyKit(int a_slot);                      // player's worn gear -> follower
    void RefreshAll();                             // "Apply to all": full preset re-apply on every follower
    void SummonAll(bool a_notify = false);         // a_notify: also a HUD notification (Summon All hotkey)
    void SendTravel();                             // Follower Goes on a Trip
    void ToggleSpell(int a_slot, RE::FormID a_spell);
    void SetStat(int a_slot, const char* a_avName, float a_value);  // first change remembers the value before
    void ResetStat(int a_slot, const char* a_avName);               // back to the remembered value
    void ResetAllStats(int a_slot);
    void LoadAllSpells();

    // ---- combat styles (forms edited directly from the menu, like the MCM did) ----
    RE::TESCombatStyle*        GetStyleForm(int a_index);
    std::array<float, kStyleValues> StyleDefaults(int a_index);  // the esp's values (Reset buttons)
    std::array<float, kStyleValues> ReadStyle(const RE::TESCombatStyle* a_style);
    void                       WriteStyle(RE::TESCombatStyle* a_style, const std::array<float, kStyleValues>& a_v);
    void                       SetStyleName(int a_index, std::string a_name);
    void                       ResetStyle(int a_index);  // Combat Styles "Reset All": esp values + default name

    // ---- files (Data/SKSE/Plugins/LazyFollowers, same files and layout as the old mod) ----
    void SaveConfig();
    void LoadConfig();
    void SaveAllNPCs();        // all followers in LazyFollowersNPC.json
    void SaveEachNPC();        // one LazyFollowersNPCs/<name>.json per follower
    void LoadAllNPCs();        // LazyFollowersNPC.json -> slots (current followers are dismissed first)
    void LoadNPCPreset(int a_slot, std::string a_file);

    // ---- Nearby Actors (Settings page; like Actor Control's) ----
    void                     ScanNearby();                 // queued to the main thread; results arrive later
    bool                     Scanning();
    std::vector<NearbyActor> Nearby();
    void                     AddNearby(RE::FormID a_ref);  // console / crosshair pick -> into the list (actors only)
    struct PickNow
    {
        RE::FormID console = 0;      // console-selected actor (a non-actor pick keeps the last actor clicked there)
        RE::FormID crosshair = 0;    // last actor looked at
        bool       consoleBusy = false;  // anything selected in the console
    };
    PickNow PickRefs();  // main thread: the Nearby Actors pick sources right now

    // ---- Save Actor Preset (replaces "skee preset-save <name>"); a_ref = the ticked Nearby Actor ----
    // The player: RaceMenu's own CharGen.SaveCharacter (the .jslot + the tint .dds). a_notify: also a HUD notification.
    void SavePreset(RE::FormID a_ref, std::string a_name, bool a_notify = false);
}
