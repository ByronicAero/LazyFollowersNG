// LFSave - what Lazy Followers keeps (split from LF.cpp): the SKSE co-save ('LFNG'), the settings file,
// waiting for a follower's 3D after a load, NPC file data, Keep in New Game, RaceMenu closing and the game
// event sinks.

#include "LFInternal.h"

namespace LF::detail
{
    std::uint32_t           g_loadVersion = kVersion;  // version of the co-save record being read

    void WriteString(SKSE::SerializationInterface* a_intfc, const std::string& a_s)
    {
        const auto n = static_cast<std::uint32_t>(a_s.size());
        a_intfc->WriteRecordData(n);
        if (n) {
            a_intfc->WriteRecordData(a_s.data(), n);
        }
    }

    bool ReadString(SKSE::SerializationInterface* a_intfc, std::string& a_s)
    {
        std::uint32_t n = 0;
        if (!a_intfc->ReadRecordData(n) || n > 4096) {
            return false;
        }
        a_s.resize(n);
        return n == 0 || a_intfc->ReadRecordData(a_s.data(), n) == n;
    }

    void WriteForm(SKSE::SerializationInterface* a_intfc, RE::FormID a_id) { a_intfc->WriteRecordData(a_id); }

    // Reads a form ID and maps it to this load order (0 if its plugin is gone). Version 1 records were
    // written with the non-ESL esp: an esp form there no longer resolves (the esp is light now), so its
    // old local ID is translated with EslIds.h.
    RE::FormID ReadForm(SKSE::SerializationInterface* a_intfc)
    {
        RE::FormID old = 0, now = 0;
        a_intfc->ReadRecordData(old);
        if (old && a_intfc->ResolveFormID(old, now)) {
            return now;
        }
        if (old && g_loadVersion < 2 && (old >> 24) < 0xFE) {
            if (const auto local = EslId(old)) {
                auto dh = RE::TESDataHandler::GetSingleton();
                if (auto f = dh ? dh->LookupForm(local, kPlugin) : nullptr) {
                    return f->GetFormID();
                }
            }
        }
        return 0;
    }

    void OnSave(SKSE::SerializationInterface* a_intfc)
    {
        std::lock_guard lock(g_lock);
        if (a_intfc->OpenRecord(kRecSettings, kVersion)) {
            a_intfc->WriteRecordData(std::uint8_t(g_stylesEnabled));
            a_intfc->WriteRecordData(std::uint8_t(g_classesEnabled));
            a_intfc->WriteRecordData(std::uint8_t(g_autoEquip));
            a_intfc->WriteRecordData(std::uint8_t(g_allSpells));
        }
        if (a_intfc->OpenRecord(kRecStyles, kVersion)) {
            for (int i = 0; i < kStyles; ++i) {
                WriteString(a_intfc, g_styleNames[i]);
                const auto v = ReadStyle(g_styles[i]);
                a_intfc->WriteRecordData(v.data(), static_cast<std::uint32_t>(sizeof(float) * kStyleValues));
            }
        }
        if (a_intfc->OpenRecord(kRecMet, kVersion)) {
            for (auto* list : { &g_extraFemaleVoices, &g_extraMaleVoices }) {
                a_intfc->WriteRecordData(static_cast<std::uint32_t>(list->size()));
                for (auto& c : *list) {
                    WriteForm(a_intfc, c.id);
                    WriteString(a_intfc, c.name);
                }
            }
            a_intfc->WriteRecordData(static_cast<std::uint32_t>(g_extraRaces.size()));
            for (auto id : g_extraRaces) {
                WriteForm(a_intfc, id);
            }
        }
        // real NPC entries first: loading puts them into free entries, then SLOT / SEXF / ADDF find them by ref
        for (const auto& s : g_slots) {
            if (s.real && s.ref && a_intfc->OpenRecord(kRecReal, kVersion)) {
                WriteForm(a_intfc, s.ref);
                WriteForm(a_intfc, s.base);
                WriteString(a_intfc, s.defaultName);
                WriteForm(a_intfc, s.defaultRace);
                a_intfc->WriteRecordData(std::uint8_t(s.defaultFemale));
            }
            if (s.real && s.ref && s.textSaved && a_intfc->OpenRecord(kRecRealText, kVersion)) {
                WriteForm(a_intfc, s.ref);
                a_intfc->WriteRecordData(std::uint8_t(s.textHad));
                WriteString(a_intfc, s.textName);
                WriteForm(a_intfc, s.textMessage);
                WriteForm(a_intfc, s.textQuest);
                a_intfc->WriteRecordData(s.textInstance);
                a_intfc->WriteRecordData(s.textTemper);
            }
            if (s.real && s.ref && !s.ownGear.empty() && a_intfc->OpenRecord(kRecOwnGear, kVersion)) {
                WriteForm(a_intfc, s.ref);
                a_intfc->WriteRecordData(static_cast<std::uint32_t>(s.ownGear.size()));
                for (auto& [id, count] : s.ownGear) {
                    WriteForm(a_intfc, id);
                    a_intfc->WriteRecordData(count);
                }
                a_intfc->WriteRecordData(static_cast<std::uint32_t>(s.ownWorn.size()));
                for (auto id : s.ownWorn) {
                    WriteForm(a_intfc, id);
                }
            }
        }
        for (std::size_t i = 0; i < g_slots.size(); ++i) {
            const auto& s = g_slots[i];
            if (!s.Active() || !a_intfc->OpenRecord(kRecSlot, kVersion)) {
                continue;
            }
            WriteForm(a_intfc, s.ref);
            WriteString(a_intfc, s.name);
            WriteString(a_intfc, s.preset);
            WriteString(a_intfc, s.headMesh);
            WriteForm(a_intfc, s.race);
            WriteForm(a_intfc, s.voice);
            WriteForm(a_intfc, s.style);
            WriteForm(a_intfc, s.npcClass);
            a_intfc->WriteRecordData(static_cast<std::uint32_t>(s.spells.size()));
            for (auto id : s.spells) {
                WriteForm(a_intfc, id);
            }
        }
        for (const auto& s : g_slots) {
            if (s.Active() && a_intfc->OpenRecord(kRecSex, kVersion)) {
                WriteForm(a_intfc, s.ref);
                a_intfc->WriteRecordData(std::uint8_t(s.female));
            }
            if (!s.Active() && s.added && a_intfc->OpenRecord(kRecAdded, kVersion)) {
                WriteForm(a_intfc, s.ref);
            }
            if (s.keep && s.ref && a_intfc->OpenRecord(kRecKeep, kVersion)) {
                WriteForm(a_intfc, s.ref);
            }
            if (s.preSummon && s.ref && a_intfc->OpenRecord(kRecPreSummon, kVersion)) {
                WriteForm(a_intfc, s.ref);
            }
            if (s.home && s.Active() && s.ref && a_intfc->OpenRecord(kRecHome, kVersion)) {
                WriteForm(a_intfc, s.ref);
            }
            if (s.home && s.rejoinKind && s.Active() && s.ref && a_intfc->OpenRecord(kRecRejoin, kVersion)) {
                WriteForm(a_intfc, s.ref);
                a_intfc->WriteRecordData(s.rejoinKind);
                WriteForm(a_intfc, s.rejoinQuest);
                WriteString(a_intfc, s.rejoinScript);
                WriteString(a_intfc, s.rejoinAlias);
            }
            // NG fix (user: a follower saved naked got her clothes put back on after the load): the remembered list
            // is from the last preset pass, before you undressed her. A follower that is out in the world (not in
            // storage, not sent home) saves what it wears NOW - the load's re-dress then puts back only that.
            auto dress = s.dress;
            if (s.Active() && s.ref && !s.home) {
                if (auto a = RE::TESForm::LookupByID<RE::Actor>(s.ref); a && a->Is3DLoaded() && !a->IsDisabled()) {
                    dress = WornIds(a);
                }
            }
            if (!dress.empty() && s.Active() && s.ref && a_intfc->OpenRecord(kRecDress, kVersion)) {
                WriteForm(a_intfc, s.ref);
                a_intfc->WriteRecordData(static_cast<std::uint32_t>(dress.size()));
                for (auto id : dress) {
                    WriteForm(a_intfc, id);
                }
            }
            if (s.Active() && s.ref && !s.erinPreset.empty() && a_intfc->OpenRecord(kRecErin, kVersion)) {
                WriteForm(a_intfc, s.ref);
                WriteString(a_intfc, s.erinPreset);
            }
            if (!s.statDefaults.empty() && a_intfc->OpenRecord(kRecStats, kVersion)) {
                WriteForm(a_intfc, s.ref);
                a_intfc->WriteRecordData(static_cast<std::uint32_t>(s.statDefaults.size()));
                for (auto& [name, value] : s.statDefaults) {
                    WriteString(a_intfc, name);
                    a_intfc->WriteRecordData(value);
                }
            }
        }
    }

    // Back to the esp's state for every slot and style (a new game, or before a save's data is read).
    void ResetAll()
    {
        std::lock_guard lock(g_lock);
        for (std::size_t i = 0; i < g_slots.size(); ++i) {
            auto& s = g_slots[i];
            if (s.real) {
                s = Slot{};  // NG 1.2: real NPC entries are freed (the save's REAL records fill them again)
                s.real = true;
                continue;
            }
            s.name = s.defaultName;
            s.preset.clear();
            s.headMesh.clear();
            s.erinPreset.clear();
            s.race = s.defaultRace;
            s.voice = s.defaultVoice;
            s.style = s.defaultStyle;
            s.npcClass = s.defaultClass;
            s.female = s.defaultFemale;
            s.added = false;
            s.keep = false;
            s.preSummon = false;
            s.home = false;
            s.rejoinKind = 0;
            s.rejoinQuest = 0;
            s.rejoinScript.clear();
            s.rejoinAlias.clear();
            s.dress.clear();
            s.statDefaults.clear();
            s.spells.clear();
        }
        for (int i = 0; i < kStyles; ++i) {
            g_styleNames[i] = kStyleDefaultNames[i];
            WriteStyle(g_styles[i], g_styleDefaults[i]);
        }
        g_extraFemaleVoices.clear();
        g_extraMaleVoices.clear();
        g_extraRaces.clear();
        g_stylesEnabled = true;
        g_classesEnabled = true;
        g_autoEquip = false;
        g_allSpells = false;
    }

    // Current Settings page values -> the file.
    void SaveSettings()
    {
        nlohmann::json j = nlohmann::json::object();
        for (int i = 0; i < static_cast<int>(Global::kCount); ++i) {
            if (kGlobalKeys[i]) {
                j[kGlobalKeys[i]] = GetGlobal(static_cast<Global>(i));
            }
        }
        {
            std::lock_guard lock(g_lock);
            j["CustomCombatStyles"] = g_stylesEnabled;
            j["CustomClasses"] = g_classesEnabled;
            j["AutoEquip"] = g_autoEquip;
            j["IncludeEquipment"] = g_includeEquip;
            j["CustomSpells"] = g_spellsEnabled;
            j["FullInventoryPlayer"] = g_fullInvPlayer.load();
            j["FullInventoryNPC"] = g_fullInvNpc.load();
            j["KeepClothes"] = g_keepClothes.load();
            j["SafeMode"] = g_safeMode.load();
            j["ScanRadius"] = g_scanRadius;
            j["NearbyRows"] = g_nearbyRows;
            j["NearbyWidths"] = g_nearbyWidths;
            j["PresetRows"] = g_presetRows;
            j["PresetWidths"] = g_presetWidths;
        }
        const auto key = OpenWindowKey();
        j["OpenWindowKey"] = { { "VirtualKey", key.vk }, { "Mods", key.mods } };
        const auto summon = SummonKey();
        j["SummonKey"] = { { "VirtualKey", summon.vk }, { "Mods", summon.mods } };
        const auto summonAll = SummonAllKey();
        j["SummonAllKey"] = { { "VirtualKey", summonAll.vk }, { "Mods", summonAll.mods } };
        const auto store = StoreKey();
        j["StoreKey"] = { { "VirtualKey", store.vk }, { "Mods", store.mods } };
        const auto savePreset = SavePresetKey();
        j["SavePresetKey"] = { { "VirtualKey", savePreset.vk }, { "Mods", savePreset.mods } };
        const auto openInv = OpenInventoryKey();
        j["OpenInventoryKey"] = { { "VirtualKey", openInv.vk }, { "Mods", openInv.mods } };
        const auto nearbyWin = NearbyWindowKey();
        j["NearbyWindowKey"] = { { "VirtualKey", nearbyWin.vk }, { "Mods", nearbyWin.mods } };
        const auto equipKey = EquipKey();
        j["EquipKey"] = { { "VirtualKey", equipKey.vk }, { "Mods", equipKey.mods } };
        const auto safeKey = SafeKey();
        j["SafeModeKey"] = { { "VirtualKey", safeKey.vk }, { "Mods", safeKey.mods } };
        Files::WriteJson(Files::SettingsFile(), j);
    }

    // The settings that need no game: Open Window hotkey and the Nearby Actors column widths.
    void LoadUiSettings(const nlohmann::json& a_j)
    {
        if (auto v = Files::Find(a_j, "SafeMode"); v && v->is_boolean()) {
            g_safeMode = v->get<bool>();  // (190) here, not in LoadSettings: the main menu shows it before a game is loaded
        }
        for (auto [name, store] : { std::pair{ "OpenWindowKey", &g_openKey }, std::pair{ "SummonKey", &g_summonKey }, std::pair{ "SummonAllKey", &g_summonAllKey }, std::pair{ "StoreKey", &g_storeKey },
                                     std::pair{ "SavePresetKey", &g_savePresetKey }, std::pair{ "OpenInventoryKey", &g_openInvKey },
                                     std::pair{ "NearbyWindowKey", &g_nearbyWinKey }, std::pair{ "EquipKey", &g_equipKey }, std::pair{ "SafeModeKey", &g_safeKey } }) {
            if (auto v = Files::Find(a_j, name); v && v->is_object()) {
                KeyBinding k;
                if (auto vk = Files::Find(*v, "VirtualKey"); vk && vk->is_number_unsigned()) {
                    k.vk = std::min<std::uint32_t>(vk->get<std::uint32_t>(), 255);
                }
                if (auto m = Files::Find(*v, "Mods"); m && m->is_number_unsigned()) {
                    k.mods = m->get<std::uint32_t>() & (kModCtrl | kModShift | kModAlt);
                }
                *store = static_cast<std::uint64_t>(k.vk) | (static_cast<std::uint64_t>(k.mods) << 32);
            }
        }
        for (auto [name, store] : { std::pair{ "NearbyWidths", &g_nearbyWidths }, std::pair{ "PresetWidths", &g_presetWidths } }) {
            if (auto v = Files::Find(a_j, name); v && v->is_array()) {
                std::vector<float> w;
                for (auto& x : *v) {
                    if (x.is_number()) {
                        w.push_back(std::clamp(x.get<float>(), 20.0f, 2000.0f));
                    }
                }
                std::lock_guard lock(g_lock);
                *store = std::move(w);
            }
        }
        if (auto v = Files::Find(a_j, "PresetRows"); v && v->is_number_integer()) {
            std::lock_guard lock(g_lock);
            g_presetRows = std::clamp(v->get<int>(), 1, 50);
        }
    }

    // The file -> globals + flags (over what the save had). No file yet = the save's values stay.
    void LoadSettings()
    {
        auto j = Files::ReadJson(Files::SettingsFile());
        if (!j) {
            return;
        }
        for (int i = 0; i < static_cast<int>(Global::kCount); ++i) {
            if (auto v = kGlobalKeys[i] ? Files::Find(*j, kGlobalKeys[i]) : nullptr; v && v->is_number()) {
                if (auto g = g_globals[i]) {
                    g->value = static_cast<float>(v->get<int>());
                }
            }
        }
        auto flag = [&](const char* a_key, bool& a_out) {
            if (auto v = Files::Find(*j, a_key); v && v->is_boolean()) {
                a_out = v->get<bool>();
            }
        };
        std::lock_guard lock(g_lock);
        flag("CustomCombatStyles", g_stylesEnabled);
        flag("CustomClasses", g_classesEnabled);
        flag("AutoEquip", g_autoEquip);
        flag("IncludeEquipment", g_includeEquip);
        flag("CustomSpells", g_spellsEnabled);
        {
            bool player = g_fullInvPlayer.load(), npc = g_fullInvNpc.load();
            flag("FullInventoryPlayer", player);
            flag("FullInventoryNPC", npc);
            g_fullInvPlayer = player;
            g_fullInvNpc = npc;
            bool keep = g_keepClothes.load();
            flag("KeepClothes", keep);
            g_keepClothes = keep;
        }
        if (auto v = Files::Find(*j, "ScanRadius"); v && v->is_number()) {
            g_scanRadius = std::clamp(v->get<float>(), 1.0f, 100.0f);
        }
        if (auto v = Files::Find(*j, "NearbyRows"); v && v->is_number_integer()) {
            g_nearbyRows = std::clamp(v->get<int>(), 1, 50);
        }
        LoadUiSettings(*j);
    }

    void OnRevert(SKSE::SerializationInterface*)
    {
        ++g_generation;
        for (int i = g_lfCount; i < static_cast<int>(g_slots.size()); ++i) {
            RestoreRealBase(i, false, true);  // NG 1.2: real NPCs' base name / sex (+ head data if not shown) back before their entries are freed
        }
        ResetAll();
        for (std::size_t i = 0; i < g_slots.size(); ++i) {
            ApplyBase(static_cast<int>(i), false);  // base forms back to the esp values (they stay in memory between loads)
        }
    }

    void OnLoad(SKSE::SerializationInterface* a_intfc)
    {
        std::uint32_t type = 0, version = 0, length = 0;
        std::lock_guard lock(g_lock);
        while (a_intfc->GetNextRecordInfo(type, version, length)) {
            g_loadVersion = version;
            if (version != kVersion && version != 1) {
                logger::warn("Some saved follower data ({:08X}, version {}) is from another version of the mod and was skipped", type, version);
                continue;
            }
            if (type == kRecSettings) {
                std::uint8_t a = 1, b = 1, c = 0, d = 0;
                a_intfc->ReadRecordData(a);
                a_intfc->ReadRecordData(b);
                a_intfc->ReadRecordData(c);
                a_intfc->ReadRecordData(d);
                g_stylesEnabled = a != 0;
                g_classesEnabled = b != 0;
                g_autoEquip = c != 0;
                g_allSpells = d != 0;
            } else if (type == kRecStyles) {
                for (int i = 0; i < kStyles; ++i) {
                    std::string                     name;
                    std::array<float, kStyleValues> v{};
                    if (!ReadString(a_intfc, name) || a_intfc->ReadRecordData(v.data(), sizeof(float) * kStyleValues) != sizeof(float) * kStyleValues) {
                        break;
                    }
                    g_styleNames[i] = name;
                    WriteStyle(g_styles[i], v);
                }
            } else if (type == kRecMet) {
                for (auto* list : { &g_extraFemaleVoices, &g_extraMaleVoices }) {
                    std::uint32_t n = 0;
                    a_intfc->ReadRecordData(n);
                    for (std::uint32_t k = 0; k < n && k < 1000; ++k) {
                        Choice c;
                        c.id = ReadForm(a_intfc);
                        ReadString(a_intfc, c.name);
                        if (c.id) {
                            list->push_back(std::move(c));
                        }
                    }
                }
                std::uint32_t n = 0;
                a_intfc->ReadRecordData(n);
                for (std::uint32_t k = 0; k < n && k < 1000; ++k) {
                    if (auto id = ReadForm(a_intfc)) {
                        g_extraRaces.push_back(id);
                    }
                }
            } else if (type == kRecReal) {
                Slot in;
                in.real = true;
                in.ref = ReadForm(a_intfc);
                in.base = ReadForm(a_intfc);
                ReadString(a_intfc, in.defaultName);
                in.defaultRace = ReadForm(a_intfc);
                std::uint8_t female = 0;
                a_intfc->ReadRecordData(female);
                in.defaultFemale = female != 0;
                in.female = in.defaultFemale;
                in.name = in.defaultName;
                in.race = in.defaultRace;
                if (auto a = Lookup<RE::Actor>(in.ref); a && a->GetActorBase()) {
                    OwnDefaults(a->GetActorBase(), in);  // its plugin's skin / outfit / voice (kDataLoaded snapshot)
                    in.voice = in.defaultVoice;
                }
                auto free = std::find_if(g_slots.begin() + g_lfCount, g_slots.end(), [](const Slot& s) { return s.real && !s.ref; });
                if (!in.ref || !Lookup<RE::Actor>(in.ref)) {
                    logger::warn("A saved NPC follower ({:08X}) isn't in the game any more - was its mod removed? Skipped", in.ref);
                } else if (std::any_of(g_slots.begin(), g_slots.end(), [&](const Slot& s) { return s.ref == in.ref; }) || free == g_slots.end()) {
                    logger::warn("A saved NPC follower ({:08X}) was listed twice or there was no free entry - skipped", in.ref);
                } else {
                    *free = std::move(in);
                }
            } else if (type == kRecRealText) {
                const auto   ref = ReadForm(a_intfc);
                std::uint8_t had = 0;
                std::string  name;
                a_intfc->ReadRecordData(had);
                ReadString(a_intfc, name);
                const auto   message = ReadForm(a_intfc);
                const auto   quest = ReadForm(a_intfc);
                std::int32_t instance = -1;
                float        temper = 1.0f;
                a_intfc->ReadRecordData(instance);
                a_intfc->ReadRecordData(temper);
                auto it = std::find_if(g_slots.begin(), g_slots.end(), [&](const Slot& s) { return s.real && s.ref && s.ref == ref; });
                if (it != g_slots.end()) {
                    it->textSaved = true;
                    it->textHad = had != 0;
                    it->textName = std::move(name);
                    it->textMessage = message;
                    it->textQuest = quest;
                    it->textInstance = instance;
                    it->textTemper = temper;
                }
            } else if (type == kRecOwnGear) {
                const auto                                       ref = ReadForm(a_intfc);
                std::vector<std::pair<RE::FormID, std::int32_t>> gear;
                std::vector<RE::FormID>                          worn;
                std::uint32_t                                    n = 0;
                a_intfc->ReadRecordData(n);
                for (std::uint32_t k = 0; k < n && k < 1000; ++k) {
                    const auto   id = ReadForm(a_intfc);
                    std::int32_t count = 0;
                    a_intfc->ReadRecordData(count);
                    if (id && count > 0) {
                        gear.emplace_back(id, count);
                    }
                }
                a_intfc->ReadRecordData(n);
                for (std::uint32_t k = 0; k < n && k < 1000; ++k) {
                    if (const auto id = ReadForm(a_intfc)) {
                        worn.push_back(id);
                    }
                }
                auto it = std::find_if(g_slots.begin(), g_slots.end(), [&](const Slot& s) { return s.real && s.ref && s.ref == ref; });
                if (it != g_slots.end()) {
                    it->ownGear = std::move(gear);
                    it->ownWorn = std::move(worn);
                }
            } else if (type == kRecSlot) {
                const auto ref = ReadForm(a_intfc);
                Slot       in;
                ReadString(a_intfc, in.name);
                ReadString(a_intfc, in.preset);
                in.preset = PresetKey(std::move(in.preset));
                ReadString(a_intfc, in.headMesh);
                in.race = ReadForm(a_intfc);
                in.voice = ReadForm(a_intfc);
                in.style = ReadForm(a_intfc);
                in.npcClass = ReadForm(a_intfc);
                std::uint32_t n = 0;
                a_intfc->ReadRecordData(n);
                for (std::uint32_t k = 0; k < n && k < 1000; ++k) {
                    if (auto id = ReadForm(a_intfc)) {
                        in.spells.push_back(id);
                    }
                }
                auto it = std::find_if(g_slots.begin(), g_slots.end(), [&](const Slot& s) { return s.ref == ref; });
                if (it == g_slots.end()) {
                    logger::warn("A saved follower ({:08X}) doesn't exist in LazyFollowers.esp any more - skipped", ref);
                    continue;
                }
                it->name = in.name;
                it->preset = in.preset;
                it->headMesh = in.headMesh;
                it->race = in.race ? in.race : it->defaultRace;
                it->voice = in.voice ? in.voice : it->defaultVoice;
                it->style = in.style ? in.style : it->defaultStyle;
                it->npcClass = in.npcClass ? in.npcClass : it->defaultClass;
                it->spells = std::move(in.spells);
            } else if (type == kRecSex) {
                const auto   ref = ReadForm(a_intfc);
                std::uint8_t female = 0;
                a_intfc->ReadRecordData(female);
                auto it = std::find_if(g_slots.begin(), g_slots.end(), [&](const Slot& s) { return s.ref == ref; });
                if (it != g_slots.end()) {
                    it->female = female != 0;
                }
            } else if (type == kRecAdded) {
                const auto ref = ReadForm(a_intfc);
                auto it = std::find_if(g_slots.begin(), g_slots.end(), [&](const Slot& s) { return s.ref == ref; });
                if (it != g_slots.end()) {
                    it->added = true;
                }
            } else if (type == kRecKeep) {
                const auto ref = ReadForm(a_intfc);
                auto it = std::find_if(g_slots.begin(), g_slots.end(), [&](const Slot& s) { return s.ref == ref; });
                if (it != g_slots.end()) {
                    it->keep = true;
                }
            } else if (type == kRecPreSummon) {
                const auto ref = ReadForm(a_intfc);
                auto it = std::find_if(g_slots.begin(), g_slots.end(), [&](const Slot& s) { return s.ref == ref; });
                if (it != g_slots.end()) {
                    it->preSummon = true;
                }
            } else if (type == kRecHome) {
                const auto ref = ReadForm(a_intfc);
                auto it = std::find_if(g_slots.begin(), g_slots.end(), [&](const Slot& s) { return ref && s.ref == ref; });
                if (it != g_slots.end()) {
                    it->home = true;
                }
            } else if (type == kRecRejoin) {
                const auto   ref = ReadForm(a_intfc);
                std::uint8_t kind = 0;
                a_intfc->ReadRecordData(kind);
                const auto  quest = ReadForm(a_intfc);
                std::string script, alias;
                if (ReadString(a_intfc, script) && ReadString(a_intfc, alias) && quest && kind) {
                    auto it = std::find_if(g_slots.begin(), g_slots.end(), [&](const Slot& s) { return ref && s.ref == ref; });
                    if (it != g_slots.end()) {
                        it->rejoinKind = kind;
                        it->rejoinQuest = quest;
                        it->rejoinScript = std::move(script);
                        it->rejoinAlias = std::move(alias);
                    }
                }
            } else if (type == kRecDress) {
                const auto              ref = ReadForm(a_intfc);
                std::uint32_t           n = 0;
                std::vector<RE::FormID> ids;
                a_intfc->ReadRecordData(n);
                for (std::uint32_t k = 0; k < n && k < 200; ++k) {
                    if (const auto id = ReadForm(a_intfc)) {
                        ids.push_back(id);
                    }
                }
                auto it = std::find_if(g_slots.begin(), g_slots.end(), [&](const Slot& s) { return ref && s.ref == ref; });
                if (it != g_slots.end()) {
                    it->dress = std::move(ids);
                }
            } else if (type == kRecErin) {
                const auto  ref = ReadForm(a_intfc);
                std::string file;
                ReadString(a_intfc, file);
                auto it = std::find_if(g_slots.begin(), g_slots.end(), [&](const Slot& s) { return s.ref && s.ref == ref; });
                if (it != g_slots.end()) {
                    it->erinPreset = std::move(file);
                }
            } else if (type == kRecStats) {
                const auto                   ref = ReadForm(a_intfc);
                std::uint32_t                n = 0;
                std::map<std::string, float> d;
                a_intfc->ReadRecordData(n);
                for (std::uint32_t k = 0; k < n && k < 100; ++k) {
                    std::string name;
                    float       value = 0.0f;
                    if (!ReadString(a_intfc, name) || !a_intfc->ReadRecordData(value)) {
                        break;
                    }
                    d[name] = value;
                }
                auto it = std::find_if(g_slots.begin(), g_slots.end(), [&](const Slot& s) { return s.ref == ref; });
                if (it != g_slots.end()) {
                    it->statDefaults = std::move(d);
                }
            } else {
                logger::warn("The save has follower data this version doesn't know ({:08X}) - ignored", type);
            }
        }
        // sex on the base NPCs now, before the followers' 3D is built (the rest follows in OnGameLoaded)
        for (std::size_t i = 0; i < g_slots.size(); ++i) {
            ApplySex(static_cast<int>(i));
            ApplyRealSkin(static_cast<int>(i));  // NG 1.2: before the 3D is built too
        }
        SetKeepRefsLocked();  // (150) Keep Clothes knows the followers before their 3D / outfit is set up
    }
    std::atomic<unsigned>     g_autoScanTicket{ 0 };

    void AutoScanSoon()
    {
        const unsigned ticket = ++g_autoScanTicket;
        After(kScanDelay, [ticket]() {
            if (ticket == g_autoScanTicket.load()) {
                ScanNearby();
            }
        });
    }

    // Clears the slot's "waiting after a load" flag; true if it was set (main thread or event thread).
    bool TakeLoadWait(int a_slot)
    {
        std::lock_guard lock(g_lock);
        if (a_slot < 0 || a_slot >= static_cast<int>(g_loadWait.size()) || !g_loadWait[a_slot]) {
            return false;
        }
        g_loadWait[a_slot] = 0;
        return true;
    }

    // (109) User (ShowRaceMenu NPC session 2026-11-17: Vicky, standing in the player's room when the save loaded,
    // got no preset - no face tint, plain plugin face; Ciel, who walked in later, got hers): a follower whose 3D
    // was not built yet when the load finished is checked every 0.25 s (60 s at most) and gets its preset pass
    // once the 3D is there. Stops when the 3D-load event took over (flag cleared), she is disabled / gone, the
    // time is up (a follower in another cell: her 3D-load event applies it later) or a new game is loaded.
    void WaitForLoad(int a_slot, int a_tries)
    {
        After(0.25f, [a_slot, a_tries]() {
            auto actor = ActorOf(a_slot);
            std::string name;
            {
                std::lock_guard lock(g_lock);
                if (a_slot >= static_cast<int>(g_loadWait.size()) || !g_loadWait[a_slot]) {
                    return;  // its 3D-load event scheduled the pass
                }
                name = g_slots[a_slot].name;
            }
            if (actor && actor->Is3DLoaded()) {
                if (TakeLoadWait(a_slot)) {
                    Out(std::format("{} - 3D ready {:.2f} s after the load - preset pass", name, (kLoadWaitTries - a_tries + 1) * 0.25f));
                    ScheduleUpdate(a_slot, false);
                }
                return;
            }
            if (!actor || actor->IsDisabled() || a_tries <= 0) {
                TakeLoadWait(a_slot);
                Out(std::format("{} - 3D still not there after the load ({}) - its next 3D load applies the preset", name,
                    !actor ? "no actor" : actor->IsDisabled() ? "disabled" : "60 s"));
                return;
            }
            WaitForLoad(a_slot, a_tries - 1);
        });
    }

    // Diagnostics (149, user: a follower stored naked comes back dressed from Summon NPC, NFF off - log 01:01:49 ->
    // 01:01:50 dressed before its 3D loaded): one line per item put on / taken off one of our followers, by anyone
    // (game, other mods, us), to see at which summon step (teammate on / Enable / MoveTo) the clothes go on.
    // Diagnostics (149c): the call stack at this point, one entry per frame: "SkyrimSE+RVA" (look up with
    // Tools\addrlib.py --rva) or "<dll>+offset" for other modules (SKSE plugins). Our own frames are skipped.
    std::string StackLog()
    {
        void*      frames[40]{};
        const auto n = RtlCaptureStackBackTrace(1, 40, frames, nullptr);
        const auto gameBase = REL::Module::get().base();
        HMODULE    self = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&StackLog), &self);
        std::string out;
        for (USHORT i = 0; i < n; ++i) {
            HMODULE mod = nullptr;
            if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(frames[i]), &mod) || !mod) {
                out += std::format(" ?{:X}", reinterpret_cast<std::uintptr_t>(frames[i]));
                continue;
            }
            if (mod == self) {
                continue;
            }
            const auto off = reinterpret_cast<std::uintptr_t>(frames[i]) - reinterpret_cast<std::uintptr_t>(mod);
            if (reinterpret_cast<std::uintptr_t>(mod) == gameBase) {
                out += std::format(" SkyrimSE+{:X}", off);
            } else {
                char path[MAX_PATH]{};
                GetModuleFileNameA(mod, path, MAX_PATH);
                out += std::format(" {}+{:X}", std::filesystem::path(path).filename().string(), off);
            }
        }
        return out;
    }

    // The base NPC's outfit and its items (diagnostics 149c)
    std::string OutfitLog(RE::Actor* a_actor)
    {
        auto npc = a_actor ? a_actor->GetActorBase() : nullptr;
        auto o = npc ? npc->defaultOutfit : nullptr;
        if (!o) {
            return "outfit none";
        }
        std::string out = std::format("outfit {:08X} [", o->GetFormID());
        for (auto item : o->outfitItems) {
            if (item) {
                out += std::format(" {} {:08X}", item->GetName(), item->GetFormID());
            }
        }
        return out + " ]";
    }

    // Shared code of Save All / Save Each: the follower's data as the NPC files store it.
    Files::NPCData ToNPCData(int a_slot)
    {
        Files::NPCData n;
        auto           actor = ActorOf(a_slot);
        {
            std::lock_guard lock(g_lock);
            const auto&     s = g_slots[a_slot];
            n.actor = s.ref;
            n.slotId = a_slot;
            n.presetName = s.name;
            n.preset = s.preset;
            n.headMesh = s.headMesh;
            n.erinPreset = s.erinPreset;
            n.female = s.female ? 1 : 0;
            n.style = s.style;
            n.voice = s.voice;
            n.race = s.race;
            n.npcClass = s.npcClass;
            n.spells = s.spells;
        }
        if (actor) {
            for (auto g : WornGear(actor)) {
                n.equipment.push_back(g->GetFormID());
            }
        }
        return n;
    }

    // The ConfigManager's loadNPCActorVars + loadNPCSpellVars + loadNPCGear for one slot.
    // a_summon (NG, user: Pre Summon of a kept follower): summoned to the player after the full apply.
    void ApplyNPCData(int a_slot, const Files::NPCData& a_n, bool a_summon)
    {
        auto actor = ActorOf(a_slot);
        if (!actor) {
            return;
        }
        RemoveSlotSpells(a_slot);
        {
            std::lock_guard lock(g_lock);
            auto&           s = g_slots[a_slot];
            if (!a_n.presetName.empty()) {
                s.name = a_n.presetName;
            }
            s.preset = PresetKey(a_n.preset);
            s.headMesh = a_n.headMesh;
            s.erinPreset = a_n.erinPreset;
            if (Lookup<RE::TESCombatStyle>(a_n.style)) {
                s.style = a_n.style;
            }
            if (Lookup<RE::BGSVoiceType>(a_n.voice)) {
                s.voice = a_n.voice;
            }
            if (Lookup<RE::TESRace>(a_n.race)) {
                s.race = a_n.race;
            }
            if (Lookup<RE::TESClass>(a_n.npcClass)) {
                s.npcClass = a_n.npcClass;
            }
            if (a_n.female >= 0) {
                s.female = a_n.female != 0;  // NG: the slot takes the saved sex (old mod refused a mismatch)
            }
        }
        for (auto id : a_n.spells) {
            AddSlotSpell(a_slot, Lookup<RE::SpellItem>(id));
        }
        ApplyBase(a_slot);

        // enable, gear (UnequipAll, AddItem + EquipItemEx each, QueueNiNodeUpdate), then the full preset
        auto chain = Papyrus::Chain::Make();
        if (actor->IsDisabled()) {
            chain->Then([actor](Papyrus::Done d) { return Papyrus::CallMethod(actor, "ObjectReference", "Enable", d, false); });
        }
        chain->Then([actor](Papyrus::Done d) { return Papyrus::CallMethod(actor, "Actor", "UnequipAll", d); });
        for (auto id : a_n.equipment) {
            auto item = Lookup(id);
            if (!item) {
                continue;
            }
            chain->Then([actor, item](Papyrus::Done d) { return Papyrus::CallMethod(actor, "ObjectReference", "AddItem", d, item, std::int32_t(1), true); });
            chain->Then([actor, item](Papyrus::Done d) { return Papyrus::CallMethod(actor, "Actor", "EquipItemEx", d, item, std::int32_t(0), false, false); });
        }
        chain->Then([actor](Papyrus::Done d) { return Papyrus::CallMethod(actor, "Actor", "QueueNiNodeUpdate", d); });
        chain->ThenDo([a_slot, a_summon]() {
            OnMain([a_slot, a_summon]() {
                if (a_summon) {
                    RefreshAppearance(a_slot, true, false, false, [a_slot]() { SummonUntilArrived(a_slot, 8); });
                } else {
                    RefreshAppearance(a_slot, true);
                }
            });
        });
        chain->Run();
    }

    // ---- Keep in New Games (NG, user: back, but only once RaceMenu is closed - "sometimes it bugs out") ----

    // (203) A kept follower of the file (not a real NPC) is a follower in this game: same name + preset, or same slot and one of them.
    static bool KeptIsBack(const Files::NPCData& a_n)
    {
        std::lock_guard lock(g_lock);
        for (int i = 0; i < static_cast<int>(g_slots.size()); ++i) {
            const auto& s = g_slots[i];
            if (s.real || !s.Active()) {
                continue;
            }
            const bool name = s.name == a_n.presetName, preset = s.preset == PresetKey(a_n.preset);
            if ((name && preset) || (i == a_n.slotId && (name || preset))) {
                return true;
            }
        }
        return false;
    }

    // The followers with Keep in New Game ticked -> LazyFollowersNGKeep.json (LazyFollowersNPC.json's layout).
    // A taken-over real NPC (e.g. Sofia) gets "RealNPC": true - a new game takes it over again (RestoreKept).
    // (190) "Waiting": true = a kept NPC that did not come back in a new game (its voice mod off, no free entry): it
    // stays in the file for the next new game until it is a follower again - then its own Keep box decides.
    // (203) Also every kept follower Safe Mode left out of a new game (HoldKept).
    // Nothing ticked and no file yet: no file written. Main thread.
    void WriteKeepFile()
    {
        nlohmann::json        j = nlohmann::json::object();
        int                   n = 0;
        std::set<std::string> back;  // the real NPCs that are followers now ("Actor" values)
        for (int i = 0; i < static_cast<int>(g_slots.size()); ++i) {
            bool active = false, real = false, summon = false;
            {
                std::lock_guard lock(g_lock);
                active = g_slots[i].Active() && g_slots[i].keep && g_slots[i].ref;
                real = g_slots[i].real;
                summon = g_slots[i].preSummon;
            }
            if (real) {
                if (auto a = ActorOf(i)) {
                    back.insert(Files::FormData(a));
                }
            }
            if (active) {
                auto v = Files::NPCToJson(ToNPCData(i), true);
                if (real) {
                    v["RealNPC"] = true;
                }
                v["PreSummon"] = summon;
                j["NPC" + std::to_string(n++)] = std::move(v);
            }
        }
        std::error_code ec;
        const bool      exists = std::filesystem::exists(Files::KeepFile(), ec);
        int             waiting = 0;
        if (auto old = exists ? Files::ReadJson(Files::KeepFile()) : std::nullopt) {
            for (auto& [key, value] : old->items()) {
                auto flag = Files::Find(value, "Waiting");
                auto who = Files::Find(value, "Actor");
                if (!flag || !flag->is_boolean() || !flag->get<bool>()) {
                    continue;
                }
                const auto d = value.contains("RealNPC") ? std::nullopt : Files::NPCFromJson(value);
                if (d ? !KeptIsBack(*d) : !(who && who->is_string() && back.contains(who->get<std::string>()))) {
                    j["NPC" + std::to_string(n + waiting++)] = value;
                }
            }
        }
        if (n + waiting == 0 && !exists) {
            return;
        }
        if (Files::WriteJson(Files::KeepFile(), j)) {
            Out(std::format("Keep in New Game: {} followers written{}", n, waiting ? std::format(", {} more still waiting to come back", waiting) : std::string{}));
        } else {
            logger::warn("Keep in New Game: couldn't save {}", Files::KeepFile().string());
        }
    }

    // (203) One entry of the keep file as the Followers page's list shows and finds it.
    KeptFollower KeptEntry(const nlohmann::json& a_value)
    {
        const auto text = [&](const char* a_key) {
            const auto v = Files::Find(a_value, a_key);
            return v && v->is_string() ? v->get<std::string>() : std::string{};
        };
        KeptFollower k{ text("PresetName"), text("Preset"), text("Actor") };
        if (const auto v = Files::Find(a_value, "slotId"); v && v->is_number_integer()) {
            k.slot = v->get<int>();
        }
        return k;
    }

    // (203, user: "Hold them back") A new game in Safe Mode: the kept followers don't come, not even without their look (one can
    // crash the game by itself). Each is marked "Waiting", so this game's saves leave it in the file for the next new game.
    void HoldKept()
    {
        auto j = Files::ReadJson(Files::KeepFile());
        if (!j || !j->is_object()) {
            return;
        }
        std::vector<KeptFollower> held;
        for (auto& [key, value] : j->items()) {
            if (value.is_object()) {
                value["Waiting"] = true;
                held.push_back(KeptEntry(value));
            }
        }
        if (held.empty()) {
            return;
        }
        if (!Files::WriteJson(Files::KeepFile(), *j)) {
            logger::warn("Keep in New Game: couldn't save {} - the list isn't changed in this game", Files::KeepFile().string());
            g_keepPending = true;  // no save of this game writes the list over
        }
        logger::info("Keep in New Game: Safe Mode is on - {} followers held back, they stay on the list for the next new game", held.size());
        std::lock_guard lock(g_lock);
        g_keptHeld = std::move(held);
    }

    // The kept followers -> their slots (each: enable, gear, full preset), then the player's face refresh
    // that ends every pass. Main thread, new game only.
    void RestoreKept()
    {
        auto j = Files::ReadJson(Files::KeepFile());
        int  n = 0;
        if (j) {
            bool                                          waited = false;  // (203) one that was held back is here now
            std::vector<int>                              used;
            std::vector<std::pair<Files::NPCData, bool>> reals;  // + Pre Summon
            for (auto& [key, value] : j->items()) {
                auto       d = Files::NPCFromJson(value);
                const auto ps = value.is_object() ? Files::Find(value, "PreSummon") : nullptr;
                const bool summon = ps && ps->is_boolean() && ps->get<bool>();
                if (d && value.is_object() && value.contains("RealNPC")) {
                    value["Waiting"] = true;  // (190) until it is a follower again (WriteKeepFile)
                    reals.emplace_back(std::move(*d), summon);
                    continue;
                }
                if (!d || d->slotId < 0 || d->slotId >= g_lfCount) {
                    continue;
                }
                // (203) its slot went to another kept follower (made in a game this one was held back from): the next free one
                for (int i = 0; i < g_lfCount && std::find(used.begin(), used.end(), d->slotId) != used.end(); ++i) {
                    if (std::find(used.begin(), used.end(), i) == used.end()) {
                        d->slotId = i;
                    }
                }
                if (std::find(used.begin(), used.end(), d->slotId) != used.end()) {
                    logger::warn("Keep in New Game: {} couldn't come back (no free slot)", d->presetName);
                    continue;
                }
                waited = waited || value.contains("Waiting");
                used.push_back(d->slotId);
                Out(std::format("Keep in New Game: {} -> follower {}", d->presetName, d->slotId + 1));
                ApplyNPCData(d->slotId, *d, summon);
                {
                    std::lock_guard lock(g_lock);
                    g_slots[d->slotId].keep = true;  // stays ticked in the new game
                    g_slots[d->slotId].preSummon = summon;
                }
                ++n;
            }
            // NG (user: "it should work, that's what we have been doing"): a kept take-over (e.g. Sofia with
            // Ciel.jslot) is done again exactly like Apply Settings with Override ticked - a free slot gets name,
            // preset, race and the NPC's voice, Apply finds the voice's NPC and it takes over (preset, brought to
            // the player). Its kept worn gear is put on it a few seconds later (after the take-over's gear swap).
            if (!reals.empty()) {
                Files::WriteJson(Files::KeepFile(), *j);
            }
            if (!reals.empty() || waited) {
                After(20.0f, []() {
                    if (g_inGame.load() && !g_keepPending.load()) {
                        WriteKeepFile();  // (190) those that are back wait no longer
                    }
                });
            }
            for (auto& [d, summon] : reals) {
                int freeSlot = -1;
                {
                    std::lock_guard lock(g_lock);
                    for (int i = 0; i < g_lfCount; ++i) {
                        if (!g_slots[i].Listed() && std::find(used.begin(), used.end(), i) == used.end()) {
                            freeSlot = i;
                            break;
                        }
                    }
                }
                const auto preset = PresetKey(d.preset);
                if (freeSlot < 0 || preset.empty() || !Lookup<RE::BGSVoiceType>(d.voice)) {
                    logger::warn("Keep in New Game: {} couldn't come back (no free slot, or its preset / voice is gone) - it stays on the list for your next new game", d.presetName);
                    continue;
                }
                used.push_back(freeSlot);
                Out(std::format("Keep in New Game: {} - taken over again with {}.jslot (voice {:08X})", d.presetName, preset, d.voice));
                ApplyRequest req{ d.presetName, d.race, d.voice, preset + ".jslot", true, true, summon };
                req.erinPreset = d.erinPreset;
                Apply(freeSlot, std::move(req));
                if (auto owner = Lookup<RE::Actor>(d.actor); owner && !d.equipment.empty()) {
                    After(6.0f, [owner, gear = d.equipment]() {
                        OnMain([owner, gear]() {
                            auto chain = Papyrus::Chain::Make();
                            for (auto id : gear) {
                                auto item = Lookup(id);
                                if (!item) {
                                    continue;
                                }
                                chain->Then([owner, item](Papyrus::Done a_d) {
                                    return Papyrus::CallMethod(owner, "ObjectReference", "AddItem", a_d, item, std::int32_t(1), true);
                                });
                                chain->Then([owner, item](Papyrus::Done a_d) {
                                    return Papyrus::CallMethod(owner, "Actor", "EquipItemEx", a_d, item, std::int32_t(0), false, false);
                                });
                            }
                            chain->Run();
                        });
                    });
                }
                ++n;
            }
        }
        BuildLists();
        Out(std::format("Keep in New Game: {} followers brought back", n));
        if (n > 0) {
            SetNotice(std::format("Keep in New Game: {} followers brought back (Summon All brings them to you).", n));
        }
    }

    // RaceMenu was closed in a new game: once nothing is loading and RaceMenu has not opened again, the kept
    // followers come back (0.5 s after the close, so RaceMenu's own work on the player is done).
    void TryRestoreKept(int a_tries)
    {
        OnMain([a_tries]() {
            if (!g_keepPending.load()) {
                return;
            }
            auto ui = RE::UI::GetSingleton();
            if (ui && ui->IsMenuOpen(RE::RaceSexMenu::MENU_NAME)) {
                return;  // opened again: its next close tries again
            }
            if (ui && ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME) && a_tries > 0) {
                After(1.0f, [a_tries]() { TryRestoreKept(a_tries - 1); });
                return;
            }
            g_keepPending = false;
            if (g_safeMode.load() || g_safeForced.load()) {
                HoldKept();
                return;
            }
            RestoreKept();
        });
    }

    // NG (ShowRaceMenu NPC, 2026-11-19): RaceMenu closed - a follower whose race differs from her slot's race was
    // given a new race in it (ShowRaceMenu NPC edits followers there): the slot takes it, so no later pass puts
    // the old race back. Saved in the co-save and, Keep in New Game ticked, in the keep file at once. The preset
    // name stays (ShowRaceMenu NPC saved the preset file). Main thread.
    // NG 1.3.3: a_how = log text ("changed in RaceMenu" / "reset by ShowRaceMenu NPC").
    void RaceMenuClosed(std::string_view a_how)
    {
        if (!g_inGame.load()) {
            return;
        }
        if (g_safeMode.load() || g_safeForced.load()) {
            return;  // (203) Safe Mode didn't put the slots' races on: the ones shown now are not edits
        }
        bool keep = false;
        for (int i = 0; i < static_cast<int>(g_slots.size()); ++i) {
            auto actor = ActorOf(i);
            auto now = actor ? actor->GetRace() : nullptr;
            if (!now || MuManaged(actor)) {
                continue;
            }
            if (AskEditedLook(i, false).mine) {
                continue;  // ShowRaceMenu NPC keeps the new race with its edited look
            }
            std::string name;
            RE::TESRace* old = nullptr;
            {
                std::lock_guard lock(g_lock);
                auto&           s = g_slots[i];
                old = Lookup<RE::TESRace>(s.race);
                if (!s.Active() || !old || old == now) {
                    continue;
                }
                s.race = now->GetFormID();
                keep = keep || s.keep;
                name = s.name;
            }
            Out(std::format("{} - race {}: {:08X} -> {:08X} {} (now the slot's race)", name, a_how, old->GetFormID(), now->GetFormID(), now->GetFormEditorID()));
        }
        if (keep && !g_keepPending.load()) {
            WriteKeepFile();
        }
    }

    std::atomic<bool> g_invShowAll{ false };  // NG: the open ContainerMenu was opened by Open Inventory (every item shown)

    // NG fix (review 2026-11-20): Open Inventory's menu did not open (2 s after the request) -> its "every item" ends,
    // so a later dialogue trade / inventory opened another way shows the game's normal list.
    void ClearShowAllIfNotOpen()
    {
        auto ui = RE::UI::GetSingleton();
        if (g_invShowAll.load() && !(ui && ui->IsMenuOpen(RE::ContainerMenu::MENU_NAME))) {
            g_invShowAll = false;
            logger::info("Open Inventory: the NPC's inventory did not open - every-item list switched off again");
        }
    }
}
