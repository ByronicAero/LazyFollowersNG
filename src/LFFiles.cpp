// LFFiles - combat styles, config / NPC files, Nearby Actors and Save Actor Preset (split from LF.cpp).

#include "LFInternal.h"

namespace LF
{

    // ==================================================================
    // combat styles
    // ==================================================================

    RE::TESCombatStyle* GetStyleForm(int a_index) { return a_index >= 0 && a_index < kStyles ? g_styles[a_index] : nullptr; }

    std::array<float, kStyleValues> StyleDefaults(int a_index)
    {
        return a_index >= 0 && a_index < kStyles ? g_styleDefaults[a_index] : std::array<float, kStyleValues>{};
    }

    // Same order as the MCM's getCombatStyleData (also the config file's order).
    std::array<float, kStyleValues> ReadStyle(const RE::TESCombatStyle* a_s)
    {
        std::array<float, kStyleValues> v{};
        if (!a_s) {
            return v;
        }
        const auto& g = a_s->generalData;
        const auto& m = a_s->meleeData;
        const auto& c = a_s->closeRangeData;
        v = { g.offensiveMult, g.defensiveMult, g.groupOffensiveMult, g.avoidThreatChance, g.meleeScoreMult, g.rangedScoreMult, g.magicScoreMult,
            g.shoutScoreMult, g.staffScoreMult, g.unarmedScoreMult, c.circleMult, c.fallbackMult, c.flankDistanceMult, c.stalkTimeMult,
            a_s->longRangeData.strafeMult, m.attackIncapacitatedMult, m.powerAttackIncapacitatedMult, m.powerAttackBlockingMult, m.bashMult,
            m.bashRecoilMult, m.bashAttackMult, m.bashPowerAttackMult, m.specialAttackMult,
            a_s->flags.all(RE::TESCombatStyle::FLAG::kAllowDualWielding) ? 1.0f : 0.0f };
        return v;
    }

    void WriteStyle(RE::TESCombatStyle* a_s, const std::array<float, kStyleValues>& v)
    {
        if (!a_s) {
            return;
        }
        auto& g = a_s->generalData;
        auto& m = a_s->meleeData;
        auto& c = a_s->closeRangeData;
        g.offensiveMult = v[0];
        g.defensiveMult = v[1];
        g.groupOffensiveMult = v[2];
        g.avoidThreatChance = v[3];
        g.meleeScoreMult = v[4];
        g.rangedScoreMult = v[5];
        g.magicScoreMult = v[6];
        g.shoutScoreMult = v[7];
        g.staffScoreMult = v[8];
        g.unarmedScoreMult = v[9];
        c.circleMult = v[10];
        c.fallbackMult = v[11];
        c.flankDistanceMult = v[12];
        c.stalkTimeMult = v[13];
        a_s->longRangeData.strafeMult = v[14];
        m.attackIncapacitatedMult = v[15];
        m.powerAttackIncapacitatedMult = v[16];
        m.powerAttackBlockingMult = v[17];
        m.bashMult = v[18];
        m.bashRecoilMult = v[19];
        m.bashAttackMult = v[20];
        m.bashPowerAttackMult = v[21];
        m.specialAttackMult = v[22];
        if (v[23] != 0.0f) {
            a_s->flags.set(RE::TESCombatStyle::FLAG::kAllowDualWielding);
        } else {
            a_s->flags.reset(RE::TESCombatStyle::FLAG::kAllowDualWielding);
        }
    }

    void SetStyleName(int a_index, std::string a_name)
    {
        if (a_index < 0 || a_index >= kStyles) {
            return;
        }
        std::lock_guard lock(g_lock);
        g_styleNames[a_index] = std::move(a_name);
    }

    void ResetStyle(int a_index)
    {
        if (a_index < 0 || a_index >= kStyles) {
            return;
        }
        WriteStyle(g_styles[a_index], g_styleDefaults[a_index]);
        std::lock_guard lock(g_lock);
        g_styleNames[a_index] = kStyleDefaultNames[a_index];
    }

    // ==================================================================
    // files
    // ==================================================================

    void SaveConfig()
    {
        OnMain([]() {
            Files::ConfigData cfg;
            auto              l = CurrentLists();
            cfg.femaleVoices = l->femaleVoices;
            cfg.maleVoices = l->maleVoices;
            cfg.races = l->races;
            {
                std::lock_guard lock(g_lock);
                cfg.styleNames = g_styleNames;
            }
            for (int i = 0; i < kStyles; ++i) {
                cfg.styles[i] = ReadStyle(g_styles[i]);
                cfg.hasStyle[i] = true;
            }
            if (Files::WriteConfig(cfg)) {
                SetNotice("Config saved to " + Files::ConfigFile().string());
            } else {
                SetNotice("Couldn't save " + Files::ConfigFile().string(), true);
            }
        });
    }

    void LoadConfig()
    {
        OnMain([]() {
            auto cfg = Files::ReadConfig();
            if (!cfg) {
                SetNotice("Couldn't read " + Files::ConfigFile().string() + " - it is missing or damaged", true);
                return;
            }
            {
                std::lock_guard lock(g_lock);
                for (auto& c : cfg->femaleVoices) {
                    AddChoice(g_extraFemaleVoices, c.id, c.name);
                }
                for (auto& c : cfg->maleVoices) {
                    AddChoice(g_extraMaleVoices, c.id, c.name);
                }
                for (auto& c : cfg->races) {
                    if (std::find(g_extraRaces.begin(), g_extraRaces.end(), c.id) == g_extraRaces.end()) {
                        g_extraRaces.push_back(c.id);
                    }
                }
                for (int i = 0; i < kStyles; ++i) {
                    if (cfg->hasStyle[i]) {
                        WriteStyle(g_styles[i], cfg->styles[i]);
                    }
                    if (!cfg->styleNames[i].empty()) {
                        g_styleNames[i] = cfg->styleNames[i];
                    }
                }
            }
            BuildLists();
            SetNotice("Config loaded.");
        });
    }

    void SaveAllNPCs()
    {
        OnMain([]() {
            nlohmann::json j = nlohmann::json::object();
            int            n = 0;
            for (int i = 0; i < static_cast<int>(g_slots.size()); ++i) {
                bool active = false;
                {
                    std::lock_guard lock(g_lock);
                    active = g_slots[i].Active() && !g_slots[i].real;  // NG 1.2: real NPCs are not saved to NPC files
                }
                if (active) {
                    Out(std::format("Saving NPC - {}", g_slots[i].name));
                    j["NPC" + std::to_string(n++)] = Files::NPCToJson(ToNPCData(i), true);
                }
            }
            if (Files::WriteJson(Files::NPCFile(), j)) {
                SetNotice(std::format("Saved {} followers to {}", n, Files::NPCFile().string()));
            } else {
                SetNotice("Couldn't save " + Files::NPCFile().string(), true);
            }
        });
    }

    void SaveEachNPC()
    {
        OnMain([]() {
            int n = 0, failed = 0;
            for (int i = 0; i < static_cast<int>(g_slots.size()); ++i) {
                std::string name;
                {
                    std::lock_guard lock(g_lock);
                    if (!g_slots[i].Active() || g_slots[i].real) {
                        continue;  // NG 1.2: real NPCs are not saved to NPC files
                    }
                    name = g_slots[i].name;
                }
                const auto file = Files::SafeFileName(name);
                if (file.empty()) {
                    ++failed;
                    continue;
                }
                nlohmann::json j = nlohmann::json::object();
                j["NPC"] = Files::NPCToJson(ToNPCData(i), false);
                if (Files::WriteJson(Files::NPCFolder() / (file + ".json"), j)) {
                    ++n;
                } else {
                    ++failed;
                }
            }
            BuildLists();
            SetNotice(std::format("Saved {} followers to {}{}", n, Files::NPCFolder().string(), failed ? std::format(" ({} failed)", failed) : ""), failed > 0);
        });
    }

    // The ConfigManager's loadNPCData: every current follower is dismissed, then each "NPC<i>" goes to its
    // slotId. Slots that get loaded are not dismissed (their Disable could land after the load's Enable).
    void LoadAllNPCs()
    {
        OnMain([]() {
            auto j = Files::ReadJson(Files::NPCFile());
            if (!j) {
                SetNotice("Couldn't read " + Files::NPCFile().string() + " - it is missing or damaged", true);
                return;
            }
            std::vector<std::pair<int, Files::NPCData>> data;
            for (auto& [key, value] : j->items()) {
                auto n = Files::NPCFromJson(value);
                if (!n) {
                    continue;
                }
                int slot = n->slotId;
                if (slot < 0 || slot >= g_lfCount) {
                    slot = SlotOfActor(Lookup<RE::Actor>(n->actor));  // no slot id: the slot of the saved actor
                }
                if (slot >= 0 && slot < g_lfCount && std::none_of(data.begin(), data.end(), [&](const auto& p) { return p.first == slot; })) {
                    data.emplace_back(slot, std::move(*n));
                }
            }
            for (int i = 0; i < g_lfCount; ++i) {
                bool active = false;
                {
                    std::lock_guard lock(g_lock);
                    active = g_slots[i].Active();
                }
                if (active && std::none_of(data.begin(), data.end(), [&](const auto& p) { return p.first == i; })) {
                    Dismiss(i);
                }
            }
            for (auto& [slot, n] : data) {
                ApplyNPCData(slot, n);
            }
            BuildLists();
            SetNotice(std::format("Loaded {} followers.", data.size()));
        });
    }

    // The MCM's loadSingleNPC: apply LazyFollowersNPCs/<file> to the selected slot, then summon. NG: the slot
    // takes the file's sex (the MCM refused a male / female mismatch).
    void LoadNPCPreset(int a_slot, std::string a_file)
    {
        OnMain([a_slot, file = std::move(a_file)]() {
            if (IsReal(a_slot)) {
                SetNotice("NPC presets only work on Lazy Followers' own followers, not on game NPCs.", true);
                return;
            }
            auto j = Files::ReadJson(Files::NPCFolder() / file);
            auto obj = j ? Files::Find(*j, "NPC") : nullptr;
            auto n = obj ? Files::NPCFromJson(*obj) : std::nullopt;
            if (!n) {
                SetNotice("Couldn't read " + file, true);
                return;
            }
            ApplyNPCData(a_slot, *n);
            SummonTo(ActorOf(a_slot), RE::PlayerCharacter::GetSingleton());
            BuildLists();
            SetNotice("Loaded " + file);
        });
    }

    // ==================================================================
    // Nearby Actors (Settings page) - Actor Control's scan: the player, then loaded actors in the radius
    // ==================================================================

    void ScanNearby()
    {
        if (!g_inGame.load() || g_scanning.exchange(true)) {
            return;
        }
        OnMain([]() {
            std::vector<NearbyActor> found;
            auto                     player = RE::PlayerCharacter::GetSingleton();
            auto                     lists = RE::ProcessLists::GetSingleton();
            if (player && lists) {
                constexpr float kUnitsPerMeter = 70.0f;  // same as Actor Control
                const float     radius = ScanRadius() * kUnitsPerMeter;
                const auto      origin = player->GetPosition();
                found.push_back({ player->GetFormID(), DisplayName(player), 0.0f });  // the player always first
                std::vector<NearbyActor> others;
                for (auto& handle : lists->highActorHandles) {
                    auto actor = handle.get();
                    if (!actor || actor.get() == player || actor->IsDead() || actor->IsDisabled()) {
                        continue;
                    }
                    const float d = origin.GetDistance(actor->GetPosition());
                    if (d <= radius) {
                        others.push_back({ actor->GetFormID(), DisplayName(actor.get()), d / kUnitsPerMeter });
                    }
                }
                std::sort(others.begin(), others.end(), [](const NearbyActor& a, const NearbyActor& b) { return a.meters < b.meters; });
                found.insert(found.end(), others.begin(), others.end());
            }
            {
                std::lock_guard lock(g_nearbyLock);
                g_nearby = std::move(found);
            }
            g_scanning = false;
        });
    }

    bool Scanning() { return g_scanning.load(); }

    std::vector<NearbyActor> Nearby()
    {
        std::lock_guard lock(g_nearbyLock);
        return g_nearby;
    }

    // The Nearby Actors pick sources right now (the hotkey can't wait for a snapshot): console selection, last
    // actor under the crosshair. Main thread (UI task).
    PickNow PickRefs() { return { IdOf(ConsoleActor()), IdOf(CrosshairActor()), ConsoleHasSelection() }; }

    void AddNearby(RE::FormID a_ref)
    {
        OnMain([a_ref]() {
            auto actor = Lookup<RE::Actor>(a_ref);
            auto player = RE::PlayerCharacter::GetSingleton();
            if (!actor || !player) {
                return;
            }
            std::lock_guard lock(g_nearbyLock);
            if (std::none_of(g_nearby.begin(), g_nearby.end(), [&](const NearbyActor& n) { return n.id == a_ref; })) {
                g_nearby.push_back({ a_ref, DisplayName(actor), player->GetPosition().GetDistance(actor->GetPosition()) / 70.0f });
            }
        });
    }

    // ==================================================================
    // Save Actor Preset
    // ==================================================================

    void SavePreset(RE::FormID a_ref, std::string a_name, bool a_notify)
    {
        OnMain([a_ref, name = std::move(a_name), a_notify]() {
            RE::Actor* actor = Lookup<RE::Actor>(a_ref);
            // everything RaceMenu's console command forgot to check, plus a loaded head
            if (!actor) {
                SetNotice("No target actor - tick one in Nearby Actors.", true);
                return;
            }
            if (actor->IsDeleted() || !actor->GetActorBase()) {
                SetNotice("That target isn't a character.", true);
                return;
            }
            if (!actor->Is3DLoaded() || !actor->GetFaceNode()) {
                SetNotice(DisplayName(actor) + " is too far away - go closer and try again.", true);
                return;
            }
            const auto file = Files::SafeFileName(name);
            if (file.empty()) {
                SetNotice("Type a preset name first.", true);
                return;
            }
            if (!Papyrus::HasFunction("CharGen", "SaveCharacterPreset")) {
                SetNotice("RaceMenu isn't installed or isn't working.", true);
                return;
            }
            // CharGen.SaveCharacterPreset writes Data/SKSE/Plugins/CharGen/Presets/<name>.jslot; "../Exported/"
            // puts it where "skee preset-save" did and where Lazy Followers looks for presets.
            const auto path = Files::PresetFolder() / (file + ".jslot");
            std::error_code ec;
            std::filesystem::create_directories(Files::PresetFolder(), ec);
            const auto before = std::filesystem::exists(path, ec) ? std::filesystem::last_write_time(path, ec) : std::filesystem::file_time_type{};
            const std::string who = DisplayName(actor);
            const auto        handle = actor->GetHandle();
            // (200) a follower saved over its own preset: an edit of it is this look already and knows more (race, skin) - it stays
            bool ownPreset = false;
            if (const int slot = SlotOfActor(actor); slot >= 0) {
                std::lock_guard lock(g_lock);
                ownPreset = g_slots[slot].Active() && _stricmp(g_slots[slot].preset.c_str(), file.c_str()) == 0;
            }
            RE::TESRace*      race = actor->GetRace();  // (196, user) written into the preset: the file itself doesn't say it
            // NG 1.2 (user: the player's tint .dds was never written - "the tint texture is not loaded"; the
            // player's face tint is not a plain texture). For the player use RaceMenu's own player save,
            // CharGen.SaveCharacter = what "skee preset-save" does (REA): SKSE\Plugins\CharGen\Exported\<name>.jslot
            // + a queued SKSETaskExportTintMask -> Textures\CharGen\Exported\<name>.dds. Takes the bare name.
            if (actor->IsPlayerRef() && Papyrus::HasFunction("CharGen", "SaveCharacter")) {
                const auto dds = std::filesystem::path("Data/Textures/CharGen/Exported") / (file + ".dds");
                const auto ddsBefore = std::filesystem::exists(dds, ec) ? std::filesystem::last_write_time(dds, ec) : std::filesystem::file_time_type{};
                const bool okPlayer = Papyrus::CallStatic("CharGen", "SaveCharacter", [path, before, dds, ddsBefore, who, file, a_notify, race](const Papyrus::Variable&) {
                    // the tint is exported by a queued RaceMenu task: look a moment later
                    After(1.5f, [path, before, dds, ddsBefore, who, file, a_notify, race]() {
                        // main thread: our own tint export below uses the game's D3D context
                        OnMain([path, before, dds, ddsBefore, who, file, a_notify, race]() {
                            std::error_code e;
                            const bool jslot = std::filesystem::exists(path, e) && std::filesystem::last_write_time(path, e) != before;
                            bool       tint = std::filesystem::exists(dds, e) && std::filesystem::last_write_time(dds, e) != ddsBefore;
                            // NG (166, user: on 1.7.104 RaceMenu 0.5.0.0 writes the .jslot but no tint .dds -> the follower's
                            // face shows purple): RaceMenu wrote none -> we write the player's face tint ourselves
                            if (jslot) {
                                Files::RealErinParts(path);  // (201)
                                Files::StampPresetRace(path, race);  // (196)
                            }
                            std::string err;
                            bool        ours = false;
                            if (jslot && !tint) {
                                ours = Tint::ExportFaceTint(RE::PlayerCharacter::GetSingleton(), dds, err);
                                if (ours) {
                                    logger::info("RaceMenu wrote no tint .dds for {} - written by Lazy Followers NG instead", file);
                                } else {
                                    logger::warn("No face tint saved for {}: RaceMenu didn't write one and ours failed too ({})", file, err);
                                }
                            }
                            if (jslot) {
                                Files::ReplaceEditedLook(file);  // (200) after the tint: both files are copied
                            }
                            const auto text = !jslot ? std::format("RaceMenu didn't save {}.jslot - check RaceMenu's log (skee64.log or skee.log).", file) :
                                              tint   ? std::format("Saved {}'s preset as {}.jslot + {}.dds", who, file, file) :
                                              ours   ? std::format("Saved {}'s preset as {}.jslot + {}.dds (tint by Lazy Followers NG)", who, file, file) :
                                                       std::format("Saved {}'s preset as {}.jslot, but without face colours (no tint .dds): {}", who, file, err);
                            SetNotice(text, !jslot || (!tint && !ours));
                            if (a_notify) {
                                RE::SendHUDMessage::ShowHUDMessage(text.c_str());
                            }
                            BuildLists();
                        });
                    });
                }, RE::BSFixedString(file));
                SetNotice(okPlayer ? "Saving preset..." : "RaceMenu didn't respond - wait a moment and try again.", !okPlayer);
                return;
            }
            const bool ok = Papyrus::CallStatic("CharGen", "SaveCharacterPreset", [path, before, who, file, handle, race, ownPreset](const Papyrus::Variable&) {
                std::error_code e;
                const bool      written = std::filesystem::exists(path, e) && std::filesystem::last_write_time(path, e) != before;
                if (!written) {
                    SetNotice(std::format("RaceMenu didn't save {} - check RaceMenu's log (skee64.log or skee.log).", path.string()), true);
                    OnMain([]() { BuildLists(); });
                    return;
                }
                // then the face tint, like the console's Textures\CharGen\Exported\<name>.dds (main thread: D3D)
                OnMain([path, who, file, handle, race, ownPreset]() {
                    Files::RealErinParts(path);          // (201)
                    Files::StampPresetRace(path, race);  // (196)
                    auto        ref = handle.get();
                    auto        target = ref ? ref->As<RE::Actor>() : nullptr;
                    std::string err;
                    const auto  dds = std::filesystem::path("Data/Textures/CharGen/Exported") / (file + ".dds");
                    const bool  tint = target && Tint::ExportFaceTint(target, dds, err);
                    if (!ownPreset) {
                        Files::ReplaceEditedLook(file);  // (200) after the tint: both files are copied
                    }
                    if (tint) {
                        SetNotice(std::format("Saved {}'s preset as {}.jslot + {}.dds", who, file, file));
                    } else {
                        SetNotice(std::format("Saved {}'s preset as {}.jslot, but without face colours (no tint .dds): {}", who, file, target ? err : "actor gone"), !target || !err.empty());
                    }
                    BuildLists();
                });
            }, actor, RE::BSFixedString("../Exported/" + file));
            if (!ok) {
                SetNotice("RaceMenu didn't respond - wait a moment and try again.", true);
            } else {
                SetNotice("Saving preset...");
            }
        });
    }
}
