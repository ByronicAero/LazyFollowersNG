// LF - Lazy Followers' logic in C++. Replaces the old Papyrus scripts:
//   _LazyFollowersActorScript  -> Slot state, ApplyBase / RefreshAppearance / ScheduleUpdate, Dismiss, Summon
//   _LazyFollowersPlayerScript -> OnGameLoaded (refresh every follower after a load)
//   _LazyFollowersMCMScript    -> the actions behind the SMF pages (Menu.cpp)
//   _LazyFollowersConfigManager -> Save / Load Config and NPC files (with Files.cpp)
// The scripts' per-follower variables live in the SKSE co-save ('LFNG'). Things the game saves by itself
// (enabled / position, race, added spells, inventory, actor values) are not duplicated. Base-form edits
// (name, voice type, combat style, class, combat style values) are not saved by the game, so they are
// applied again on every load - like the scripts did in OnLoad / OnPlayerLoadGame.
//
// Fixes compared to the old mod:
// - Race list: built from the load order every time a game loads and the Followers page opens (the old
//   list lived in the save and its names / forms went out of step, so new races never showed up).
// - Save Actor Preset: RaceMenu's "skee preset-save" console command reads the console target without
//   checking it exists (null -> crash; "preset-load" does check). We always hand RaceMenu a real, loaded
//   actor through CharGen.SaveCharacterPreset, so that crash cannot happen.
// - Config load, NPC file load (sex check key, gaps in the spell list) and "Save all NPCs to one file"
//   (wrote separate files) work as their buttons say.
// - NG 1.1: any slot can be male or female (the base NPC's sex follows the applied preset, kept in the
//   co-save and set again on every load), 100 slots (esp), Nearby Actors for Save Actor Preset.
//
// LF.cpp was split by feature (2026-12); this file keeps the setup, menu and settings parts. Shared
// declarations: LFInternal.h. The other parts: LFCore, LFAppearance, LFOtherMods, LFSlots, LFSave,
// LFActions, LFInventory, LFFiles.

#include "LFInternal.h"

namespace LF
{

    // ==================================================================
    // setup
    // ==================================================================

    void LoadForms()
    {
        auto dh = RE::TESDataHandler::GetSingleton();
        if (!dh || !dh->LookupModByName(kPlugin)) {
            logger::error("{} isn't active in your load order - Lazy Followers NG is switched off", kPlugin);
            return;
        }
        auto npcs = dh->LookupForm<RE::BGSListForm>(kNPCsList, kPlugin);
        auto styles = dh->LookupForm<RE::BGSListForm>(kStylesList, kPlugin);
        g_femaleVoicesList = dh->LookupForm<RE::BGSListForm>(kFemaleVoicesList, kPlugin);
        g_maleVoicesList = dh->LookupForm<RE::BGSListForm>(kMaleVoicesList, kPlugin);
        g_spellsList = dh->LookupForm<RE::BGSListForm>(kSpellsList, kPlugin);
        g_classesList = dh->LookupForm<RE::BGSListForm>(kClassesList, kPlugin);
        g_faction = dh->LookupForm<RE::TESFaction>(kFaction, kPlugin);
        g_marker = dh->LookupForm<RE::TESObjectREFR>(kCellMarker, kPlugin);
        g_followerFaction = RE::TESForm::LookupByID<RE::TESFaction>(0x0005C84E);
        g_hairColor = dh->LookupForm<RE::BGSColorForm>(0x801, "RaceMenu.esp");
        if (dh->LookupModByName("FGT.esp")) {
            g_fgtQuest = dh->LookupForm<RE::TESQuest>(0x12CA, "FGT.esp");
        }
        for (int i = 0; i < static_cast<int>(Global::kCount); ++i) {
            g_globals[i] = dh->LookupForm<RE::TESGlobal>(kGlobalIDs[i], kPlugin);
        }
        if (!npcs || !styles || std::any_of(g_globals.begin(), g_globals.end(), [](auto g) { return !g; })) {
            logger::error("{} is the wrong version (needs the one from Lazy Followers 0.42.3) - Lazy Followers NG is switched off", kPlugin);
            return;
        }

        auto styleForms = ListForms(styles);
        for (int i = 0; i < kStyles && i < static_cast<int>(styleForms.size()); ++i) {
            g_styles[i] = styleForms[i] ? styleForms[i]->As<RE::TESCombatStyle>() : nullptr;
            g_styleDefaults[i] = ReadStyle(g_styles[i]);
            g_styleNames[i] = kStyleDefaultNames[i];
        }

        std::lock_guard lock(g_lock);
        for (auto f : ListForms(npcs)) {
            auto actor = f ? f->As<RE::Actor>() : nullptr;
            auto npc = actor ? actor->GetActorBase() : nullptr;
            if (!npc) {
                continue;
            }
            Slot s;
            s.ref = actor->GetFormID();
            s.base = npc->GetFormID();
            s.defaultName = npc->GetFullName();
            s.defaultRace = IdOf(npc->race);
            s.defaultVoice = IdOf(npc->voiceType);
            s.defaultStyle = IdOf(npc->combatStyle);
            s.defaultClass = IdOf(npc->npcClass);
            s.defaultFemale = npc->IsFemale();
            s.defaultHair = IdOf(npc->headRelatedData ? npc->headRelatedData->hairColor : nullptr);
            s.female = s.defaultFemale;
            s.name = s.defaultName;
            s.race = s.defaultRace;
            s.voice = s.defaultVoice;
            s.style = s.defaultStyle;
            s.npcClass = s.defaultClass;
            g_slots.push_back(std::move(s));
            g_actors.push_back(actor);
            g_fullOnLoad.push_back(0);
        }
        g_lfCount = static_cast<int>(g_slots.size());
        g_formsFound = g_lfCount > 0;
        if (g_formsFound) {
            KeepHeadData();  // NG 1.2: real NPC followers' own head data (Remove)
            KeepFollowerVoices();  // (186) before a save / script adds to the list
        }
        for (int i = 0; g_formsFound && i < kRealSlots; ++i) {
            Slot r;
            r.real = true;  // free real NPC entry (ClaimReal)
            g_slots.push_back(std::move(r));
            g_actors.push_back(nullptr);
            g_fullOnLoad.push_back(0);
        }
        logger::info("{}: {} follower slots, RaceMenu hair colour {}, Follower Goes on a Trip {}", kPlugin, g_lfCount, g_hairColor ? "found" : "missing",
            g_fgtQuest ? "found" : "not installed");
    }

    bool FormsFound() { return g_formsFound; }

    void RaceResetByShowRaceMenu()
    {
        OnMain([]() { RaceMenuClosed("reset by ShowRaceMenu NPC"); });
    }

    // NG 1.3.4: active slots only (a preset applied); free real-NPC entries have ref 0 and are skipped.
    void ForEachFollowerPreset(const std::function<void(RE::FormID, const std::string&, const std::string&)>& a_fn)
    {
        std::lock_guard lock(g_lock);
        for (const auto& s : g_slots) {
            if (s.ref != 0 && s.Active()) {
                a_fn(s.ref, s.preset, s.erinPreset);
            }
        }
    }

    void InstallSinks()
    {
        static CrosshairSink cross;
        if (auto src = SKSE::GetCrosshairRefEventSource()) {
            src->AddEventSink(&cross);
        }
        static LoadSink load;
        if (auto holder = RE::ScriptEventSourceHolder::GetSingleton()) {
            holder->AddEventSink<RE::TESObjectLoadedEvent>(&load);
            static PackageSink package;
            holder->AddEventSink<RE::TESPackageEvent>(&package);
            static EquipSink equip;  // diagnostics (149)
            holder->AddEventSink<RE::TESEquipEvent>(&equip);
            static ActivateSink activate;  // (175) diagnostics: "Talk: ..." line
            holder->AddEventSink<RE::TESActivateEvent>(&activate);
        }
        static CellSink cell;
        if (auto player = RE::PlayerCharacter::GetSingleton()) {
            player->AsBGSActorCellEventSource()->AddEventSink(&cell);
        }
        static MenuSink menu;  // RaceMenu closed: slot races, Keep in New Games
        if (auto ui = RE::UI::GetSingleton()) {
            ui->AddEventSink<RE::MenuOpenCloseEvent>(&menu);
        }
    }

    void RegisterCosave()
    {
        auto s = SKSE::GetSerializationInterface();
        s->SetUniqueID(kCosaveID);
        s->SetSaveCallback(OnSave);
        s->SetLoadCallback(OnLoad);
        s->SetRevertCallback(OnRevert);
    }

    // kPostPostLoad (the Erin race registered its listener at kPostLoad): asks MuErinRace.dll for its interface.
    void InitErin()
    {
        void* iface = nullptr;
        auto  messaging = SKSE::GetMessagingInterface();
        if (!messaging || !messaging->Dispatch(kErinRequest, &iface, sizeof(iface), "MuErinRace") || !iface) {
            logger::info("Erin race (MuErinRace.dll) not found - no Erin Preset row");
            return;
        }
        auto       vtbl = *reinterpret_cast<void***>(iface);
        const auto version = reinterpret_cast<std::uint32_t (*)(void*)>(vtbl[1])(iface);
        if (version < kErinMinVersion) {
            logger::warn("Your Erin Race is too old (interface {}, needs {}) - the Erin Preset option is hidden", version, kErinMinVersion);
            return;
        }
        g_erin = iface;
        logger::info("Erin race interface found (version {}) - Erin Preset available", version);
        if (ErinNeedsCleanList()) {
            logger::info("Erin Presets on Skyrim 1.7.104: the followers' head part lists are kept clean for Erin Race");
        }
        if (ErinPresetBlocked()) {  // (173)
            logger::warn("Erin Presets are switched off on this Skyrim / RaceMenu version: Erin Race can crash when one goes on a "
                         "follower. Followers keep the one you picked, and it comes back when this is fixed.");
        }
    }

    // The player script's OnPlayerLoadGame (+ the MCM's setCSValues): base edits on every follower now,
    // presets on the loaded ones after the delay.
    void OnGameLoaded()
    {
        if (!g_formsFound) {
            return;
        }
        ++g_generation;
        g_inGame = true;
        g_dialogueVoices.clear();  // form-list additions of the last game are gone: add again
        LoadSettings();  // global settings over the save's (before ApplyBase: combat styles / classes on or off)
        ApplyLogLevel();
        g_safeFull.clear();  // (190) the last game's
        WatchHeadParts();  // (187) 1.7.104 only
        for (int i = 0; i < static_cast<int>(g_slots.size()); ++i) {
            ApplyBase(i);
        }
        BuildLists();
        {
            std::lock_guard lock(g_lock);
            g_loadWait.assign(g_slots.size(), 0);
        }
        for (int i = 0; i < static_cast<int>(g_actors.size()); ++i) {
            bool        active = false;
            std::string name;
            {
                std::lock_guard lock(g_lock);
                active = g_slots[i].Active();
                name = g_slots[i].name;
            }
            auto a = ActorOf(i);
            if (!active) {
                continue;
            }
            if (!a) {
                Out(std::format("{} - no actor found at the load - no preset pass", name));
                continue;
            }
            if (a->Is3DLoaded()) {
                Out(std::format("{} - loaded with the game - preset pass ({})", name, GearLog(a)));
                MorphLog(a, name + " - loaded with the game");  // diagnostics (144b)
                ScheduleUpdate(i, false);
                continue;
            }
            // (109) 3D not built yet: wait for it - its 3D-load event may have come during the load (ignored then)
            // or not at all. (110) Not only in a loaded cell: on the first load after a game start the player's cell
            // is not attached yet at this point (user 11:59 log: both followers skipped without a line).
            if (a->IsDisabled()) {
                Out(std::format("{} - disabled at the load - no preset pass", name));
                continue;
            }
            {
                std::lock_guard lock(g_lock);
                if (i < static_cast<int>(g_loadWait.size())) {
                    g_loadWait[i] = 1;
                }
            }
            Out(std::format("{} - 3D not ready at the load - waiting for it", name));
            WaitForLoad(i, kLoadWaitTries);
        }
        AutoScanSoon();  // NG (user): Nearby Actors list for this save
        g_wwmRegistered.clear();  // NG: Walk With Me forgets API registrations at a load - made again by WwmLoop
        g_wwmLastState.clear();
        g_pluginFollowerScripts.clear();  // (136) scanned again for this game
        After(3.0f, []() { WwmLoop(); });
        KeepLoop();  // (150) Keep Clothes follower list, now and once a second
    }

    // (203, user: "a hold key") The Safe Mode key is held as a save starts to load or a new game starts: no looks, and no
    // Keep in New Game followers (HoldKept), until the next one.
    static void SetForcedSafe(bool a_on)
    {
        g_safeForced = a_on;
        std::lock_guard lock(g_lock);
        g_keptHeld.clear();
        if (a_on) {
            logger::info("The Safe Mode key was held - Safe Mode for this game, until the next load");
        }
    }

    void OnLeaveGame(bool a_safe)
    {
        SetForcedSafe(a_safe);
        g_inGame = false;
        g_keepPending = false;
        ++g_generation;
    }

    // NG (user): a new game is set up like a load; followers in the keep file (Keep in New Game ticked at the last
    // save) come back once RaceMenu has been closed (MenuSink).
    void OnNewGame(bool a_safe)
    {
        SetForcedSafe(a_safe);  // (203) before the kept followers come back
        OnGameLoaded();
        g_keepPending = false;
        auto       j = Files::ReadJson(Files::KeepFile());
        const auto n = j && j->is_object() ? j->size() : 0;
        if (n > 0) {
            Out(std::format("Keep in New Game: new game, {} followers kept - they come back after RaceMenu is closed", n));
            g_keepPending = true;
        }
    }

    // NG (user): every save writes the followers with Keep in New Game ticked (not while a new game still waits for
    // them: its early saves would empty the file).
    void OnGameSaved()
    {
        if (!g_keepPending.load() && g_inGame.load()) {
            WriteKeepFile();
        }
    }

    // The follower's Pre Summon box (under Keep in New Game); the file is written at once.
    void SetPreSummon(int a_slot, bool a_on)
    {
        OnMain([a_slot, a_on]() {
            if (a_slot < 0 || a_slot >= static_cast<int>(g_slots.size())) {
                return;
            }
            {
                std::lock_guard lock(g_lock);
                g_slots[a_slot].preSummon = a_on;
            }
            if (g_inGame.load() && !g_keepPending.load()) {
                WriteKeepFile();
            }
        });
    }

    // The follower's Keep in New Game box; the file is written at once (no wait for the next save).
    void SetKeep(int a_slot, bool a_on)
    {
        OnMain([a_slot, a_on]() {
            if (a_slot < 0 || a_slot >= static_cast<int>(g_slots.size())) {
                return;
            }
            {
                std::lock_guard lock(g_lock);
                g_slots[a_slot].keep = a_on;
            }
            if (g_inGame.load() && !g_keepPending.load()) {
                WriteKeepFile();
            }
        });
    }

    bool InGame() { return g_inGame.load(); }

    // ==================================================================
    // menu
    // ==================================================================

    // NG perf: a new snapshot at most every 100 ms (was every frame), at once when another follower is picked.
    void RequestSnapshot(int a_selected)
    {
        static std::atomic<std::int64_t> s_last{ 0 };
        const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        const bool changed = g_snapSelected.exchange(a_selected) != a_selected;
        if (!g_formsFound || (!changed && now - s_last.load() < 100) || g_snapQueued.exchange(true)) {
            return;
        }
        s_last = now;
        OnMain([]() {
            BuildSnapshot();
            g_snapQueued = false;
        });
    }

    std::shared_ptr<const Snapshot> GetSnapshot()
    {
        std::lock_guard lock(g_snapLock);
        return g_snap;
    }

    int SlotCount()
    {
        std::lock_guard lock(g_lock);
        return static_cast<int>(g_slots.size());
    }

    void OnFollowersPageOpened()
    {
        OnMain([]() {
            if (!g_inGame) {
                return;
            }
            Meet(RE::PlayerCharacter::GetSingleton());
            // (143, user: "crosshair / console target doesn't change whatever follower is selected on the Followers
            // page"): the MCM selected the follower under the crosshair here - not any more; only met (voice / race lists)
            if (auto a = CrosshairActor(); a && SlotOfActor(a) < 0) {
                Meet(a);
            }
            BuildLists();
        });
    }

    // The slot the pages should select (-1 = none); a_moved: Apply moved the follower to it (take-over / give-back).
    int TakeSelect(bool* a_moved)
    {
        const int  sel = g_selectRequest.exchange(-1);
        const bool moved = g_selectMoved.exchange(false);
        if (a_moved) {
            *a_moved = sel >= 0 && moved;
        }
        return sel;
    }

    unsigned GameLoads() { return g_generation.load(); }

    // The first slot not in the Followers list joins it (no preset yet) and gets selected.
    void AddFollower()
    {
        OnMain([]() {
            int slot = -1;
            {
                std::lock_guard lock(g_lock);
                for (int i = 0; i < g_lfCount; ++i) {
                    if (!g_slots[i].Listed()) {
                        g_slots[i].added = true;
                        slot = i;
                        break;
                    }
                }
            }
            if (slot < 0) {
                SetNotice(std::format("All {} follower slots are in use.", g_lfCount), true);
                return;
            }
            g_selectRequest = slot;
            SetNotice(std::format("Follower {} added - pick a preset and Apply Settings.", slot + 1));
        });
    }

    bool Nickname(RE::FormID a_ref, std::string& a_from, std::string& a_to)
    {
        if (!a_ref) {
            return false;
        }
        std::lock_guard lock(g_lock);
        for (int i = g_lfCount; i < static_cast<int>(g_slots.size()); ++i) {
            const auto& s = g_slots[i];
            if (s.ref != a_ref) {
                continue;
            }
            if (!s.Active() || s.name.empty() || s.defaultName.empty() || s.name == s.defaultName) {
                return false;
            }
            a_from = s.defaultName;
            a_to = s.name;
            return true;
        }
        return false;
    }

    void RebuildLists()
    {
        OnMain([]() { BuildLists(); });
    }

    unsigned NoticeSerial() { return g_noticeSerial.load(); }

    std::string Notice(bool& a_error)
    {
        std::lock_guard lock(g_noticeLock);
        a_error = g_noticeError;
        return g_notice;
    }

    void ClearNotice() { SetNotice({}); }

    void SetNotice(std::string a_text, bool a_error)
    {
        if (!a_text.empty()) {
            if (a_error) {
                logger::warn("{}", a_text);
            } else {
                logger::info("{}", a_text);
            }
        }
        std::lock_guard lock(g_noticeLock);
        g_notice = std::move(a_text);
        g_noticeError = a_error;
        ++g_noticeSerial;
    }

    // ==================================================================
    // settings
    // ==================================================================

    int GetGlobal(Global a_g)
    {
        auto g = g_globals[static_cast<int>(a_g)];
        return g ? static_cast<int>(g->value) : GlobalDefault(a_g);
    }

    void SetGlobal(Global a_g, int a_value, bool a_save)
    {
        if (auto g = g_globals[static_cast<int>(a_g)]; g && g->value != static_cast<float>(a_value)) {
            g->value = static_cast<float>(a_value);
            if (a_g == Global::kTrace) {
                ApplyLogLevel();
            }
            if (a_save) {
                SaveSettings();
            }
        }
    }

    void SaveSettingsFile() { SaveSettings(); }

    int GlobalDefault(Global a_g) { return kGlobalDefaults[static_cast<int>(a_g)]; }

    bool StylesEnabled()
    {
        std::lock_guard lock(g_lock);
        return g_stylesEnabled;
    }

    void SetStylesEnabled(bool a_on)
    {
        {
            std::lock_guard lock(g_lock);
            g_stylesEnabled = a_on;
        }
        SaveSettings();
        Out(a_on ? "Custom combat styles ENABLED" : "Custom combat styles DISABLED");
    }

    bool ClassesEnabled()
    {
        std::lock_guard lock(g_lock);
        return g_classesEnabled;
    }

    void SetClassesEnabled(bool a_on)
    {
        {
            std::lock_guard lock(g_lock);
            g_classesEnabled = a_on;
        }
        SaveSettings();
        Out(a_on ? "Custom classes ENABLED" : "Custom classes DISABLED");
    }

    bool SpellsEnabled()
    {
        std::lock_guard lock(g_lock);
        return g_spellsEnabled;
    }

    void SetSpellsEnabled(bool a_on)
    {
        {
            std::lock_guard lock(g_lock);
            g_spellsEnabled = a_on;
        }
        SaveSettings();
    }

    bool FullInventoryPlayer() { return g_fullInvPlayer.load(); }

    void SetFullInventoryPlayer(bool a_on)
    {
        g_fullInvPlayer = a_on;
        SaveSettings();
    }

    bool FullInventoryNPC() { return g_fullInvNpc.load(); }

    void SetFullInventoryNPC(bool a_on)
    {
        g_fullInvNpc = a_on;
        SaveSettings();
    }

    bool KeepClothes() { return g_keepClothes.load(); }

    void SetKeepClothes(bool a_on)
    {
        g_keepClothes = a_on;
        SaveSettings();
    }

    bool SafeMode() { return g_safeMode.load(); }

    bool SafeModeForced() { return g_safeForced.load(); }

    std::vector<KeptFollower> KeptHeldBack()
    {
        std::lock_guard lock(g_lock);
        return g_keptHeld;
    }

    // (203, user) The Followers page's list of held-back followers, right-click: this one off the keep file, the others stay.
    void ForgetKept(const KeptFollower& a_who)
    {
        OnMain([a_who]() {
            const auto same = [&](const KeptFollower& a_k) {
                return a_k.name == a_who.name && a_k.preset == a_who.preset && a_k.actor == a_who.actor && a_k.slot == a_who.slot;
            };
            auto j = Files::ReadJson(Files::KeepFile());
            if (!j || !j->is_object()) {
                return;
            }
            for (auto it = j->begin(); it != j->end(); ++it) {
                const auto flag = Files::Find(it.value(), "Waiting");
                if (flag && flag->is_boolean() && flag->get<bool>() && same(KeptEntry(it.value()))) {
                    j->erase(it);
                    break;
                }
            }
            if (!Files::WriteJson(Files::KeepFile(), *j)) {
                logger::warn("Keep in New Game: couldn't save {} - {} is still on the list", Files::KeepFile().string(), a_who.name);
                return;
            }
            logger::info("Keep in New Game: {} taken off the list", a_who.name);
            std::lock_guard lock(g_lock);
            if (const auto it = std::find_if(g_keptHeld.begin(), g_keptHeld.end(), same); it != g_keptHeld.end()) {
                g_keptHeld.erase(it);
            }
        });
    }

    // (190, user: "a Safe Mode toggle") On: no pass puts a race / preset / Erin preset on a follower (RefreshAppearance).
    // Off again: every follower that is out gets its look. At the main menu only this one value is changed in the file:
    // the settings there are not the game's yet (SaveSettings would write the defaults).
    void SetSafeMode(bool a_on)
    {
        g_safeMode = a_on;
        logger::info("Safe Mode {}", a_on ? "on" : "off");
        if (!g_inGame.load()) {
            auto j = Files::ReadJson(Files::SettingsFile()).value_or(nlohmann::json::object());
            j["SafeMode"] = a_on;
            Files::WriteJson(Files::SettingsFile(), j);
            return;
        }
        SaveSettings();
        if (a_on) {
            return;
        }
        OnMain([]() {
            for (int i = 0; i < static_cast<int>(g_actors.size()); ++i) {
                bool active = false;
                {
                    std::lock_guard lock(g_lock);
                    active = g_slots[i].Active();
                }
                const bool full = g_safeFull.erase(i) > 0;
                auto       a = ActorOf(i);
                if (!active || !a) {
                    continue;
                }
                if (a->Is3DLoaded() && !a->IsDisabled()) {
                    UpdateFollower(i, full);
                } else if (full && i < static_cast<int>(g_fullOnLoad.size())) {
                    g_fullOnLoad[i] = 1;  // when it is there
                }
            }
        });
    }

    float ScanRadius()
    {
        std::lock_guard lock(g_lock);
        return g_scanRadius;
    }

    void SetScanRadius(float a_meters)
    {
        {
            std::lock_guard lock(g_lock);
            g_scanRadius = std::clamp(a_meters, 1.0f, 100.0f);
        }
        SaveSettings();
    }

    // Every Settings page value back to its default (one file write).
    void ResetSettings()
    {
        for (int i = 0; i < static_cast<int>(Global::kCount); ++i) {
            if (auto g = g_globals[i]) {
                g->value = static_cast<float>(kGlobalDefaults[i]);
            }
        }
        {
            std::lock_guard lock(g_lock);
            g_stylesEnabled = true;
            g_classesEnabled = true;
            g_spellsEnabled = true;
            g_autoEquip = false;
            g_includeEquip = true;
            g_fullInvPlayer = false;
            g_fullInvNpc = false;
            g_keepClothes = true;
            g_scanRadius = kDefaultScanRadius;
            g_nearbyRows = kDefaultNearbyRows;
            g_presetRows = kDefaultNearbyRows;
        }
        ApplyLogLevel();
        SaveSettings();
        OnMain([]() {
            for (int i = 0; i < static_cast<int>(g_slots.size()); ++i) {
                ApplyBase(i);  // combat styles / classes back on
            }
        });
        SetNotice("All settings are back to their defaults.");
    }

    void LoadEarlySettings()
    {
        if (auto j = Files::ReadJson(Files::SettingsFile())) {
            LoadUiSettings(*j);
        }
    }

    KeyBinding OpenWindowKey()
    {
        const auto v = g_openKey.load();
        return { static_cast<std::uint32_t>(v & 0xFFFFFFFF), static_cast<std::uint32_t>(v >> 32) };
    }

    void SetOpenWindowKey(KeyBinding a_key)
    {
        g_openKey = static_cast<std::uint64_t>(a_key.vk) | (static_cast<std::uint64_t>(a_key.mods) << 32);
        SaveSettings();
    }

    KeyBinding SummonKey()
    {
        const auto v = g_summonKey.load();
        return { static_cast<std::uint32_t>(v & 0xFFFFFFFF), static_cast<std::uint32_t>(v >> 32) };
    }

    void SetSummonKey(KeyBinding a_key)
    {
        g_summonKey = static_cast<std::uint64_t>(a_key.vk) | (static_cast<std::uint64_t>(a_key.mods) << 32);
        SaveSettings();
    }

    KeyBinding SummonAllKey()
    {
        const auto v = g_summonAllKey.load();
        return { static_cast<std::uint32_t>(v & 0xFFFFFFFF), static_cast<std::uint32_t>(v >> 32) };
    }

    void SetSummonAllKey(KeyBinding a_key)
    {
        g_summonAllKey = static_cast<std::uint64_t>(a_key.vk) | (static_cast<std::uint64_t>(a_key.mods) << 32);
        SaveSettings();
    }

    KeyBinding StoreKey()
    {
        const auto v = g_storeKey.load();
        return { static_cast<std::uint32_t>(v & 0xFFFFFFFF), static_cast<std::uint32_t>(v >> 32) };
    }

    void SetStoreKey(KeyBinding a_key)
    {
        g_storeKey = static_cast<std::uint64_t>(a_key.vk) | (static_cast<std::uint64_t>(a_key.mods) << 32);
        SaveSettings();
    }

    KeyBinding SavePresetKey()
    {
        const auto v = g_savePresetKey.load();
        return { static_cast<std::uint32_t>(v & 0xFFFFFFFF), static_cast<std::uint32_t>(v >> 32) };
    }

    void SetSavePresetKey(KeyBinding a_key)
    {
        g_savePresetKey = static_cast<std::uint64_t>(a_key.vk) | (static_cast<std::uint64_t>(a_key.mods) << 32);
        SaveSettings();
    }

    // (192, user) ShowRaceMenu NPC has the same Open NPC Inventory and Inventory Equip Toggle hotkeys (and Full Inventory):
    // with it installed ours do nothing and their Settings rows are greyed out. Asked only after every plugin is loaded.
    bool HasShowRaceMenuNPC()
    {
        static const bool on = GetModuleHandleW(L"ShowRaceMenuNPC.dll") != nullptr;
        return on;
    }

    KeyBinding OpenInventoryKey()
    {
        const auto v = g_openInvKey.load();
        return { static_cast<std::uint32_t>(v & 0xFFFFFFFF), static_cast<std::uint32_t>(v >> 32) };
    }

    void SetOpenInventoryKey(KeyBinding a_key)
    {
        g_openInvKey = static_cast<std::uint64_t>(a_key.vk) | (static_cast<std::uint64_t>(a_key.mods) << 32);
        SaveSettings();
    }

    KeyBinding EquipKey()
    {
        const auto v = g_equipKey.load();
        return { static_cast<std::uint32_t>(v & 0xFFFFFFFF), static_cast<std::uint32_t>(v >> 32) };
    }

    void SetEquipKey(KeyBinding a_key)
    {
        g_equipKey = static_cast<std::uint64_t>(a_key.vk) | (static_cast<std::uint64_t>(a_key.mods) << 32);
        SaveSettings();
    }

    KeyBinding SafeKey()
    {
        const auto v = g_safeKey.load();
        return { static_cast<std::uint32_t>(v & 0xFFFFFFFF), static_cast<std::uint32_t>(v >> 32) };
    }

    KeyBinding SafeKeyDefault() { return { static_cast<std::uint32_t>(kSafeKeyDefault & 0xFFFFFFFF), static_cast<std::uint32_t>(kSafeKeyDefault >> 32) }; }

    void SetSafeKey(KeyBinding a_key)
    {
        g_safeKey = static_cast<std::uint64_t>(a_key.vk) | (static_cast<std::uint64_t>(a_key.mods) << 32);
        SaveSettings();
    }

    KeyBinding NearbyWindowKey()
    {
        const auto v = g_nearbyWinKey.load();
        return { static_cast<std::uint32_t>(v & 0xFFFFFFFF), static_cast<std::uint32_t>(v >> 32) };
    }

    void SetNearbyWindowKey(KeyBinding a_key)
    {
        g_nearbyWinKey = static_cast<std::uint64_t>(a_key.vk) | (static_cast<std::uint64_t>(a_key.mods) << 32);
        SaveSettings();
    }

    std::vector<float> NearbyWidths()
    {
        std::lock_guard lock(g_lock);
        return g_nearbyWidths;
    }

    void SetNearbyWidths(const std::vector<float>& a_widths)
    {
        {
            std::lock_guard lock(g_lock);
            g_nearbyWidths = a_widths;
        }
        SaveSettings();
    }

    std::vector<float> PresetWidths()
    {
        std::lock_guard lock(g_lock);
        return g_presetWidths;
    }

    void SetPresetWidths(const std::vector<float>& a_widths)
    {
        {
            std::lock_guard lock(g_lock);
            g_presetWidths = a_widths;
        }
        SaveSettings();
    }

    int PresetRows()
    {
        std::lock_guard lock(g_lock);
        return g_presetRows;
    }

    void SetPresetRows(int a_rows)
    {
        {
            std::lock_guard lock(g_lock);
            g_presetRows = std::clamp(a_rows, 1, 50);
        }
        SaveSettings();
    }

    int NearbyRows()
    {
        std::lock_guard lock(g_lock);
        return g_nearbyRows;
    }

    void SetNearbyRows(int a_rows)
    {
        {
            std::lock_guard lock(g_lock);
            g_nearbyRows = std::clamp(a_rows, 1, 50);
        }
        SaveSettings();
    }

    bool AutoEquip()
    {
        std::lock_guard lock(g_lock);
        return g_autoEquip;
    }

    void SetAutoEquip(bool a_on)
    {
        {
            std::lock_guard lock(g_lock);
            g_autoEquip = a_on;
        }
        SaveSettings();
    }

    bool IncludeEquipment()
    {
        std::lock_guard lock(g_lock);
        return g_includeEquip;
    }

    void SetIncludeEquipment(bool a_on)
    {
        {
            std::lock_guard lock(g_lock);
            g_includeEquip = a_on;
        }
        SaveSettings();
    }

    bool AllSpellsLoaded()
    {
        std::lock_guard lock(g_lock);
        return g_allSpells;
    }
}
