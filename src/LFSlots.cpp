// LFSlots - slot reset and moves (split from LF.cpp): ResetSlot, SummonTo, the drop-down lists (races,
// voices, spells, presets...) and the Snapshot the menu reads.

#include "LFInternal.h"

namespace LF::detail
{

    // The scripts' resetMyData: back to the esp's name / voice / race / style / class, no preset, no
    // spells, RaceMenu preset cleared. (The old script kept the preset race on the actor; we switch back.)
    // NG 1.2: a real NPC entry gets its own name, sex, race and look back (the entry is freed by Dismiss).
    // a_then (a slot only): more chain steps that run after the RaceMenu clean-up and the race change (StoreSlot:
    // move to storage + Disable) - one chain, so no head rebuild runs while the actor is being disabled.
    void ResetSlot(int a_slot, std::function<void(Papyrus::Chain&)> a_then)
    {
        auto actor = ActorOf(a_slot);
        RemoveSlotSpells(a_slot);
        RestoreStats(a_slot);
        RE::FormID defRace = 0;
        RE::FormID defSkin = 0;
        RE::FormID defOutfit = 0;
        const bool real = IsReal(a_slot);
        std::string hadErin;  // the Erin preset it had ("" = none)
        std::vector<std::pair<RE::FormID, std::int32_t>> gear;
        std::vector<RE::FormID>                          worn;
        {
            std::lock_guard lock(g_lock);
            auto&           s = g_slots[a_slot];
            hadErin = s.erinPreset;
            gear = std::move(s.ownGear);  // NG: a real NPC's own gear, given back (RestoreRealLook)
            worn = std::move(s.ownWorn);
            s.ownGear.clear();
            s.ownWorn.clear();
            s.name = s.defaultName;
            s.preset.clear();
            s.headMesh.clear();
            s.erinPreset.clear();
            s.race = s.defaultRace;
            s.voice = s.defaultVoice;
            s.style = s.defaultStyle;
            s.npcClass = s.defaultClass;
            s.female = s.defaultFemale;
            s.added = false;  // out of the Followers list
            s.keep = false;
            s.preSummon = false;
            s.home = false;
            s.rejoinKind = 0;  // a removed follower is not recruited again by a later summon
            s.dress.clear();
            defRace = s.defaultRace;
            defSkin = s.defaultSkin;
            defOutfit = s.defaultOutfit;
        }
        ApplyBase(a_slot);
        if (real) {
            RestoreRealBase(a_slot, true, false);  // skin + head data: RestoreRealLook, while its head is gone
        }
        if (actor && real) {
            if (MuManaged(actor)) {
                Out(std::format("{} - look left to Mu Dynamic NPC Replacer (not cleared)", DisplayName(actor)));
            } else {
                RestoreRealLook(actor, defRace, defSkin, defOutfit, hadErin, std::move(gear), std::move(worn));
            }
            return;
        }
        if (!actor) {
            return;
        }
        auto chain = Papyrus::Chain::Make();
        // NG crash fix (user crash log 2026-11-21 17-02-18: Override on Ciel right after her preset; MuErinRace.dll
        // SkinManager::setSkinOnHeadPartMeshes -> TESNPC::GetCurrentHeadPartByType read an empty head part of
        // NordFemale01 while ClearPreset / SetRace rebuilt her head - the gear moving off her had just queued Erin's
        // skin update): a slot going to storage (a_then = StoreSlot, it ends disabled anyway) is hidden FIRST, like
        // the real NPC give-back (RestoreRealLook), so no head of it is rebuilt or skinned during the reset.
        if (a_then && actor->Is3DLoaded() && !actor->IsDisabled()) {
            chain->Then([actor](Papyrus::Done d) { return Papyrus::CallMethod(actor, "ObjectReference", "Disable", d, false); });
            chain->Then(WaitStep(kSettle));
        }
        if (MuManaged(actor)) {
            Out(std::format("{} - look left to Mu Dynamic NPC Replacer (not cleared)", DisplayName(actor)));
        } else {
            if (auto npc = actor->GetActorBase()) {
                chain->Then([npc](Papyrus::Done d) { return Papyrus::CallStatic("CharGen", "ClearPreset", d, npc); });
            }
            AddRaceMenuCleanup(*chain, actor);
            if (auto r = Lookup<RE::TESRace>(defRace)) {
                // the head rebuild of the SetRace settles before anything else (Disable) touches the actor
                auto raceSet = std::make_shared<bool>(false);
                chain->Then([actor, r, raceSet](Papyrus::Done d) {
                    *raceSet = actor->GetRace() != r && Papyrus::CallMethod(actor, "Actor", "SetRace", d, r);
                    return *raceSet;
                });
                chain->Then([raceSet](Papyrus::Done d) { return *raceSet && WaitStep(kSettle)(d); });
            }
            if (!hadErin.empty() && g_erin) {
                chain->ThenDo([actor, hadErin]() { OnMain([actor, hadErin]() { ResetErin(actor, hadErin); }); });  // NG: its Erin preset off too
            }
        }
        if (a_then) {
            a_then(*chain);
        }
        chain->Run();
    }

    // The scripts' summonMe: enable if needed (a loaded one is disabled for the move), then move to a_target - here 120 units in front of it
    // (the script used no offset = on top of the player). The log line says where it ended up.
    // a_then (main thread, after the move) replaces the usual lite apply (Apply Settings: the full apply).
    void SummonTo(RE::Actor* a_actor, RE::TESObjectREFR* a_target, std::function<void()> a_then)
    {
        if (!a_actor || !a_target) {
            return;
        }
        const int    slotOf = SlotOfActor(a_actor);
        bool         active = false;
        std::uint8_t rejoinKind = 0;
        RE::FormID   rejoinQuest = 0;
        std::string  rejoinScript, rejoinAlias;
        if (slotOf >= 0) {
            std::lock_guard lock(g_lock);
            auto&           s = g_slots[slotOf];
            s.home = false;  // (141b) a taken-over NPC sent home is back: Storage button again
            active = s.Active();
            rejoinKind = std::exchange(s.rejoinKind, std::uint8_t(0));
            rejoinQuest = std::exchange(s.rejoinQuest, 0);
            rejoinScript = std::exchange(s.rejoinScript, {});
            rejoinAlias = std::exchange(s.rejoinAlias, {});
        }
        if (active) {
            HideNffImport(slotOf);  // (184) before it is a teammate again: NFF would offer Import
        }
        const auto  freeSpot = FreeSpot(a_actor, a_target);  // (145j) not on top of another actor
        const float dx = std::get<0>(freeSpot);
        const float dy = std::get<1>(freeSpot);
        const int   spot = std::get<2>(freeSpot);
        auto            chain = Papyrus::Chain::Make();
        // (145, user picked "A"; logs 2026-11-22..25: clothes only came off when a follower Storage had dismissed -
        // teammate off - got a new 3D; the re-dress that followed knocked CBPC's "HDT Belly" out of place) a summoned
        // follower is your teammate again BEFORE it is moved / enabled, so its new 3D keeps its clothes. Recruiting
        // in its own mod (follow package, NFF / Sofia's quest) stays with that mod's dialogue.
        if (active && !a_actor->IsPlayerTeammate()) {
            chain->Then([a_actor](Papyrus::Done d) { return Papyrus::CallMethod(a_actor, "Actor", "SetPlayerTeammate", d, true, true); });
            chain->ThenDo([name = DisplayName(a_actor)]() { Out(std::format("{} - player teammate again (summon)", name)); });
        }
        if (a_actor->IsDisabled()) {
            chain->ThenDo([a_actor]() { OnMain([a_actor]() { Out(std::format("{} - summon: before its Enable: {}", DisplayName(a_actor), WornLog(a_actor))); }); });  // diagnostics (149)
            chain->Then([a_actor](Papyrus::Done d) { return Papyrus::CallMethod(a_actor, "ObjectReference", "Enable", d, false); });
            chain->ThenDo([a_actor]() { OnMain([a_actor]() { Out(std::format("{} - summon: after its Enable: {}", DisplayName(a_actor), WornLog(a_actor))); }); });
        }
        // NG fix (user picture 2026-11-21: the follower's belly sometimes stuck out after a summon; Disable + Enable
        // fixed it): a MoveTo of an actor whose 3D is loaded drags its body physics (CBPC / SMP bones) along the
        // jump. Such an actor is disabled for the move and enabled at its new place - fresh 3D, fresh physics.
        // Not loaded (e.g. fresh from storage): moved as before.
        const bool blink = !a_actor->IsDisabled() && a_actor->Is3DLoaded();
        // (142) what it wears now, unless Storage already remembered it (it may be bare by now) - put back on arrival.
        // NG fix (148b, user: a follower undressed, then summoned, got her old clothes back): a player teammate keeps
        // its clothes (145), so what it wears now IS right - it replaces the list of the last preset pass (made before
        // you undressed it). A non-teammate (dismissed by Storage, maybe stripped by the game) keeps the remembered list.
        if (blink) {
            RememberWorn(slotOf, a_actor, a_actor->IsPlayerTeammate());
            chain->Then([a_actor](Papyrus::Done d) { return Papyrus::CallMethod(a_actor, "ObjectReference", "Disable", d, false); });
        }
        chain->Then([a_actor, a_target, dx, dy](Papyrus::Done d) {
            return Papyrus::CallMethod(a_actor, "ObjectReference", "MoveTo", d, a_target, dx, dy, 0.0f, true);
        });
        if (blink) {
            chain->Then([a_actor](Papyrus::Done d) { return Papyrus::CallMethod(a_actor, "ObjectReference", "Enable", d, false); });
        }
        // (183, user 2026-12-18: "revert 'Summon now also recruits the follower in NFF'") a slot follower is no longer
        // recruited in NFF by Summon (1.5.6 / 165 did): it stays a plain teammate, and NFF takes it when you pick
        // "Follow me" or NFF's Import. Only a taken-over NPC that Storage dismissed from NFF is recruited there again
        // (rejoin kind 1 below).
        bool nffRecruit = false;
        // NG (user: Vicky kept following after Storage): Storage dismissed a taken-over NPC in its follower system
        // (NFF / its own mod / Skyrim's DialogueFollower) - recruited there again, so it follows you, not only stands here
        if (auto quest = rejoinKind ? Lookup<RE::TESQuest>(rejoinQuest) : nullptr) {
            const auto name = DisplayName(a_actor);
            RE::Actor* holder = nullptr;  // kind 2: SetFollower takes the alias over - not from another follower
            if (rejoinKind == 2 && !rejoinAlias.empty()) {
                auto vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
                auto policy = vm ? vm->GetObjectHandlePolicy() : nullptr;
                const auto handle = policy ? policy->GetHandleForObject(quest->GetFormType(), quest) : 0;
                RE::BSTSmartPointer<RE::BSScript::Object> obj;
                if (policy && handle != policy->EmptyHandle() && vm->FindBoundObject(handle, rejoinScript.c_str(), obj) && obj) {
                    if (auto var = obj->GetProperty(rejoinAlias.c_str()); var && var->IsObject()) {
                        auto alias = var->Unpack<RE::BGSRefAlias*>();
                        holder = alias ? alias->GetActorReference() : nullptr;
                    }
                }
            }
            if (holder && holder != a_actor && !holder->IsDead()) {
                Out(std::format("{} - not recruited again: {}'s follower alias is held by {} now", name, rejoinScript, DisplayName(holder)));
                SetNotice(std::format("{} is here, but {} took the follower place meanwhile - talk to {} to recruit again.", name, DisplayName(holder), name));
            } else if (rejoinKind == 1) {
                Out(std::format("{} - to be recruited in NFF again ({}.RecruitFollower)", name, rejoinScript));
                nffRecruit = true;  // after the move, spaced like every NFF recruit (NffRecruit)
            } else {
                Out(std::format("{} - recruited again ({}.SetFollower)", name, rejoinScript));
                chain->Then([quest, a_actor, rejoinScript](Papyrus::Done d) {
                    return Papyrus::CallMethod(quest, rejoinScript, "SetFollower", d, static_cast<RE::TESObjectREFR*>(a_actor));
                });
            }
        }
        chain->ThenDo([a_actor, a_target, a_then, spot, nffRecruit]() {
            OnMain([a_actor, a_target, a_then, spot, nffRecruit]() {
                if (nffRecruit) {
                    NffRecruit(a_actor);
                }
                Out(std::format("Summoned {}: {:.0f} units from {} ({} degrees from straight ahead), disabled {}, {}", DisplayName(a_actor),
                    a_actor->GetPosition().GetDistance(a_target->GetPosition()), DisplayName(a_target), spot, a_actor->IsDisabled(), GearLog(a_actor)));
                TrackBones(a_actor->GetHandle(), DisplayName(a_actor));  // diagnostics (145h)
                After(5.0f, [a_actor]() {  // diagnostics (user: gear off after storage)
                    OnMain([a_actor]() {
                        Out(std::format("{} - 5 s after the summon: {}", DisplayName(a_actor), GearLog(a_actor)));
                        MorphLog(a_actor, DisplayName(a_actor) + " - 5 s after the summon");  // diagnostics (144b)
                    });
                });
                if (a_then) {
                    a_then();
                    return;
                }
                // the script's OnLoad after Enable / MoveTo: lite preset apply (face textures, overlays)
                if (const int slot = SlotOfActor(a_actor); slot >= 0) {
                    ScheduleUpdate(slot, false, true);
                }
            });
        });
        chain->Run();
    }

    // The worn armor (every biped slot) and equipped weapons / shield of a_actor, without duplicates
    // (the scripts' getMyGear).
    std::vector<RE::TESBoundObject*> WornGear(RE::Actor* a_actor)
    {
        std::vector<RE::TESBoundObject*> out;
        auto add = [&](RE::TESForm* f) {
            auto b = f ? f->As<RE::TESBoundObject>() : nullptr;
            if (b && std::find(out.begin(), out.end(), b) == out.end()) {
                out.push_back(b);
            }
        };
        for (std::uint32_t bit = 0; bit < 32; ++bit) {
            add(a_actor->GetWornArmor(static_cast<RE::BGSBipedObjectForm::BipedObjectSlot>(1u << bit)));
        }
        add(a_actor->GetEquippedObject(true));
        add(a_actor->GetEquippedObject(false));
        return out;
    }

    // ---- lists ----

    void AddChoice(std::vector<Choice>& a_list, RE::FormID a_id, std::string a_name, int a_group)
    {
        if (!a_id || std::any_of(a_list.begin(), a_list.end(), [&](const Choice& c) { return c.id == a_id; })) {
            return;
        }
        a_list.push_back({ a_id, std::move(a_name), a_group });
    }

    // A spell's folder on the Spells page (index into kSpellSchools): the school (skill) of its costliest
    // effect, "Other" for anything else.
    int SpellSchool(RE::SpellItem* a_spell)
    {
        auto eff = a_spell->GetCostliestEffectItem();
        auto mgef = eff ? eff->baseEffect : nullptr;
        switch (mgef ? mgef->GetMagickSkill() : RE::ActorValue::kNone) {
        case RE::ActorValue::kAlteration:
            return 0;
        case RE::ActorValue::kConjuration:
            return 1;
        case RE::ActorValue::kDestruction:
            return 2;
        case RE::ActorValue::kIllusion:
            return 3;
        case RE::ActorValue::kRestoration:
            return 4;
        default:
            return static_cast<int>(kSpellSchools.size()) - 1;
        }
    }

    // A voice type's display name: editor ID (po3 Tweaks) or the form ID.
    std::string VoiceName(const RE::BGSVoiceType* a_v)
    {
        const char* ed = a_v->GetFormEditorID();
        return ed && *ed ? ed : std::format("VoiceType {:08X}", a_v->GetFormID());
    }

    // A race's plain name (full name, else editor ID, else form ID).
    std::string RaceName(const RE::TESRace* a_r)
    {
        std::string name = a_r->GetFullName();
        if (name.empty()) {
            const char* ed = a_r->GetFormEditorID();
            name = ed && *ed ? ed : std::format("Race {:08X}", a_r->GetFormID());
        }
        return name;
    }

    // True for Skyrim.esm, Update.esm and the three DLC (their races get no plugin tag).
    bool BaseGameRaceFile(const RE::TESFile* a_file)
    {
        static constexpr std::string_view kBase[] = { "Skyrim.esm", "Update.esm", "Dawnguard.esm", "HearthFires.esm", "Dragonborn.esm" };
        return !a_file || std::any_of(std::begin(kBase), std::end(kBase), [&](std::string_view b) { return _stricmp(a_file->fileName, b.data()) == 0; });
    }

    // A race's display name: its name, plus " [plugin]" for a race from a mod (NG (user): custom races show their file).
    std::string RaceLabel(const RE::TESRace* a_r)
    {
        auto name = RaceName(a_r);
        if (auto file = a_r->GetFile(0); !BaseGameRaceFile(file)) {
            name = std::format("{} [{}]", name, file->GetFilename());
        }
        return name;
    }

    // NG (user): a voice's display name, plus " [plugin]" only for a voice from a mod (base game: no tag).
    std::string VoiceLabel(const RE::BGSVoiceType* a_v, std::string a_name)
    {
        if (auto file = a_v ? a_v->GetFile(0) : nullptr; a_v && Voice::IsModded(a_v)) {
            a_name = std::format("{} [{}]", a_name, file ? file->GetFilename() : "?"sv);
        }
        return a_name;
    }

    // Builds the drop-down lists (main thread).
    void BuildLists()
    {
        auto l = std::make_shared<Lists>();
        auto dh = RE::TESDataHandler::GetSingleton();

        // races: every playable race of the load order + races met; vampire races are not playable but
        // the old list had them (NordV...), so races already used by followers or met are added too
        std::vector<RE::TESRace*> races;
        if (dh) {
            for (auto r : dh->GetFormArray<RE::TESRace>()) {
                if (r && r->data.flags.all(RE::RACE_DATA::Flag::kPlayable)) {
                    races.push_back(r);
                }
            }
        }
        auto vanilla = dh ? dh->LookupForm<RE::BGSListForm>(kRacesList, kPlugin) : nullptr;  // _LazyFollowersRaces
        for (auto f : ListForms(vanilla)) {
            if (auto r = f ? f->As<RE::TESRace>() : nullptr) {
                races.push_back(r);
            }
        }
        {
            std::lock_guard lock(g_lock);
            for (auto id : g_extraRaces) {
                if (auto r = Lookup<RE::TESRace>(id)) {
                    races.push_back(r);
                }
            }
            for (auto& s : g_slots) {
                if (auto r = Lookup<RE::TESRace>(s.race)) {
                    races.push_back(r);
                }
            }
        }
        if (auto p = RE::PlayerCharacter::GetSingleton(); p && p->GetRace()) {
            races.push_back(p->GetRace());
        }
        std::unordered_set<RE::TESRace*> seen;
        std::unordered_map<std::string, int> nameCount;
        std::vector<RE::TESRace*> unique;
        for (auto r : races) {
            if (seen.insert(r).second) {
                unique.push_back(r);
                ++nameCount[RaceName(r)];
            }
        }
        for (auto r : unique) {
            auto label = RaceLabel(r);
            if (const auto name = RaceName(r); nameCount[name] > 1) {
                const bool vampire = r->HasKeywordString("Vampire");
                auto       file = r->GetFile(0);
                label = std::format("{}{}", name, vampire ? " (Vampire)" : "");
                if (!BaseGameRaceFile(file)) {  // (133, user) [plugin] only for a race from a mod
                    label = std::format("{} [{}]", label, file ? file->GetFilename() : "?"sv);
                }
            }
            l->races.push_back({ r->GetFormID(), std::move(label) });
        }
        std::sort(l->races.begin(), l->races.end(), [](const Choice& a, const Choice& b) { return a.name < b.name; });

        // NG (user, 135): Female / Male Voice = only Lazy Followers' own lists (the MCM's voices and names). Every other
        // voice - met NPCs' voices, config voices, a follower's current voice, additions other mods / older versions
        // made to these FLSTs in the save - is under Other Voice ([plugin] for mods). They used to drop into Female /
        // Male "sometimes" (whenever met / used) and leave Other Voice.
        auto fv = ListForms(g_femaleVoicesList);
        for (std::size_t i = 0; i < fv.size() && i < kFemaleVoiceNames.size(); ++i) {
            if (fv[i]) {
                AddChoice(l->femaleVoices, fv[i]->GetFormID(), kFemaleVoiceNames[i]);
            }
        }
        auto mv = ListForms(g_maleVoicesList);
        for (std::size_t i = 0; i < mv.size() && i < kMaleVoiceNames.size(); ++i) {
            if (mv[i]) {
                AddChoice(l->maleVoices, mv[i]->GetFormID(), kMaleVoiceNames[i]);
            }
        }
        // NG: Other Voice = every other voice type of the load order (modded / unlisted voices), sorted
        if (dh) {
            std::unordered_set<RE::FormID> listed;
            for (auto* list : { &l->femaleVoices, &l->maleVoices }) {
                for (auto& c : *list) {
                    listed.insert(c.id);
                }
            }
            for (auto v : dh->GetFormArray<RE::BGSVoiceType>()) {
                if (v && !listed.contains(v->GetFormID())) {
                    AddChoice(l->otherVoices, v->GetFormID(), VoiceLabel(v, VoiceName(v)));  // (133) [plugin] only for mods
                }
            }
            std::sort(l->otherVoices.begin(), l->otherVoices.end(), [](const Choice& a, const Choice& b) { return a.name < b.name; });
            // NG (user): the Override box only for a modded follower's voice - a modded voice (not a base-game
            // file) that a unique NPC of another plugin uses (what FindVoiceOwner looks for on Apply). NG (user):
            // also a base-game voice of one unique NPC (Serana's, Voice::IsFollowerVoice)
            for (auto npc : dh->GetFormArray<RE::TESNPC>()) {
                auto v = npc ? npc->voiceType : nullptr;
                auto file = npc ? npc->GetFile(0) : nullptr;
                if (v && npc->IsUnique() && !(file && file->GetFilename() == kPlugin) && !l->ownedVoices.contains(v->GetFormID()) && Voice::IsFollowerVoice(v)) {
                    l->ownedVoices.insert(v->GetFormID());
                    if (!PluginFollowerScript(file).empty()) {
                        l->ownSystemVoices.insert(v->GetFormID());  // (136) its NPC's mod has its own follower system
                    }
                }
            }
            // NG (user): also voices a unique NPC has in its plugin file but not in the game (another mod changed it,
            // e.g. Severa) - Voice's background plugin scan, the same file data Apply uses to find the NPC
            for (auto id : Voice::FileOwnedVoices()) {
                l->ownedVoices.insert(id);
            }
            // NG fix (user: "Why does JJSofiaVoiceType go to the Female tab?" - a nearby Sofia / a follower using it
            // put it in Female Voice, so Other Voice no longer had it): a modded follower's voice is only listed in
            // Other Voice (the LazyFollowers.esp lists never hold one)
            const auto espF = ListForms(g_femaleVoicesList);
            const auto espM = ListForms(g_maleVoicesList);
            bool moved = false;
            for (auto* list : { &l->femaleVoices, &l->maleVoices }) {
                const auto& espList = list == &l->femaleVoices ? espF : espM;
                for (auto it = list->begin(); it != list->end();) {
                    auto v = Lookup<RE::BGSVoiceType>(it->id);
                    const bool inEsp = v && std::find(espList.begin(), espList.end(), v) != espList.end();
                    if (v && !inEsp && l->ownedVoices.contains(it->id)) {
                        AddChoice(l->otherVoices, v->GetFormID(), VoiceLabel(v, VoiceName(v)));  // (133) [plugin] only for mods
                        it = list->erase(it);
                        moved = true;
                    } else {
                        ++it;
                    }
                }
            }
            if (moved) {
                std::sort(l->otherVoices.begin(), l->otherVoices.end(), [](const Choice& a, const Choice& b) { return a.name < b.name; });
            }
        }

        auto cl = ListForms(g_classesList);
        for (std::size_t i = 0; i < cl.size(); ++i) {
            if (cl[i]) {
                AddChoice(l->classes, cl[i]->GetFormID(), i < kClassNames.size() ? kClassNames[i] : std::string(cl[i]->GetName()));
            }
        }

        // spells: the esp list, + every playable spell of the load order after "Load all spells"
        auto spellLabel = [](RE::SpellItem* sp) {
            std::string n = sp->GetFullName();
            if (auto slot = sp->GetEquipSlot()) {
                switch (slot->GetFormID()) {
                case 0x13F44:
                    n += "(-)";  // either hand
                    break;
                case 0x13F42:
                    n += "(R)";
                    break;
                case 0x13F43:
                    n += "(L)";
                    break;
                default:
                    break;
                }
            }
            return n;
        };
        for (auto f : ListForms(g_spellsList)) {
            if (auto sp = f ? f->As<RE::SpellItem>() : nullptr) {
                AddChoice(l->spells, sp->GetFormID(), spellLabel(sp), SpellSchool(sp));
            }
        }
        if (g_allSpells && dh) {
            std::vector<Choice> extra;
            for (auto sp : dh->GetFormArray<RE::SpellItem>()) {
                if (sp && sp->GetSpellType() == RE::MagicSystem::SpellType::kSpell && sp->GetFullName()[0] != '\0' && sp->GetPlayable()) {
                    extra.push_back({ sp->GetFormID(), spellLabel(sp), SpellSchool(sp) });
                }
            }
            std::sort(extra.begin(), extra.end(), [](const Choice& a, const Choice& b) { return a.name < b.name; });
            for (auto& c : extra) {
                AddChoice(l->spells, c.id, c.name, c.group);
            }
        }

        l->presets = Files::ListPresets();
        if (g_erin) {
            l->erinPresets = Files::ListErinPresets();  // NG (user): Erin Preset row (only with the Erin race)
            l->erinBlocked = ErinPresetBlocked();
            // NG (user): ... shown only while an Erin race is picked - the races of ErinRace.esm (or named ErinRace...)
            if (dh) {  // the data handler from the top of BuildLists
                for (auto r : dh->GetFormArray<RE::TESRace>()) {
                    if (!r) {
                        continue;
                    }
                    const auto file = r->GetFile(0);
                    const char* ed = r->GetFormEditorID();
                    if ((file && _stricmp(file->fileName, "ErinRace.esm") == 0) || (ed && _strnicmp(ed, "ErinRace", 8) == 0)) {
                        l->erinRaces.insert(r->GetFormID());
                    }
                }
            }
        }
        // NG (user): each preset's race (picked by itself in Appearance, shown first in Race); a race not listed yet
        // (not playable, not met) is added to the Race list
        bool racesAdded = false;
        for (const auto& p : l->presets) {
            if (const auto id = Files::PresetRace(p)) {
                l->presetRaces.emplace(p, id);
                if (std::none_of(l->races.begin(), l->races.end(), [&](const Choice& c) { return c.id == id; })) {
                    if (auto r = Lookup<RE::TESRace>(id)) {
                        l->races.push_back({ id, RaceLabel(r) });
                        racesAdded = true;
                    }
                }
            }
        }
        if (racesAdded) {
            std::sort(l->races.begin(), l->races.end(), [](const Choice& a, const Choice& b) { return a.name < b.name; });
        }
        l->hiddenPresets = Files::ListHiddenPresets();
        l->npcPresets = Files::ListNPCPresets();

        std::lock_guard lock(g_lock);
        g_lists = std::move(l);
    }

    std::shared_ptr<const Lists> CurrentLists()
    {
        std::lock_guard lock(g_lock);
        return g_lists;
    }

    // The MCM's getCustomRace / getCustomVoiceParser: remember the race and voice of an NPC we met.
    void Meet(RE::Actor* a_actor)
    {
        if (!a_actor) {
            return;
        }
        std::lock_guard lock(g_lock);
        if (auto r = a_actor->GetRace(); r && !r->data.flags.all(RE::RACE_DATA::Flag::kPlayable)) {
            if (std::find(g_extraRaces.begin(), g_extraRaces.end(), r->GetFormID()) == g_extraRaces.end()) {
                g_extraRaces.push_back(r->GetFormID());
                Out(std::format("Added custom race {}", RaceLabel(r)));
            }
        }
        auto npc = a_actor->GetActorBase();
        auto v = npc ? npc->voiceType : nullptr;
        // Fix (user GIF): sorted by the voice's own Female flag, not the NPC's sex (Lazy Followers' slots
        // change sex, so a male voice landed in Female Voice); children's voices and our own followers'
        // voices are not added (they stay in Other Voice)
        if (v && !a_actor->IsChild() && SlotOfActor(a_actor) < 0 && !Voice::IsModded(v)) {  // (132) modded: Other Voice
            const bool female = v->data.flags.all(RE::VOICE_TYPE_DATA::Flag::kFemale);
            auto&      list = female ? g_extraFemaleVoices : g_extraMaleVoices;
            auto       esp = ListForms(female ? g_femaleVoicesList : g_maleVoicesList);
            const bool inEsp = std::find(esp.begin(), esp.end(), v) != esp.end();
            if (!inEsp && std::none_of(list.begin(), list.end(), [&](const Choice& c) { return c.id == v->GetFormID(); })) {
                list.push_back({ v->GetFormID(), VoiceName(v) });
                Out(std::format("Added custom voice {} from {}", VoiceName(v), DisplayName(a_actor)));
            }
        }
    }

    // ---- snapshot ----

    // The Followers page's Distance / Location (NG 1.1, user): distance only when the follower is in your
    // interior cell or your worldspace; location = "<worldspace>, <location>" (e.g. "Skyrim, Whiterun"),
    // inside: the location, else the cell's name.
    void FillWhere(RE::Actor* a_actor, Snapshot& a_snap)
    {
        auto player = RE::PlayerCharacter::GetSingleton();
        auto cell = a_actor->GetParentCell();
        auto pcell = player ? player->GetParentCell() : nullptr;
        if (cell && pcell) {
            const bool same = cell->IsInteriorCell() ? cell == pcell : (!pcell->IsInteriorCell() && a_actor->GetWorldspace() == player->GetWorldspace());
            if (same) {
                a_snap.selDistance = player->GetPosition().GetDistance(a_actor->GetPosition()) / 70.0f;  // units per metre (Nearby Actors)
            }
        }
        std::vector<std::string> parts;
        auto add = [&](const char* a_name) {
            if (a_name && *a_name && std::find(parts.begin(), parts.end(), a_name) == parts.end()) {
                parts.emplace_back(a_name);
            }
        };
        if (auto ws = a_actor->GetWorldspace(); ws && cell && !cell->IsInteriorCell()) {
            add(ws->GetFullName());
        }
        if (auto loc = a_actor->GetCurrentLocation()) {
            add(loc->GetFullName());
        }
        if (parts.empty() && cell) {
            add(cell->GetFullName());
        }
        for (std::size_t i = 0; i < parts.size(); ++i) {
            a_snap.selLocation += (i ? ", " : "") + parts[i];
        }
    }

    void BuildSnapshot()
    {
        Snapshot s;
        s.valid = g_formsFound && g_inGame.load();
        static bool raceMenu = false;  // NG perf: looked up until found, then kept
        if (!raceMenu) {
            raceMenu = Papyrus::HasFunction("CharGen", "SaveCharacterPreset");
        }
        s.raceMenu = raceMenu;
        s.fgt = g_fgtQuest != nullptr;
        s.consoleRef = IdOf(ConsoleActor());
        s.consoleBusy = ConsoleHasSelection();
        s.crosshairRef = IdOf(CrosshairActor());
        {
            std::lock_guard lock(g_lock);
            s.slots = g_slots;
            s.styleNames = g_styleNames;
            s.lists = g_lists;
        }
        for (int i = 0; i < static_cast<int>(s.slots.size()); ++i) {
            if (s.slots[i].real && s.slots[i].ref) {
                s.slots[i].moddedVoice = Voice::IsFollowerVoice(Lookup<RE::BGSVoiceType>(s.slots[i].defaultVoice));
            }
        }
        s.live.resize(g_actors.size());
        for (std::size_t i = 0; i < g_actors.size(); ++i) {
            if (auto a = ActorOf(static_cast<int>(i))) {
                s.live[i].enabled = !a->IsDisabled();
                s.live[i].loaded = a->Is3DLoaded();
                s.live[i].following = Following(a);                }
        }
        if (auto a = ActorOf(g_snapSelected.load())) {
            FillWhere(a, s);
            auto av = a->AsActorValueOwner();
            for (int i = 0; i < kStatCount; ++i) {
                s.stats[i] = av->GetActorValue(kStats[i].second);
            }
            for (int i = 0; i < kSkillCount; ++i) {
                s.skills[i] = av->GetActorValue(kSkills[i].second);
            }
        }
        auto            shared = std::make_shared<const Snapshot>(std::move(s));
        std::lock_guard lock(g_snapLock);
        g_snap = std::move(shared);
    }
}
