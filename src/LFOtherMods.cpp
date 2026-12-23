// LFOtherMods - other follower systems (split from LF.cpp): a real NPC's own dismiss (its follower quest),
// Nether's Follower Framework, Wayfarer's follower manager, a real NPC's own look back, and the loop that
// keeps followers' references loaded.

#include "LFInternal.h"

namespace LF::detail
{

    std::vector<DismissCall> FindOwnDismiss(RE::Actor* a_actor)
    {
        std::vector<DismissCall> out;
        auto vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
        auto policy = vm ? vm->GetObjectHandlePolicy() : nullptr;
        auto extra = a_actor ? a_actor->extraList.GetByType<RE::ExtraAliasInstanceArray>() : nullptr;
        if (!policy || !extra) {
            return out;
        }
        std::vector<RE::TESQuest*> quests;
        {
            RE::BSReadLockGuard lock(extra->lock);
            for (auto inst : extra->aliases) {
                if (inst && inst->quest && std::find(quests.begin(), quests.end(), inst->quest) == quests.end()) {
                    quests.push_back(inst->quest);
                }
            }
        }
        for (auto quest : quests) {
            const auto handle = policy->GetHandleForObject(quest->GetFormType(), quest);
            if (handle == policy->EmptyHandle()) {
                continue;
            }
            RE::BSSpinLockGuard lock(vm->attachedScriptsLock);
            auto                it = vm->attachedScripts.find(handle);
            if (it == vm->attachedScripts.end()) {
                continue;
            }
            for (auto& script : it->second) {
                auto obj = script.get();
                // (127b, user: (127) did nothing - Sofia was no player teammate, so nothing was checked) only a
                // script whose ReferenceAlias property holds a_actor (its follower alias, Sofia: pFollowerAlias):
                // filling it = recruited in that mod, and DismissFollower acts on that alias
                bool        holds = false;
                std::string holdProp;
                for (auto type = obj ? obj->GetTypeInfo() : nullptr; type && !holds; type = type->GetParent()) {
                    auto props = type->GetPropertyIter();
                    for (std::uint32_t i = 0; props && i < type->GetNumProperties() && !holds; ++i) {
                        auto var = obj->GetProperty(props[i].name);
                        if (var && var->IsObject()) {  // (Unpack: a None object gives nullptr)
                            auto alias = var->Unpack<RE::BGSRefAlias*>();
                            holds = alias && alias->GetActorReference() == a_actor;
                            if (holds) {
                                holdProp = props[i].name.c_str();
                            }
                        }
                    }
                }
                if (!holds) {
                    continue;
                }
                for (auto type = obj ? obj->GetTypeInfo() : nullptr; type; type = type->GetParent()) {
                    auto funcs = type->GetMemberFuncIter();
                    bool found = false;
                    for (std::uint32_t i = 0; funcs && i < type->GetNumMemberFuncs(); ++i) {
                        auto f = funcs[i].func.get();
                        if (!f || f->GetName() != "DismissFollower") {
                            continue;
                        }
                        const auto n = f->GetParamCount();
                        bool       ints = true;
                        for (std::uint32_t p = 0; p < n; ++p) {
                            RE::BSFixedString        pname;
                            RE::BSScript::TypeInfo   ptype;
                            f->GetParam(p, pname, ptype);
                            ints = ints && ptype.GetRawType() == RE::BSScript::TypeInfo::RawType::kInt;
                        }
                        if (n == 0 || (n == 2 && ints)) {
                            out.push_back({ quest, obj->GetTypeInfo()->GetName(), n, holdProp });
                        } else {
                            logger::info("{} - {}.DismissFollower has {} parameters - not called", DisplayName(a_actor), obj->GetTypeInfo()->GetName(), n);
                        }
                        found = true;
                        break;
                    }
                    if (found) {
                        break;
                    }
                }
            }
        }
        return out;
    }

    std::string OwnFollowerSystem(RE::Actor* a_actor)
    {
        auto npc = a_actor ? a_actor->GetActorBase() : nullptr;
        auto file = npc ? npc->GetFile(0) : nullptr;
        if (!file) {
            return {};
        }
        for (std::string_view base : { "Skyrim.esm", "Update.esm", "Dawnguard.esm", "HearthFires.esm", "Dragonborn.esm" }) {
            if (_stricmp(std::string(file->GetFilename()).c_str(), std::string(base).c_str()) == 0) {
                return {};
            }
        }
        for (const auto& c : FindOwnDismiss(a_actor)) {
            if (c.quest->GetFile(0) == file) {
                return c.script;
            }
        }
        return PluginFollowerScript(file);
    }

    // (136) The follower-system script of a plugin's own quests ("" = none, base game files: none) - per plugin,
    // kept until the next load (g_pluginFollowerScripts, cleared in OnGameLoaded). Main thread.
    std::unordered_map<const RE::TESFile*, std::string> g_pluginFollowerScripts;

    std::string PluginFollowerScript(const RE::TESFile* a_file)
    {
        if (!a_file) {
            return {};
        }
        for (std::string_view base : { "Skyrim.esm", "Update.esm", "Dawnguard.esm", "HearthFires.esm", "Dragonborn.esm" }) {
            if (_stricmp(std::string(a_file->GetFilename()).c_str(), std::string(base).c_str()) == 0) {
                return {};
            }
        }
        if (auto it = g_pluginFollowerScripts.find(a_file); it != g_pluginFollowerScripts.end()) {
            return it->second;
        }
        std::string found;
        auto        file = a_file;
        auto dh = RE::TESDataHandler::GetSingleton();
        auto vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
        auto policy = vm ? vm->GetObjectHandlePolicy() : nullptr;
        if (!dh || !policy) {
            return {};
        }
        for (auto quest : dh->GetFormArray<RE::TESQuest>()) {
            if (!found.empty()) {
                break;
            }
            if (!quest || quest->GetFile(0) != file) {
                continue;
            }
            const auto handle = policy->GetHandleForObject(quest->GetFormType(), quest);
            if (handle == policy->EmptyHandle()) {
                continue;
            }
            RE::BSSpinLockGuard lock(vm->attachedScriptsLock);
            auto                it = vm->attachedScripts.find(handle);
            if (it == vm->attachedScripts.end()) {
                continue;
            }
            for (auto& script : it->second) {
                auto obj = script.get();
                for (auto type = obj ? obj->GetTypeInfo() : nullptr; type; type = type->GetParent()) {
                    auto funcs = type->GetMemberFuncIter();
                    for (std::uint32_t i = 0; funcs && i < type->GetNumMemberFuncs(); ++i) {
                        if (funcs[i].func && funcs[i].func->GetName() == "DismissFollower" && found.empty()) {
                            found = obj->GetTypeInfo()->GetName();
                        }
                    }
                }
            }
        }
        if (!found.empty()) {
            g_pluginFollowerScripts[a_file] = found;  // only hits: scripts may not be bound yet early in a load
        }
        return found;
    }

    // The warning added to the take-over notice for such an NPC ("" = none).
    std::string OwnFollowerWarning(RE::Actor* a_actor, const std::string& a_name)
    {
        const auto script = OwnFollowerSystem(a_actor);
        if (script.empty()) {
            return {};
        }
        // (136, user) the warning is a line under Apply Settings now (Lists::ownSystemVoices) - only the log here
        Out(std::format("{} has its own follower system ({})", a_name, script));
        return {};
    }

    // For the log: a_actor's follower state - teammate, CurrentFollowerFaction rank, the quests it fills aliases of.
    std::string FollowState(RE::Actor* a_actor)
    {
        std::string quests;
        if (auto extra = a_actor->extraList.GetByType<RE::ExtraAliasInstanceArray>()) {
            RE::BSReadLockGuard lock(extra->lock);
            for (auto inst : extra->aliases) {
                if (inst && inst->quest) {
                    const char* e = inst->quest->GetFormEditorID();
                    quests += std::format("{}{} {:08X}", quests.empty() ? "" : ", ", e && *e ? e : "?", inst->quest->GetFormID());
                }
            }
        }
        return std::format("teammate {}, CurrentFollowerFaction rank {}, aliases of: {}", a_actor->IsPlayerTeammate() ? "yes" : "no",
            g_followerFaction ? a_actor->GetFactionRank(g_followerFaction, false) : -9, quests.empty() ? "none" : quests);
    }

    RE::TESQuest* NffController()
    {
        auto dh = RE::TESDataHandler::GetSingleton();
        return dh ? dh->LookupForm<RE::TESQuest>(0x00434F, kNffFile) : nullptr;
    }

    // (184, user: "make it so it only shows for followers that need it") NFF offers "[Add to Framework (Import)]" to every
    // teammate it doesn't hold. A slot follower has no follower system of its own - "Follow me" is all it needs - so it
    // goes into NFF's own no-import faction nwsFF_NoImport (0x5C4445): every Import topic checks it, and so does the
    // import in NFF's quick menu; recruiting ("Follow me") does not. A taken-over NPC (e.g. Sofia) is left alone. Main thread.
    void HideNffImport(int a_slot)
    {
        auto dh = RE::TESDataHandler::GetSingleton();
        auto actor = ActorOf(a_slot);
        auto fac = dh ? dh->LookupForm<RE::TESFaction>(0x5C4445, kNffFile) : nullptr;  // none: no NFF, or one without it
        if (!actor || !fac || IsReal(a_slot) || actor->IsInFaction(fac)) {
            return;
        }
        actor->AddToFaction(fac, 0);
        Out(std::format("{} - NFF's 'Add to Framework (Import)' hidden (not needed: 'Follow me' adds a Lazy Followers follower)", DisplayName(actor)));
    }

    // a_actor is one of NFF's followers: in its slot faction nwsFF_storedFac (0x0487D2) / nwsFF_FollowerFac or in an alias of an NFF quest.
    bool NffHolds(RE::Actor* a_actor)
    {
        auto dh = RE::TESDataHandler::GetSingleton();
        if (!a_actor || !dh || !NffController()) {
            return false;
        }
        if (auto fac = dh->LookupForm<RE::TESFaction>(0x0487D2, kNffFile); fac && a_actor->IsInFaction(fac)) {
            return true;
        }
        // NG 1.5.6: nwsFF_FollowerFac 0x016EB3 = an NFF follower (what NFF's dialogue checks)
        if (auto fac = dh->LookupForm<RE::TESFaction>(0x016EB3, kNffFile); fac && a_actor->IsInFaction(fac)) {
            return true;
        }
        if (auto extra = a_actor->extraList.GetByType<RE::ExtraAliasInstanceArray>()) {
            RE::BSReadLockGuard lock(extra->lock);
            for (auto inst : extra->aliases) {
                auto file = inst && inst->quest ? inst->quest->GetFile(0) : nullptr;
                if (file && _stricmp(std::string(file->GetFilename()).c_str(), kNffFile.data()) == 0) {
                    return true;
                }
            }
        }
        return false;
    }

    // NG 1.5.6 (user: NFF's outfit options missing; Nexus oldSantana): Summon only makes a follower your teammate (145),
    // so NFF never recruited it - its menu (outfits, "I need a moment of your time") needs nwsFF_FollowerFac, and the
    // teammate got NFF's "Add to Framework (Import)" instead. Summon now recruits it in NFF like "Follow me" does
    // (nwsFollowerControllerScript.RecruitFollower). That function keeps ONE pending actor and recruits it 0.2 s
    // later (OnUpdate -> RecruitAction), so calls are spaced 1 s apart (Summon All). Checked again when the call is
    // due: not when NFF holds it by then, it is dead / disabled, or it has a follower system of its own (Sofia).
    // (178/179, user 2026-12-18: new game - Ciel shows only the vanilla follower menu / "Follow me", no NFF options;
    // works after loading the save) NFF 2.8.6 nwsFollower_PlayerAlias (pex): OnInit only registers an update; OnUpdate
    // waits while ANY menu is open (IsInMenuMode - our SMF window too), then CheckVersion does the first install and,
    // if the player already has a follower, CleanFollowerQuest: FlushSlotsAll (every NFF slot emptied) + DialogueFollower
    // Reset / Stop / Start. So our recruit right before that install is wiped. Now every recruit is watched for 3 min
    // (a check every 5 s): NFF lost / never took the follower while it is still our teammate -> recruited again
    // (up to 30 recruits), then a Plugin Status warning.
    std::chrono::steady_clock::time_point g_nffNextRecruit{};  // main thread
    constexpr int                         kNffTries = 30;
    constexpr int                         kNffWatchChecks = 36;  // 36 x 5 s = 3 min

    // (179) One watch step: 5 s later, is the follower still in NFF? Main thread.
    void NffWatch(RE::ActorHandle a_handle, int a_checks, int a_try)
    {
        After(5.0f, [a_handle, a_checks, a_try]() {
            OnMain([a_handle, a_checks, a_try]() {
                auto actor = a_handle.get();
                if (!actor || actor->IsDead() || !actor->IsPlayerTeammate() || SlotOfActor(actor.get()) < 0 || !NffController()) {
                    return;  // dismissed / stored / gone: nothing to keep
                }
                if (NffHolds(actor.get())) {
                    if (a_checks > 1) {
                        NffWatch(a_handle, a_checks - 1, a_try);
                    }
                    return;
                }
                if (a_try + 1 >= kNffTries) {
                    logger::warn("{} isn't in Nether's Follower Framework: NFF didn't keep them after {} tries. Talk to them and pick 'Follow me' to add them there.",
                        DisplayName(actor.get()), kNffTries);
                    return;
                }
                Out(std::format("{} - not in NFF (NFF still starting, or its first install emptied its slots) - recruiting again", DisplayName(actor.get())));
                NffRecruit(actor.get(), a_try + 1);
            });
        });
    }

    void NffRecruit(RE::Actor* a_actor, int a_try)
    {
        auto nff = NffController();
        if (!a_actor || !nff || !Papyrus::HasFunction(kNffScript, "RecruitFollower")) {
            return;  // NFF not installed
        }
        const auto now = std::chrono::steady_clock::now();
        const auto due = std::max(now, g_nffNextRecruit);
        g_nffNextRecruit = due + std::chrono::seconds(1);
        const float wait = std::chrono::duration<float>(due - now).count() + 0.5f;  // after the summon's move
        After(wait, [handle = a_actor->GetHandle(), a_try]() {
            OnMain([handle, a_try]() {
                auto actor = handle.get();
                auto nff = NffController();
                if (!actor || !nff || actor->IsDead() || actor->IsDisabled() || NffHolds(actor.get()) || !OwnFollowerSystem(actor.get()).empty()) {
                    return;
                }
                Out(std::format("{} - recruited in NFF ({}.RecruitFollower, like 'Follow me'){}", DisplayName(actor.get()), kNffScript,
                    a_try ? std::format(" - try {} of {}", a_try + 1, kNffTries) : std::string{}));
                Papyrus::CallMethod(nff, kNffScript, "RecruitFollower", [](const Papyrus::Variable&) {}, actor.get());
                NffWatch(handle, kNffWatchChecks, a_try);  // (179) kept in NFF for the next 3 min
            });
        });
    }

    // For the log / notice: the quests a_actor fills aliases of, each with its plugin ("" = none).
    std::string AliasQuests(RE::Actor* a_actor)
    {
        std::string out;
        if (auto extra = a_actor ? a_actor->extraList.GetByType<RE::ExtraAliasInstanceArray>() : nullptr) {
            RE::BSReadLockGuard lock(extra->lock);
            for (auto inst : extra->aliases) {
                if (inst && inst->quest) {
                    const char* e = inst->quest->GetFormEditorID();
                    auto        file = inst->quest->GetFile(0);
                    out += std::format("{}{} ({})", out.empty() ? "" : ", ", e && *e ? e : "?", file ? std::string(file->GetFilename()) : "?");
                }
            }
        }
        return out;
    }

    // Chain steps (before the give-back moves it home): a_actor is dismissed in its own mod when it still
    // follows you there (fills the follower alias of a quest script with DismissFollower) - its own
    // DismissFollower, then teammate off if it still is one.
    // a_nff (taken-over NPCs): NFF's own dismiss first when NFF holds it; Skyrim's DialogueFollower is then left
    // alone (NFF's version of it calls the same RemoveFollower). a_first (optional): the dismiss that was used -
    // params 99 = NFF, else the quest call (Store: how Summon NPC recruits it again). Main thread.
    void AddOwnDismiss(Papyrus::Chain& a_chain, RE::Actor* a_actor, bool a_nff, DismissCall* a_first)
    {
        if (!a_actor) {
            return;
        }
        auto       calls = FindOwnDismiss(a_actor);
        const auto name = DisplayName(a_actor);
        Out(std::format("{} before it leaves you (give-back / storage): {}; {}", name, FollowState(a_actor), WornLog(a_actor)));
        if (a_nff && NffHolds(a_actor) && Papyrus::HasFunction(kNffScript, "RemoveFollower")) {
            auto nff = NffController();
            Out(std::format("{} is an NFF follower - dismissed with {}.RemoveFollower (no message, no line)", name, kNffScript));
            a_chain.Then([nff, a_actor](Papyrus::Done d) { return Papyrus::CallMethod(nff, kNffScript, "RemoveFollower", d, a_actor, std::int32_t(-1), std::int32_t(0)); });
            std::erase_if(calls, [](const DismissCall& c) { return c.quest->GetFormID() == 0x000750BA; });  // DialogueFollower
            if (a_first) {
                *a_first = { nff, std::string(kNffScript), 99, {} };
            }
        } else if (a_first && !calls.empty()) {
            *a_first = calls.front();
        }
        for (auto& c : calls) {
            Out(std::format("{} still follows you - dismissed with {}.DismissFollower (quest {:08X})", name, c.script, c.quest->GetFormID()));
            a_chain.Then([c](Papyrus::Done d) {
                return c.params == 2 ? Papyrus::CallMethod(c.quest, c.script, "DismissFollower", d, std::int32_t(-1), std::int32_t(0)) :
                                       Papyrus::CallMethod(c.quest, c.script, "DismissFollower", d);
            });
        }
        a_chain.Then([a_actor, name, none = calls.empty()](Papyrus::Done d) {
            if (!a_actor->IsPlayerTeammate()) {
                return false;
            }
            Out(std::format("{} - {}: player teammate turned off", name, none ? "no follower alias of its own mod" : "still a teammate after its own dismiss"));
            return Papyrus::CallMethod(a_actor, "Actor", "SetPlayerTeammate", d, false, true);
        });
    }

    // NG (user: an Override NPC "should be detectable"): Walk With Me (Wayfarer.dll 0.3.1, REA 2026-11-21) only
    // lists a follower that is in NFF's active roster when NFF is installed (its eligibility check rejects
    // everything else with "not in NFF's active follower roster"); a real NPC following through its own mod
    // never is. Its documented way for such followers: Wayfarer.RegisterFollower while it follows,
    // UnregisterFollower when it stops (registrations are lost at a load and made again). Checked every 2 s.
    std::unordered_set<RE::FormID> g_wwmRegistered;  // main thread
    std::unordered_map<RE::FormID, std::string> g_wwmLastState;  // (127b) last logged follow state per real NPC

    // Walk With Me's Papyrus API is installed.
    bool HasWayfarer()
    {
        static int has = -1;
        if (has < 0) {
            has = Papyrus::HasFunction("Wayfarer", "RegisterFollower") ? 1 : 0;
            if (has) {
                logger::info("Walk With Me found - taken-over NPCs that follow you are registered with it");
            }
        }
        return has == 1;
    }

    // Takes a_id out of Walk With Me (give-back / not following any more).
    void WwmUnregister(RE::FormID a_id)
    {
        if (!g_wwmRegistered.erase(a_id)) {
            return;
        }
        if (auto actor = RE::TESForm::LookupByID<RE::Actor>(a_id)) {
            Out(std::format("{} - unregistered from Walk With Me", DisplayName(actor)));
            Papyrus::CallStatic("Wayfarer", "UnregisterFollower", {}, actor);
        }
    }

    // The 2 s check: real NPC entries that follow you (player teammate, or in the follower alias of their own
    // mod - (127b) Sofia was in neither check as a teammate) in, the rest out.
    void WwmSync()
    {
        if (!g_inGame.load() || !Papyrus::GameReady() || !HasWayfarer()) {
            return;
        }
        std::unordered_set<RE::FormID> following;
        std::vector<RE::FormID>        refs;
        {
            std::lock_guard lock(g_lock);
            for (auto& s : g_slots) {
                if (s.real && s.Active() && s.ref) {
                    refs.push_back(s.ref);
                }
            }
        }
        for (auto id : refs) {
            auto actor = RE::TESForm::LookupByID<RE::Actor>(id);
            if (actor) {  // (127b) diagnostics: its follow state, logged when it changes
                auto state = FollowState(actor);
                if (auto& l = g_wwmLastState[id]; l != state) {
                    Out(std::format("{} (taken over): {}", DisplayName(actor), state));
                    l = std::move(state);
                }
            }
            // (137c) only an NPC with its own follower system (Sofia) - one that follows through Skyrim's / NFF's
            // follower quest (Vicky = Cubbi) is already in NFF's roster; registering took it from the user's control
            if (actor && !actor->IsDead() && !actor->IsDisabled() && !g_restoring.contains(id) && !OwnFollowerSystem(actor).empty() &&
                (actor->IsPlayerTeammate() || !FindOwnDismiss(actor).empty())) {
                following.insert(id);
            }
        }
        for (auto id : std::vector<RE::FormID>(g_wwmRegistered.begin(), g_wwmRegistered.end())) {
            if (!following.contains(id)) {
                WwmUnregister(id);
            }
        }
        for (auto id : following) {
            if (g_wwmRegistered.insert(id).second) {
                auto actor = RE::TESForm::LookupByID<RE::Actor>(id);
                Out(std::format("{} follows you - registered with Walk With Me", DisplayName(actor)));
                Papyrus::CallStatic("Wayfarer", "RegisterFollower", {}, actor, std::int32_t(-1));
            }
        }
    }

    // Runs WwmSync every 2 s while a game is loaded (After drops it at a load; OnGameLoaded starts it again).
    void WwmLoop()
    {
        WwmSync();
        After(2.0f, []() { WwmLoop(); });
    }

    // (150) g_keepRefs = the refs of every active follower (slot and taken-over NPC). Caller holds g_lock.
    void SetKeepRefsLocked()
    {
        std::vector<RE::FormID> refs;
        for (const auto& s : g_slots) {
            if (s.ref && s.Active()) {
                refs.push_back(s.ref);
            }
        }
        std::unique_lock keep(g_keepMutex);
        g_keepRefs = std::move(refs);
    }

    // (150) The list again once a second (slots change in many places; a second late is fine - the outfit update
    // runs on loads / area changes, and the load fills the list from the co-save first).
    void KeepLoop()
    {
        {
            std::lock_guard lock(g_lock);
            SetKeepRefsLocked();
        }
        After(1.0f, []() { KeepLoop(); });
    }

    // NG 1.2: a real NPC's own look back (Remove): RaceMenu preset, body morphs and overlays off, its own race,
    // then its 3D rebuilt (Disable / Enable) so its own face shows again. Then (user: "Remove should remove the
    // follower, or move it away, like it already does") it goes back to its own place in the world
    // (MoveToMyEditorLocation) - not disabled, so its own mod keeps working.
    // a_erin: the Erin Preset it had ("" = none) - taken off once its own race is back (ResetErin).
    // a_gear / a_worn: its own armor / weapons taken off at the take-over (Slot::ownGear) - given back, worn ones equipped.
    void RestoreRealLook(RE::Actor* a_actor, RE::FormID a_race, RE::FormID a_skin, RE::FormID a_outfit, std::string a_erin,
        std::vector<std::pair<RE::FormID, std::int32_t>> a_gear, std::vector<RE::FormID> a_worn)
    {
        auto       npc = a_actor->GetActorBase();
        auto       race = Lookup<RE::TESRace>(a_race);
        auto       chain = Papyrus::Chain::Make();
        const bool shown = a_actor->Is3DLoaded() && !a_actor->IsDisabled();
        g_restoring.insert(a_actor->GetFormID());  // NG: a take-over of it waits until this has finished (Apply)
        WwmUnregister(a_actor->GetFormID());       // NG: out of Walk With Me
        AddOwnDismiss(*chain, a_actor, true);      // NG: dismissed in its own mod / NFF first (its catch-up brought it back)
        // crash fix: its head is taken away first, the head data swapped while it is gone
        if (shown) {
            chain->Then([a_actor](Papyrus::Done d) { return Papyrus::CallMethod(a_actor, "ObjectReference", "Disable", d, false); });
            chain->Then(WaitStep(kSettle));
        }
        if (npc) {
            chain->Then([npc](Papyrus::Done d) { return Papyrus::CallStatic("CharGen", "ClearPreset", d, npc); });
        }
        AddRaceMenuCleanup(*chain, a_actor);
        // NG fix (user video 2026-11-12: face still mashed with the preset's after Remove): the preset's sculpt data
        // and custom face morphs stay on the base NPC in RaceMenu (ClearPreset keeps them, no Papyrus function
        // removes them) and reshape every head it builds. Loading an empty preset (flags 0, own race) makes
        // RaceMenu erase both; the empty preset is unmapped again and the NPC's own head data goes back below.
        if (const auto clean = Files::CleanPresetKey(); npc && race && !clean.empty()) {
            chain->Then([a_actor, race, clean](Papyrus::Done d) {
                return Papyrus::CallStatic("CharGen", "LoadCharacterEx", d, a_actor, race, RE::BSFixedString(clean), std::int32_t(0));
            });
            chain->Then(WaitStep(kSettle));
            chain->Then([npc](Papyrus::Done d) { return Papyrus::CallStatic("CharGen", "ClearPreset", d, npc); });
        } else {
            Out(std::format("{} - empty RaceMenu preset not available: the preset's face sculpt / morphs may stay", DisplayName(a_actor)));
        }
        chain->Then([a_actor, race](Papyrus::Done d) { return race && a_actor->GetRace() != race && Papyrus::CallMethod(a_actor, "Actor", "SetRace", d, race); });
        if (npc) {
            chain->Then([npc, race, a_skin, name = DisplayName(a_actor)](Papyrus::Done d) {
                OnMain([npc, race, a_skin, name, d]() {
                    ClearRaceChangeFace(npc, race, name);
                    RestoreRealHead(npc, a_skin, name);
                    d(Papyrus::Variable{});
                });
                return true;
            });
        }
        if (auto outfit = Lookup<RE::BGSOutfit>(a_outfit)) {
            chain->Then([a_actor, outfit](Papyrus::Done d) { return Papyrus::CallMethod(a_actor, "Actor", "SetOutfit", d, outfit, false); });  // its own clothes again
        }
        chain->Then([a_actor](Papyrus::Done d) { return Papyrus::CallMethod(a_actor, "ObjectReference", "MoveToMyEditorLocation", d); });
        if (shown) {
            chain->Then([a_actor](Papyrus::Done d) { return Papyrus::CallMethod(a_actor, "ObjectReference", "Enable", d, false); });
        }
        if (!a_erin.empty() && g_erin) {
            // after its own race is back and (when shown) its 3D is there again
            chain->Then([a_actor, shown](Papyrus::Done d) {
                if (!shown) {
                    return false;
                }
                WaitLoaded(a_actor, 20, d);
                return true;
            });
            chain->ThenDo([a_actor, a_erin]() { OnMain([a_actor, a_erin]() { ResetErin(a_actor, a_erin); }); });
        }
        // NG (user: Sofia naked after a give-back - her clothes were inventory items, not her outfit, and the take-over
        // had removed them): its own gear back, after the follower's gear left it (TransferGear runs alongside)
        if (!a_gear.empty()) {
            chain->Then(WaitStep(0.5f));
            for (auto& [id, count] : a_gear) {
                chain->Then([a_actor, id, count](Papyrus::Done d) {
                    auto form = RE::TESForm::LookupByID(id);
                    return form && Papyrus::CallMethod(a_actor, "ObjectReference", "AddItem", d, form, count, true);
                });
            }
            for (auto id : a_worn) {
                chain->Then([a_actor, id](Papyrus::Done d) {
                    auto form = RE::TESForm::LookupByID(id);
                    return form && Papyrus::CallMethod(a_actor, "Actor", "EquipItem", d, form, false, true);
                });
            }
            std::string names;  // (129b) which ones, for the log
            for (auto& [id, count] : a_gear) {
                auto        f = RE::TESForm::LookupByID(id);
                const char* n = f ? f->GetName() : nullptr;
                const bool  w = std::find(a_worn.begin(), a_worn.end(), id) != a_worn.end();
                names += std::format("{}{} {:08X} x{}{}", names.empty() ? "" : ", ", n && *n ? n : "?", id, count, w ? " (worn)" : "");
            }
            chain->ThenDo([name = DisplayName(a_actor), n = a_gear.size(), names]() {
                Out(std::format("{} - its own {} armor / weapon items given back: {}", name, n, names));
            });
        } else {
            Out(std::format("{} - no own armor / weapons kept from its take-over (taken over before 1.4.1 build 128, or it had none)", DisplayName(a_actor)));
        }
        chain->ThenDo([name = DisplayName(a_actor), id = a_actor->GetFormID()]() {
            Out(std::format("{} - own look restored (preset cleared, 3D rebuilt), sent back to its own place", name));
            OnMain([id]() { g_restoring.erase(id); });
        });
        chain->Run();
    }
}

namespace LF::detail
{
    SeqFormFn        g_seqForm = nullptr;
    std::atomic<int> g_seqFixed{ 0 };  // entries of NFF's SEQ file corrected at this game start

    // (193, user: NFF's talk options missing on a new game until a save load) NFF 2.8.6b's own
    // Seq/nwsFollowerFramework.seq lists its start-game quests with plugin number 03 (HearthFires.esm in its master list),
    // left from when it had 3 masters; it has 5 now, so the game finds none of them. Corrected in memory while the game
    // reads that file: 03 -> NFF's own number. NFF's files are not changed and none is shipped. A right file is left alone.
    void SeqFormHook(std::uint32_t* a_id, RE::TESFile* a_file)
    {
        if (a_id && a_file && (*a_id >> 24) == 3 && a_file->masterCount > 3 && a_file->masterCount < 0xFE && _stricmp(a_file->fileName, kNffFile.data()) == 0) {
            *a_id = (a_file->masterCount << 24) | (*a_id & 0xFFFFFF);
            ++g_seqFixed;
        }
        g_seqForm(a_id, a_file);
    }
}

namespace LF
{
    // (193) Hooks the form ID call in the game's SEQ file reader. RE (capstone): 1.6.1170 and 1.7.104 13883 +0x1F6 -> 14667,
    // 1.5.97 13799 +0x136 -> 14509. Another version, or a call another mod changed, is left alone.
    void InstallNffSeqFix()
    {
        if (!std::filesystem::exists(std::filesystem::path("Data") / kNffFile)) {
            return;  // no NFF
        }
        const auto runtime = REL::Module::get().version();
        const bool se = runtime == REL::Version(1, 5, 97, 0);
        if (!se && runtime != REL::Version(1, 6, 1170, 0) && runtime != REL::Version(1, 7, 104, 0)) {
            logger::info("NFF new game fix: game {} is not 1.5.97, 1.6.1170 or 1.7.104 - not available", runtime.string("."sv));
            return;
        }
        const auto at = REL::ID(se ? 13799 : 13883).address() + (se ? 0x136 : 0x1F6);
        if (!IsCallTo(at, REL::ID(se ? 14509 : 14667).address())) {
            logger::warn("NFF's talk options may be missing on a new game until you save and load: another mod changed the game code our fix needs");
            return;
        }
        auto& tr = Hooks::NewTrampoline(14);
        g_seqForm = reinterpret_cast<SeqFormFn>(tr.write_call<5>(at, SeqFormHook));
        logger::info("NFF new game fix: ready");
    }

    // (193) What the hook did, once the plugins are read.
    void LogNffSeqFix()
    {
        if (g_seqForm) {
            const int n = g_seqFixed.load();
            logger::info("NFF new game fix: {}", n ? std::format("{} start-up quests in NFF's Seq file had the wrong plugin number - corrected in memory", n)
                                                   : std::string("nothing to correct (NFF's Seq file is right, missing, or NFF is off)"));
        }
    }
}
