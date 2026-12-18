// LFActions - the follower actions behind the menu (split from LF.cpp): Apply Settings (incl. taking over a
// real NPC), Summon / Storage / Dismiss / Teleport, Copy Kit, spells and stats.

#include "LFInternal.h"

namespace LF::detail
{

// ==================================================================
// follower actions
// ==================================================================

    // a_actor is in the player's cell / worldspace and within ~14 m.
    bool NextToPlayer(RE::Actor* a_actor)
    {
        auto player = RE::PlayerCharacter::GetSingleton();
        if (!a_actor || !player) {
            return false;
        }
        const bool sameSpace = a_actor->GetParentCell() == player->GetParentCell() ||
                               (a_actor->GetWorldspace() && a_actor->GetWorldspace() == player->GetWorldspace());
        return sameSpace && a_actor->GetPosition().GetDistance(player->GetPosition()) < 1000.0f;
    }

    DroppedGear TransferGear(RE::Actor* a_from, RE::Actor* a_to)
    {
        DroppedGear out;
        if (!a_from || !a_to) {
            return out;
        }
        auto                                                  worn = WornGear(a_from);
        const auto                                            ownWorn = WornGear(a_to);
        std::vector<std::pair<RE::TESBoundObject*, std::int32_t>> drop;
        for (auto& [obj, data] : a_to->GetInventory()) {
            if (obj && data.first > 0 && (obj->IsArmor() || obj->IsWeapon() || obj->IsAmmo()) && !(data.second && data.second->IsQuestObject())) {
                drop.emplace_back(obj, data.first);
                out.items.emplace_back(obj->GetFormID(), data.first);
                if (std::find(ownWorn.begin(), ownWorn.end(), obj) != ownWorn.end()) {
                    out.worn.push_back(obj->GetFormID());
                }
            }
        }
        auto chain = Papyrus::Chain::Make();
        chain->Then([a_to](Papyrus::Done d) { return Papyrus::CallMethod(a_to, "Actor", "UnequipAll", d); });
        chain->Then([a_to, drop](Papyrus::Done d) {
            OnMain([a_to, drop, d]() {
                for (auto& [obj, count] : drop) {
                    a_to->RemoveItem(obj, count, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
                }
                std::string names;  // (129b) which ones, for the log
                for (auto& [obj, count] : drop) {
                    const char* n = obj->GetName();
                    names += std::format("{}{} {:08X} x{}", names.empty() ? "" : ", ", n && *n ? n : "?", obj->GetFormID(), count);
                }
                Out(std::format("{} - {} own armor / weapon items taken off and kept for its give-back: {}", DisplayName(a_to), drop.size(),
                    names.empty() ? "none" : names));
                d(Papyrus::Variable{});
            });
            return true;
        });
        chain->Then([a_from, a_to](Papyrus::Done d) {
            return Papyrus::CallMethod(a_from, "ObjectReference", "RemoveAllItems", d, static_cast<RE::TESObjectREFR*>(a_to), false, false);
        });
        for (auto item : worn) {
            chain->Then([a_to, item](Papyrus::Done d) { return Papyrus::CallMethod(a_to, "Actor", "EquipItem", d, static_cast<RE::TESForm*>(item), false, true); });
        }
        chain->ThenDo([from = DisplayName(a_from), to = DisplayName(a_to), n = worn.size()]() {
            Out(std::format("{} got {}'s items ({} worn)", to, from, n));
        });
        chain->Run();
        return out;
    }

    // NG: a real NPC entry keeps the own gear its NPC dropped at the take-over (only the first time - a take-over
    // again before a give-back would drop the follower's gear, not its own).
    void KeepOwnGear(int a_real, DroppedGear a_own)
    {
        std::lock_guard lock(g_lock);
        auto&           s = g_slots[a_real];
        if (s.ownGear.empty()) {
            s.ownGear = std::move(a_own.items);
            s.ownWorn = std::move(a_own.worn);
        }
    }

    // NG 1.2: a real NPC (e.g. Sofia) as a real NPC entry: its entry if it has one, else a free entry filled
    // with its own values. -1 = a Lazy Followers slot actor or no free entry. Main thread.
    // A real NPC's reference name data as it is now (before we rename it) -> a_slot's text fields.
    void CaptureText(RE::Actor* a_actor, Slot& a_slot)
    {
        a_slot.textSaved = true;
        auto x = a_actor->extraList.GetByType<RE::ExtraTextDisplayData>();
        a_slot.textHad = x != nullptr;
        if (x) {
            a_slot.textName = x->displayName.c_str();
            a_slot.textMessage = IdOf(x->displayNameText);
            a_slot.textQuest = IdOf(x->ownerQuest);
            a_slot.textInstance = static_cast<std::int32_t>(x->ownerInstance.underlying());
            a_slot.textTemper = x->temperFactor;
        }
    }

    // The captured reference name data back (give-back). Main thread.
    void RestoreText(RE::Actor* a_actor, const Slot& a_slot)
    {
        auto& list = a_actor->extraList;
        if (!a_slot.textHad) {
            list.RemoveByType(RE::ExtraDataType::kTextDisplayData);
            return;
        }
        auto x = list.GetByType<RE::ExtraTextDisplayData>();
        if (!x) {
            a_actor->SetDisplayName(a_slot.textName, true);  // creates it
            x = list.GetByType<RE::ExtraTextDisplayData>();
        }
        if (x) {
            x->displayName = a_slot.textName;
            x->customNameLength = static_cast<std::uint16_t>(a_slot.textName.size());
            x->displayNameText = Lookup<RE::BGSMessage>(a_slot.textMessage);
            x->ownerQuest = Lookup<RE::TESQuest>(a_slot.textQuest);
            x->ownerInstance = static_cast<RE::ExtraTextDisplayData::DisplayDataType>(a_slot.textInstance);
            x->temperFactor = a_slot.textTemper;
        }
    }

    int ClaimReal(RE::Actor* a_actor)
    {
        auto npc = a_actor ? a_actor->GetActorBase() : nullptr;
        if (!npc) {
            return -1;
        }
        if (const int slot = SlotOfActor(a_actor); slot >= 0) {
            return IsReal(slot) ? slot : -1;
        }
        std::lock_guard lock(g_lock);
        for (int i = g_lfCount; i < static_cast<int>(g_slots.size()); ++i) {
            if (g_slots[i].real && !g_slots[i].ref) {
                Slot s;
                s.real = true;
                s.ref = a_actor->GetFormID();
                s.base = npc->GetFormID();
                s.defaultName = npc->GetName();
                s.defaultRace = IdOf(a_actor->GetRace());
                s.defaultFemale = npc->IsFemale();
                OwnDefaults(npc, s);  // skin, outfit, voice, combat style, class
                s.female = s.defaultFemale;
                s.name = s.defaultName.empty() ? DisplayName(a_actor) : s.defaultName;
                s.race = s.defaultRace;
                s.voice = s.defaultVoice;
                s.style = s.defaultStyle;
                s.npcClass = s.defaultClass;
                s.added = true;
                CaptureText(a_actor, s);  // before it gets the follower's name
                g_slots[i] = std::move(s);
                return i;
            }
        }
        return -1;
    }

    // NG 1.2 (user: "the follower will get the real NPC's voice, name; they keep their face, race and the
    // other stuff of the .jslot"): the NPC of a modded voice's own mod that is in the game (e.g. Sofia for
    // JJSofiaVoiceType). Matched by its voice in the game or in its plugin file (Voice::PluginNPCs - Severa's
    // differs); unique and alive ones first. References made by scripts (FF......) and our slots are skipped.
    // nullptr = none (a voice pack without its own NPC: the voice is used on the slot as before).
    // NG (user): also a base-game voice of one unique NPC (Serana's DLC1SeranaVoice -> Serana).
    RE::Actor* FindVoiceOwner(RE::BGSVoiceType* a_voice)
    {
        if (!a_voice || !Voice::IsFollowerVoice(a_voice)) {
            return nullptr;
        }
        const auto                           npcs = Voice::PluginNPCs(a_voice);
        const std::unordered_set<RE::FormID> fileNpcs(npcs.begin(), npcs.end());
        RE::Actor*                           best = nullptr;
        int                                  bestScore = -1;
        int                                  found = 0;
        const auto& [map, lock] = RE::TESForm::GetAllForms();
        const RE::BSReadLockGuard guard{ lock };
        for (auto& [id, form] : *map) {
            if (!form || form->GetFormType() != RE::FormType::ActorCharacter || (id >> 24) == 0xFF) {
                continue;
            }
            auto actor = static_cast<RE::Actor*>(form);
            auto npc = actor->GetActorBase();
            auto placed = actor->GetBaseObject();
            auto file = npc ? npc->GetFile(0) : nullptr;
            if (!npc || actor->IsPlayerRef() || (file && file->GetFilename() == kPlugin)) {
                continue;
            }
            if (npc->voiceType != a_voice && !fileNpcs.contains(npc->GetFormID()) && !(placed && fileNpcs.contains(placed->GetFormID()))) {
                continue;
            }
            ++found;
            const int score = (npc->IsUnique() ? 2 : 0) + (actor->IsDead() ? 0 : 1);
            if (score > bestScore) {
                best = actor;
                bestScore = score;
            }
        }
        if (best) {
            Out(std::format("Voice {:08X}: its NPC in the game is {} ({:08X}, {} found)", a_voice->GetFormID(), DisplayName(best), best->GetFormID(), found));
        }
        return best;
    }

    // The actor script's dismissMe for a Lazy Followers slot: reset, move to the storage cell marker, disable.
    void StoreSlot(int a_slot)
    {
        auto actor = ActorOf(a_slot);
        if (!actor) {
            return;
        }
        // NG fix: after the reset's RaceMenu clean-up and race change, in the same chain (they ran side by side)
        ResetSlot(a_slot, [actor](Papyrus::Chain& a_chain) {
            if (g_marker) {
                a_chain.Then([actor](Papyrus::Done d) {
                    return Papyrus::CallMethod(actor, "ObjectReference", "MoveTo", d, g_marker, 0.0f, 0.0f, 0.0f, true);
                });
            }
            a_chain.Then([actor](Papyrus::Done d) { return Papyrus::CallMethod(actor, "ObjectReference", "Disable", d, false); });
        });
    }

    void SummonUntilArrived(int a_slot, int a_tries)
    {
        auto actor = ActorOf(a_slot);
        if (!actor) {
            return;
        }
        SummonTo(actor, RE::PlayerCharacter::GetSingleton(), [a_slot, a_tries]() {
            auto a = ActorOf(a_slot);
            if (NextToPlayer(a)) {
                ScheduleUpdate(a_slot, false, true);
            } else if (a_tries > 0) {
                Out(std::format("{} is not next to you yet - summoning again", DisplayName(a)));
                After(0.25f, [a_slot, a_tries]() { SummonUntilArrived(a_slot, a_tries - 1); });
            } else {
                Out(std::format("{} could not be summoned - try Summon NPC", DisplayName(a)));
            }
        });
    }
}

namespace LF
{

    // NG 1.2 (user): a Lazy Followers slot given a modded voice whose own NPC is in the game (e.g. Sofia's
    // voice): that NPC becomes the follower instead - it gets the preset (face, body...), race and sex, and keeps
    // its own voice, name, dialogue, scripts and follower quest (a real NPC entry, selected in the pages); the
    // slot is reset and goes back to storage. Only with "Override the modded follower voiced .esp" ticked (req.takeOver,
    // off by default); otherwise and for other voices: applied to the slot as before. NG 1.2 (user: after taking
    // over, the box was gone - no way back): unticked on a real NPC with its own modded voice (e.g. Sofia) gives
    // it back and a free slot becomes the follower with that voice (see below).
    void Apply(int a_from, ApplyRequest a_req)
    {
        OnMain([a_from, req = std::move(a_req)]() {
            int        a_slot = a_from;
            bool       takeOver = false;
            bool       gaveBack = false;
            bool       switched = false;  // NG: a taken-over NPC replaced by another voice's NPC
            std::string slotName;
            if (!ActorOf(a_slot) || req.presetFile.size() <= 6) {
                SetNotice("Pick a preset first.", true);
                return;
            }
            // NG 1.2 (user, option 3): only with the Override box ticked; otherwise the voice stays on the slot (its
            // lines swapped in) and the real NPC is left alone
            if (!IsReal(a_slot) && req.takeOver) {
                auto owner = FindVoiceOwner(Lookup<RE::BGSVoiceType>(req.voice));
                // NG 1.2 (user: "you can't use another follower with the NPC voice used by another"): the NPC already
                // carries another follower's preset -> this follower keeps the voice on its own slot (line swap)
                if (const int busy = SlotOfActor(owner); owner && busy >= 0) {
                    bool taken = false;
                    {
                        std::lock_guard lock(g_lock);
                        taken = g_slots[busy].real && g_slots[busy].Active();
                    }
                    if (taken) {
                        Out(std::format("{} already carries a follower's preset - voice {:08X} used on {} itself", DefaultName(busy), req.voice,
                            DisplayName(ActorOf(a_slot))));
                        owner = nullptr;
                    }
                }
                // NG (user: move the Override from another follower): the NPC is still being given back -> try again
                // in 0.5 s (20 s at most), so its give-back (own look, sent home) can't land after the new take-over
                if (owner && g_restoring.contains(owner->GetFormID())) {
                    if (req.tries >= 40) {
                        SetNotice(std::format("{} is still being given back - try Apply Settings again.", DisplayName(owner)), true);
                        return;
                    }
                    if (req.tries == 0) {  // NG (user: re-applying) - say it waits, so Apply is not pressed again
                        SetNotice(std::format("Waiting for {} to be given back...", DisplayName(owner)));
                    }
                    auto next = req;
                    ++next.tries;
                    After(0.5f, [a_from, next]() { Apply(a_from, next); });
                    return;
                }
                if (owner) {
                    if (auto mu = MuConflict(owner); !mu.empty()) {
                        Out(mu);
                        SetNotice(mu, true);
                        return;
                    }
                    const int r = ClaimReal(owner);
                    if (r < 0) {
                        SetNotice(std::format("{} could not take over (all {} real NPC entries are in use).", DisplayName(owner), kRealSlots), true);
                        return;
                    }
                    slotName = DisplayName(ActorOf(a_slot));
                    Out(std::format("{} takes over {} (voice {:08X}); the slot goes back to storage", DisplayName(owner), slotName, req.voice));
                    auto own = TransferGear(ActorOf(a_slot), owner);  // before StoreSlot's reset (worn list)
                    KeepOwnGear(r, std::move(own));
                    StoreSlot(a_slot);
                    a_slot = r;
                    takeOver = true;
                    g_selectMoved = true;
                    g_selectRequest = r;
                }
            }
            // NG fix (user video 15-09-22: on Vicky = Cubbi taken over, Sofia's voice picked + Override ticked + Apply only
            // gave Cubbi Sofia's voice type - Cubbi went quiet, Sofia stayed as she was): a taken-over NPC whose voice is
            // switched to ANOTHER modded follower's voice switches NPC - the old one is given back (own look, voice,
            // name, sent home), the voice's own NPC takes over with this follower's settings, gear and Keep boxes.
            if (!takeOver && IsReal(a_slot) && req.takeOver) {
                auto old = ActorOf(a_slot);
                auto owner = FindVoiceOwner(Lookup<RE::BGSVoiceType>(req.voice));
                if (owner && old && owner != old) {
                    if (const int busy = SlotOfActor(owner); busy >= 0) {
                        SetNotice(std::format("{} is already a follower - pick another voice or Remove that follower first.", DisplayName(owner)), true);
                        return;
                    }
                    if (g_restoring.contains(owner->GetFormID())) {  // still being given back: try again in 0.5 s (20 s at most)
                        if (req.tries >= 40) {
                            SetNotice(std::format("{} is still being given back - try Apply Settings again.", DisplayName(owner)), true);
                            return;
                        }
                        if (req.tries == 0) {  // NG (user: re-applying) - say it waits, so Apply is not pressed again
                            SetNotice(std::format("Waiting for {} to be given back...", DisplayName(owner)));
                        }
                        auto next = req;
                        ++next.tries;
                        After(0.5f, [a_from, next]() { Apply(a_from, next); });
                        return;
                    }
                    if (auto mu = MuConflict(owner); !mu.empty()) {
                        Out(mu);
                        SetNotice(mu, true);
                        return;
                    }
                    const int r = ClaimReal(owner);
                    if (r < 0) {
                        SetNotice(std::format("{} could not take over (all {} real NPC entries are in use).", DisplayName(owner), kRealSlots), true);
                        return;
                    }
                    bool keep = false, preSummon = false;
                    {
                        std::lock_guard lock(g_lock);
                        keep = g_slots[a_slot].keep;
                        preSummon = g_slots[a_slot].preSummon;
                    }
                    slotName = DefaultName(a_slot);  // its own name (e.g. Cubbi), for the notice
                    Out(std::format("{} is given back; {} takes over (voice {:08X})", slotName, DisplayName(owner), req.voice));
                    auto own = TransferGear(old, owner);  // before the reset (worn list)
                    ResetSlot(a_slot);         // give back: own look, name, voice, outfit, own gear, sent home
                    KeepOwnGear(r, std::move(own));
                    {
                        std::lock_guard lock(g_lock);
                        g_slots[a_slot] = Slot{};
                        g_slots[a_slot].real = true;
                        g_slots[r].keep = keep;
                        g_slots[r].preSummon = preSummon;
                    }
                    a_slot = r;
                    takeOver = true;
                    switched = true;
                    g_selectMoved = true;
                    g_selectRequest = r;
                }
            }
            // NG 1.2 (user: the box disappeared after taking over, so it could not be undone): a real NPC with its
            // own modded voice (e.g. Sofia, taken over) and the box unticked: it is given back like Remove (own
            // look, name, outfit, sent to its own place) and a free Lazy Followers slot
            // becomes the follower with this preset, race and name and that voice (voice only, its mod's lines
            // swapped in). The follower's gear goes along (the take-over's TransferGear the other way).
            if (IsReal(a_slot) && !req.takeOver) {
                auto owner = ActorOf(a_slot);
                // NG fix (user: Serana taken over, voice switched to EvenToned, box unticked -> bugged): the NPC's OWN
                // voice decides (like the page's box, Snapshot moddedVoice) - its current one may already be the newly
                // picked voice from an earlier Apply, which skipped the give-back and left Serana with EvenToned
                RE::FormID ownVoice = 0;
                {
                    std::lock_guard lock(g_lock);
                    ownVoice = g_slots[a_slot].defaultVoice;
                }
                if (owner && Voice::IsFollowerVoice(Lookup<RE::BGSVoiceType>(ownVoice))) {
                    int freeSlot = -1;
                    {
                        std::lock_guard lock(g_lock);
                        for (int i = 0; i < g_lfCount; ++i) {
                            if (!g_slots[i].Listed()) {
                                freeSlot = i;
                                break;
                            }
                        }
                    }
                    auto slotActor = freeSlot >= 0 ? ActorOf(freeSlot) : nullptr;
                    if (!slotActor) {
                        SetNotice(std::format("All {} follower slots are in use - {} stays the follower.", g_lfCount, DisplayName(owner)), true);
                        return;
                    }
                    slotName = DisplayName(owner);
                    Out(std::format("{} is given back; follower slot {} gets its voice {:08X}", slotName, freeSlot + 1, req.voice));
                    TransferGear(owner, slotActor);
                    ResetSlot(a_slot);
                    {
                        std::lock_guard lock(g_lock);
                        g_slots[a_slot] = Slot{};
                        g_slots[a_slot].real = true;
                        g_slots[freeSlot].added = true;
                    }
                    a_slot = freeSlot;
                    gaveBack = true;
                    g_selectMoved = true;
                    g_selectRequest = freeSlot;
                }
            }
            auto actor = ActorOf(a_slot);
            if (!actor) {
                return;
            }
            bool        erinChanged = false;
            std::string oldErin;  // the Erin preset it had
            {
                std::lock_guard lock(g_lock);
                auto&           s = g_slots[a_slot];
                erinChanged = !s.erinPreset.empty() && s.erinPreset != req.erinPreset;
                oldErin = s.erinPreset;
                // taking over (user): the NPC gets the name typed for the follower as its nickname; the default
                // label "Follower <n>" (nothing typed) leaves its own name
                if (!req.name.empty() && !(takeOver && req.name == std::format("Follower {}", a_from + 1))) {
                    s.name = req.name;
                }
                if (!takeOver && Lookup<RE::BGSVoiceType>(req.voice)) {
                    s.voice = req.voice;  // taking over: the NPC keeps its own voice (NG 1.2: a real NPC's can be changed later)
                }
                if (Lookup<RE::TESRace>(req.race)) {
                    s.race = req.race;
                }
                s.preset = req.presetFile.substr(0, req.presetFile.size() - 6);  // the MCM's parsePreset
                s.headMesh = Files::HeadMeshFor(req.presetFile);
                s.erinPreset = req.erinPreset;
                if (req.keep) {
                    s.keep = true;
                    s.preSummon = req.summon;
                }
            }
            if (erinChanged) {
                ResetErin(actor, oldErin);  // NG: the old Erin preset's tints / skin / head-part positions / face shape off (another one or none now - e.g. not an Erin race any more)
            }
            // NG: the slot takes the preset's sex (from its head parts). (131, user: a female preset sometimes came out
            // male) unknown (a tie / unisex parts) = the picked voice's sex (its Female flag), only without a voice the
            // slot's current one - a male slot used to stay male.
            int sex = Files::PresetSex(req.presetFile);
            bool fromVoice = false;
            if (sex < 0) {
                if (auto v = Lookup<RE::BGSVoiceType>(req.voice)) {
                    sex = v->data.flags.all(RE::VOICE_TYPE_DATA::Flag::kFemale) ? 1 : 0;
                    fromVoice = true;
                    Out(std::format("{}: sex not clear from its head parts - {} like its voice {:08X}", req.presetFile, sex == 1 ? "female" : "male", req.voice));
                }
            }
            bool female = false;
            {
                std::lock_guard lock(g_lock);
                auto&           s = g_slots[a_slot];
                if (sex >= 0) {
                    s.female = sex == 1;
                }
                female = s.female;
            }
            ApplyBase(a_slot);
            // NG (user): Apply Settings also summons the follower (like Summon NPC) - right after the full apply
            // has finished (was a fixed Apply Delay + 1.5 s wait; user asked for faster). A disabled (dismissed)
            // follower is enabled first.
            auto start = [a_slot, summon = req.summon]() {
                if (auto a = ActorOf(a_slot); a && !IsReal(a_slot)) {
                    CheckRelationship(a);
                }
                if (!summon) {
                    // NG (user): a kept take-over without Pre Summon - applied where it is, not brought in
                    g_stayPut.insert(a_slot);
                    RefreshAppearance(a_slot, true);
                    return;
                }
                RefreshAppearance(a_slot, true, false, false, [a_slot]() {
                    // NG (user video 22-20-11: an Override follower 120 units away was still moved after the apply):
                    // a follower already shown next to the player stays where it is - only the usual lite pass
                    if (auto a = ActorOf(a_slot); a && !a->IsDisabled() && NextToPlayer(a)) {
                        Out(std::format("{} is already next to you - not summoned", DisplayName(a)));
                        ScheduleUpdate(a_slot, false, true);
                        return;
                    }
                    SummonUntilArrived(a_slot, 8);
                });
            };
            // NG (user): a preset applied with the wrong race could only be fixed with Remove (which
            // loses name, spells, stats...). Apply Settings' full pass now does Reset's appearance part first
            // (RefreshAppearance: clear the base NPC's RaceMenu preset, back to the slot's own race, wait),
            // then the picked race and preset as usual. Nothing else of the follower is reset.
            {
                std::lock_guard lock(g_lock);
                if (g_resetLook.size() < g_slots.size()) {
                    g_resetLook.resize(g_slots.size(), 0);
                    g_passes.resize(g_slots.size());
                }
                g_resetLook[a_slot] = 1;
            }
            if (actor->IsDisabled()) {
                auto chain = Papyrus::Chain::Make();
                chain->Then([actor](Papyrus::Done d) { return Papyrus::CallMethod(actor, "ObjectReference", "Enable", d, false); });
                chain->ThenDo([start]() { OnMain(start); });
                chain->Run();
            } else {
                start();
            }
            BuildLists();
            if (gaveBack) {
                SetNotice(std::format("{} was given back (own look and name); follower {} is now {} with {} and its voice.", slotName, a_slot + 1,
                    req.name.empty() ? DisplayName(actor) : req.name, req.presetFile));
                return;
            }
            if (switched) {
                SetNotice(std::format("{} was given back; {} (own voice and dialogue) is now {} with {}.{}", slotName, DefaultName(a_slot), DisplayName(actor),
                    req.presetFile, OwnFollowerWarning(actor, DefaultName(a_slot))));
                return;
            }
            if (takeOver) {
                SetNotice(std::format("{} (own voice and dialogue) is now {} with {} ({}); {} went back to storage.{}", DefaultName(a_slot), DisplayName(actor),
                    req.presetFile, female ? "female" : "male", slotName, OwnFollowerWarning(actor, DefaultName(a_slot))));
                return;
            }
            // NG (user, 137): no result line for a plain apply any more - the page shows a green "Applied"; the log keeps it
            Out(std::format("Applied {} to {} ({}{}).", req.presetFile, req.name.empty() ? DisplayName(actor) : req.name, female ? "female" : "male",
                sex < 0 ? ", sex not found in the preset - kept" : fromVoice ? ", sex not clear in the preset - taken from the voice" : ""));
            SetNotice({});
        });
    }

    void MoveOverride(int a_holder, int a_slot, ApplyRequest a_req)
    {
        OnMain([a_holder, a_slot, req = std::move(a_req)]() {
            ApplyRequest back;
            {
                std::lock_guard lock(g_lock);
                if (a_holder < 0 || a_holder >= static_cast<int>(g_slots.size()) || !g_slots[a_holder].real || !g_slots[a_holder].Active()) {
                    return;
                }
                const auto& h = g_slots[a_holder];
                back = { h.name, h.race, h.voice, h.preset + ".jslot", false };
                back.erinPreset = h.erinPreset;
            }
            Out(std::format("Override moves from {} to follower {}", back.name, a_slot + 1));
            Apply(a_holder, back);  // give back: the holder's follower goes to a free slot (voice only)
            auto take = req;
            take.takeOver = true;
            Apply(a_slot, take);  // waits for the give-back, then takes over
        });
    }

    void SetStyle(int a_slot, int a_style)
    {
        OnMain([a_slot, a_style]() {
            if (a_style < 0 || a_style >= kStyles || !g_styles[a_style]) {
                return;
            }
            {
                std::lock_guard lock(g_lock);
                g_slots[a_slot].style = g_styles[a_style]->GetFormID();
            }
            ApplyBase(a_slot);
            Out(std::format("Changed combatstyle for {}", g_slots[a_slot].name));
        });
    }

    void SetClass(int a_slot, RE::FormID a_class)
    {
        OnMain([a_slot, a_class]() {
            if (!Lookup<RE::TESClass>(a_class)) {
                return;
            }
            {
                std::lock_guard lock(g_lock);
                g_slots[a_slot].npcClass = a_class;
            }
            ApplyBase(a_slot);
            Out(std::format("Changed class for {}", g_slots[a_slot].name));
        });
    }

    void Summon(int a_slot)
    {
        OnMain([a_slot]() { SummonTo(ActorOf(a_slot), RE::PlayerCharacter::GetSingleton()); });
    }

    // NG (user): the Open Inventory hotkey - the actor ticked in Nearby Actors (Menu: a new console selection or a new
    // actor looked at is ticked first, see Menu::UpdatePick; user video 07-58-11: Vicky ticked but Ciel under the
    // crosshair opened Ciel's). An NPC's inventory opens like a follower's trade window (Papyrus
    // Actor.OpenInventory(true) - any NPC, take / give items); NG (user: "it should also work on the player") the player
    // ticked = the normal inventory (InventoryMenu). Not a missing / unloaded / dead NPC; a notification says why.
    // NG fix (user video 10-28-06: after Save Player Preset the camera still turned but the player could not walk;
    // opening + closing Modex freed the player). Found with Frida: the hotkey's key press also reached the game as
    // "Toggle POV", then our window took the input, so the game never saw the key go up. A held Toggle POV key =
    // PlayerControls data.fovSlideMode (the camera orbits, the player can't walk), and it stayed on. Movement controls,
    // input contexts and MovementHandler were all fine. Clearing fovSlideMode alone freed the player (tested live).
    // Called when one of our windows closes (main thread).
    void ResetPovHold()
    {
        OnMain([]() {
            auto pc = RE::PlayerControls::GetSingleton();
            if (pc && pc->data.fovSlideMode) {
                pc->data.fovSlideMode = false;
                logger::info("Toggle POV was still held after our window closed (its key release went to the window) - released");
            }
        });
    }

    // NG (user): the Summon hotkey. The follower selected in the pages (like the pages: an unlisted
    // selection falls back to the first listed follower); a notification says who comes or that none is set up.
    void SummonSelected()
    {
        OnMain([]() {
            if (!InGame()) {
                return;
            }
            int slot = -1;
            {
                std::lock_guard lock(g_lock);
                const int sel = g_snapSelected.load();
                if (sel >= 0 && sel < static_cast<int>(g_slots.size()) && g_slots[sel].Listed()) {
                    slot = sel;
                } else {
                    for (int i = 0; i < static_cast<int>(g_slots.size()); ++i) {
                        if (g_slots[i].Listed()) {
                            slot = i;
                            break;
                        }
                    }
                }
            }
            auto actor = slot >= 0 ? ActorOf(slot) : nullptr;
            if (!actor) {
                RE::SendHUDMessage::ShowHUDMessage("Lazy Followers: no follower to summon");
                return;
            }
            const auto text = std::format("Summoning {}", DisplayName(actor));
            Out(text);
            RE::SendHUDMessage::ShowHUDMessage(text.c_str());
            SummonTo(actor, RE::PlayerCharacter::GetSingleton());
        });
    }

    // NG (user: "put my follower back into storage, but not delete them"): unlike Remove (reset + storage) the slot
    // keeps everything - preset, name, voice, race, stats, spells, gear, Keep boxes. It is dismissed first (the
    // follower quest it is in: Skyrim's DialogueFollower / NFF, through its own DismissFollower - AddOwnDismiss),
    // then moved to the storage cell and disabled. Summon NPC / Apply Settings bring it back (they enable it).
    // Slot followers only - a taken-over real NPC lives in the world (Remove gives it back).
    void Store(int a_slot)
    {
        OnMain([a_slot]() {
            auto actor = ActorOf(a_slot);
            if (!actor || !InGame()) {
                return;
            }
            const auto name = DisplayName(actor);
            if (!actor->IsDisabled() && actor->Is3DLoaded()) {
                RememberWorn(a_slot, actor, true);  // (142) put back on when it is summoned again
            }
            if (IsReal(a_slot)) {
                // NG (user: "send her home but keep the button as Storage"): a taken-over NPC lives in the world (its own
                // quests / scenes) - no storage cell: dismissed in its own mod, sent to its own place, look / name /
                // gear kept (unlike Remove). Summon NPC brings it back.
                {
                    std::lock_guard lock(g_lock);
                    g_slots[a_slot].home = true;  // (141b) no Storage button until Summon NPC brings it back
                }
                WwmUnregister(actor->GetFormID());
                auto        chain = Papyrus::Chain::Make();
                DismissCall used{ nullptr, {}, 0, {} };
                // (user: "fix both") NFF's dismiss swaps the outfit (SwitchDismiss -> switchOutfit: blank outfit, then the
                // one it saved at the recruit) - the outfit she has now and what she wears go back on right after it
                auto npc = actor->GetActorBase();
                auto outfit = npc ? npc->defaultOutfit : nullptr;
                AddOwnDismiss(*chain, actor, true, &used);
                {
                    std::lock_guard lock(g_lock);
                    auto&           s = g_slots[a_slot];
                    s.rejoinKind = 0;
                    s.rejoinQuest = 0;
                    s.rejoinScript.clear();
                    s.rejoinAlias.clear();
                    if (used.quest && used.params == 99) {
                        s.rejoinKind = 1;
                    } else if (used.quest && Papyrus::HasFunction(used.script, "SetFollower")) {
                        s.rejoinKind = 2;
                        s.rejoinAlias = used.alias;
                    }
                    if (s.rejoinKind) {
                        s.rejoinQuest = used.quest->GetFormID();
                        s.rejoinScript = used.script;
                    }
                }
                chain->ThenDo([actor, name]() { OnMain([actor, name]() { Out(std::format("{} - after its dismiss: {}", name, WornLog(actor))); }); });  // diagnostics (gear)
                chain->Then([actor, outfit, name](Papyrus::Done d) {
                    auto n = actor->GetActorBase();
                    if (!outfit || !n || n->defaultOutfit == outfit) {
                        return false;
                    }
                    Out(std::format("{} - its dismiss changed the outfit: {:08X} set back", name, outfit->GetFormID()));
                    return Papyrus::CallMethod(actor, "Actor", "SetOutfit", d, outfit, false);
                });
                chain->Then([a_slot, actor](Papyrus::Done d) {  // on the main thread, finished before the move home
                    OnMain([a_slot, actor, d]() {
                        if (actor->Is3DLoaded() && !actor->IsDisabled()) {
                            Redress(a_slot);                    // what she wore before the dismiss
                            RememberWorn(a_slot, actor, true);  // and again for the summon (Redress used the list up)
                        }
                        d(Papyrus::Variable{});
                    });
                    return true;
                });
                chain->Then([actor](Papyrus::Done d) { return Papyrus::CallMethod(actor, "ObjectReference", "MoveToMyEditorLocation", d); });
                chain->ThenDo([actor, name]() {
                    OnMain([actor, name]() {
                        Out(std::format("{} sent home (taken over - look and settings kept); {}", name, FollowState(actor)));
                        // a follower system we could not dismiss her from (one we do not know) may bring her back
                        const bool follows = actor->IsPlayerTeammate() || (g_followerFaction && actor->GetFactionRank(g_followerFaction, false) >= 0);
                        if (const auto quests = AliasQuests(actor); follows && !quests.empty()) {
                            Out(std::format("{} may still follow you - still held by {}", name, quests));
                            SetNotice(std::format("{} may still follow you: still held by {} - dismiss in that mod's dialogue.", name, quests));
                        }
                    });
                });
                chain->Run();
                SetNotice(std::format("{} went home - everything kept (still taken over). Summon NPC brings it back.", name));
                return;
            }
            if (actor->IsDisabled()) {
                SetNotice(std::format("{} is already in storage.", name));
                return;
            }
            auto chain = Papyrus::Chain::Make();
            // stops following first (else a follow catch-up could bring it back). NG 1.5.6: NFF's own dismiss when NFF holds it -
            // NFF keeps its followers in its own aliases (recruited there by "Follow me" / Import; 183: no longer by Summon)
            AddOwnDismiss(*chain, actor, true);
            chain->ThenDo([actor, name]() { OnMain([actor, name]() { Out(std::format("{} - after its dismiss: {}", name, WornLog(actor))); }); });  // diagnostics (gear)
            if (g_marker) {
                chain->Then([actor](Papyrus::Done d) { return Papyrus::CallMethod(actor, "ObjectReference", "MoveTo", d, g_marker, 0.0f, 0.0f, 0.0f, true); });
            }
            chain->Then([actor](Papyrus::Done d) { return Papyrus::CallMethod(actor, "ObjectReference", "Disable", d, false); });
            chain->ThenDo([actor, name]() { OnMain([actor, name]() { Out(std::format("{} sent to storage (settings kept), {}", name, WornLog(actor))); }); });
            chain->Run();
            SetNotice(std::format("{} went to storage - everything kept. Summon NPC brings it back.", name));
        });
    }

    void StoreSelected()
    {
        OnMain([]() {
            if (!InGame()) {
                return;
            }
            int slot = -1;
            if (auto ref = g_crosshair.get(); ref) {  // the slot follower you look at right now
                if (auto a = ref->As<RE::Actor>()) {
                    if (const int s = SlotOfActor(a); s >= 0) {
                        slot = s;  // (134b) a taken-over NPC too: it is sent home (Store)
                    }
                }
            }
            if (slot < 0) {
                std::lock_guard lock(g_lock);
                const int sel = g_snapSelected.load();
                if (sel >= 0 && sel < static_cast<int>(g_slots.size()) && g_slots[sel].Active()) {
                    slot = sel;
                }
            }
            auto actor = slot >= 0 ? ActorOf(slot) : nullptr;
            if (!actor) {
                RE::SendHUDMessage::ShowHUDMessage("Lazy Followers: look at a follower (or select one on the Followers page) to store it");
                return;
            }
            RE::SendHUDMessage::ShowHUDMessage(std::format("{} goes {}", DisplayName(actor), IsReal(slot) ? "home" : "to storage").c_str());
            Store(slot);
        });
    }

    void TeleportTo(int a_slot)
    {
        OnMain([a_slot]() {
            auto actor = ActorOf(a_slot);
            auto player = RE::PlayerCharacter::GetSingleton();
            if (actor && player) {
                Papyrus::CallMethod(player, "ObjectReference", "MoveTo", {}, static_cast<RE::TESObjectREFR*>(actor), 0.0f, 0.0f, 0.0f, true);
            }
        });
    }

    // The actor script's dismissMe: reset, move to the storage cell marker, disable.
    void Dismiss(int a_slot)
    {
        OnMain([a_slot]() {
            auto actor = ActorOf(a_slot);
            if (IsReal(a_slot)) {
                // NG 1.2: a real NPC: own look and name back, entry freed; it stays where it is (no storage)
                ResetSlot(a_slot);
                {
                    std::lock_guard lock(g_lock);
                    g_slots[a_slot] = Slot{};
                    g_slots[a_slot].real = true;
                }
                BuildLists();
                SetNotice(std::format("{} was removed from the list (own look and name back, sent to its own place).", actor ? DisplayName(actor) : std::string("The NPC")));
                return;
            }
            if (!actor) {
                return;
            }
            StoreSlot(a_slot);
            BuildLists();
            SetNotice(std::format("{} was removed (reset and sent back to storage).", DisplayName(actor)));
        });
    }

    // The MCM's copyKit, NG (user: "it doesn't put it on the actor, and only copies equipped gear"): every item of the
    // player's inventory -> follower (playable, named, not gold or quest items; topped up to the player's count, so
    // pressing it again adds nothing new), added at once on the main thread; with Auto Equip on (Actions; the user's
    // was off - why nothing was put on) the follower then takes off what it wore and puts on the player's worn armor +
    // weapons (left-hand weapon / shield in the left hand). Items are copied as their base form: enchantments /
    // tempering made by the player are not.
    void CopyKit(int a_slot)
    {
        OnMain([a_slot]() {
            auto actor = ActorOf(a_slot);
            auto player = RE::PlayerCharacter::GetSingleton();
            if (!actor || !player) {
                return;
            }
            auto       have = actor->GetInventoryCounts();
            const bool withWorn = IncludeEquipment();
            const auto wornList = WornGear(player);
            int        copied = 0;
            int        skipped = 0;
            for (auto& [item, data] : player->GetInventory()) {
                const auto count = data.first;
                if (!item || count <= 0 || item->IsGold()) {
                    continue;
                }
                if (!withWorn && std::find(wornList.begin(), wornList.end(), item) != wornList.end()) {
                    continue;  // Include Equipment off: what you wear stays yours alone
                }
                if (!item->GetPlayable() || !item->GetName() || !*item->GetName() || (data.second && data.second->IsQuestObject())) {
                    ++skipped;
                    continue;
                }
                const auto add = count - (have.contains(item) ? have[item] : 0);
                if (add > 0) {
                    actor->AddObjectToContainer(item, nullptr, add, nullptr);
                    copied += add;
                }
            }
            // Auto Equip: worn gear on - UnequipAll first, then each worn item of the player (now in the follower's inventory)
            auto leftObj = player->GetEquippedObject(true);
            auto chain = Papyrus::Chain::Make();
            int  worn = 0;
            const bool equip = AutoEquip() && withWorn;  // nothing worn copied = nothing to put on
            if (equip) {
                chain->Then([actor](Papyrus::Done d) { return Papyrus::CallMethod(actor, "Actor", "UnequipAll", d); });
            }
            for (auto item : equip ? wornList : decltype(wornList){}) {
                if (!item->GetPlayable() || !item->GetName() || !*item->GetName()) {
                    continue;
                }
                const std::int32_t hand = item == leftObj ? 2 : 0;  // EquipItemEx slot: 2 = left hand, 0 = default
                chain->Then([actor, item, hand](Papyrus::Done d) {
                    return Papyrus::CallMethod(actor, "Actor", "EquipItemEx", d, static_cast<RE::TESForm*>(item), hand, false, true);
                });
                ++worn;
            }
            chain->Run();
            Out(std::format("CopyKit: {} items copied to {}, {} worn items put on, {} skipped (non playable / unnamed / quest)", copied,
                DisplayName(actor), worn, skipped));
            SetNotice(equip ? std::format("Copied {} items to {} and put on your {} worn items.", copied, DisplayName(actor), worn)
                                  : std::format("Copied {} items to {}{}.", copied, DisplayName(actor),
                                        withWorn ? " (tick Auto Equip to also put your worn gear on)" : " (not what you wear - Include Equipment is off)"));
        });
    }

    void RefreshAll()
    {
        OnMain([]() {
            int n = 0;
            for (int i = 0; i < static_cast<int>(g_actors.size()); ++i) {
                bool active = false;
                {
                    std::lock_guard lock(g_lock);
                    active = g_slots[i].Active();
                }
                auto a = ActorOf(i);
                if (active && a && !a->IsDisabled()) {
                    // NG perf: followers far away (3D not loaded) get their full apply when they load
                    if (a->Is3DLoaded()) {
                        UpdateFollower(i, true);
                    } else {
                        g_fullOnLoad[i] = 1;
                    }
                    ++n;
                }
            }
            SetNotice(std::format("Full update started for {} followers (far away ones: when they load).", n));
        });
    }

    void SummonAll(bool a_notify)
    {
        OnMain([a_notify]() {
            if (!InGame()) {
                return;
            }
            int n = 0;
            for (int i = 0; i < static_cast<int>(g_actors.size()); ++i) {
                bool active = false;
                {
                    std::lock_guard lock(g_lock);
                    active = g_slots[i].Active();
                }
                auto a = ActorOf(i);
                if (active && a && !Following(a)) {
                    ApplyBase(i);
                    Out(std::format("Summoning {}", DisplayName(a)));
                    SummonTo(a, RE::PlayerCharacter::GetSingleton());
                    ++n;
                }
            }
            SetNotice(std::format("Summoned {} followers.", n));
            if (a_notify) {
                const auto text = n > 0 ? std::format("Lazy Followers: summoning {} followers", n) : std::string("Lazy Followers: no followers to summon");
                RE::SendHUDMessage::ShowHUDMessage(text.c_str());
            }
        });
    }

    // The MCM's setNPCTravel: every unassigned follower goes to Follower Goes on a Trip (startWander),
    // summoned first; stops when FGT says its slots are full.
    void SendTravel()
    {
        OnMain([]() {
            if (!g_fgtQuest) {
                SetNotice("Follower Goes on a Trip (FGT.esp) is not installed.", true);
                return;
            }
            auto chain = Papyrus::Chain::Make();
            auto full = std::make_shared<std::atomic<bool>>(false);
            for (int i = static_cast<int>(g_actors.size()) - 1; i >= 0; --i) {
                bool active = false;
                {
                    std::lock_guard lock(g_lock);
                    active = g_slots[i].Active() && !g_slots[i].real;  // real NPCs: their own AI, not sent on trips
                }
                auto actor = ActorOf(i);
                if (!active || !actor || Following(actor)) {
                    continue;
                }
                chain->Then([actor, full](Papyrus::Done d) {
                    if (full->load()) {
                        return false;
                    }
                    return Papyrus::CallMethod(g_fgtQuest, "FGTDialogueQuest", "startWander", [actor, full, d](const Papyrus::Variable& a_ok) {
                        if (a_ok.IsBool() && a_ok.GetBool()) {
                            Out(std::format("Travel sendoff for {}", DisplayName(actor)));
                            OnMain([actor]() { SummonTo(actor, RE::PlayerCharacter::GetSingleton()); });
                        } else {
                            Out(std::format("Travel sendoff for {} failed. All NPC slots full", DisplayName(actor)));
                            *full = true;
                        }
                        d(a_ok);
                    }, static_cast<RE::Actor*>(actor));
                });
            }
            chain->Run();
            SetNotice("Sending followers on a trip...");
        });
    }

    void ToggleSpell(int a_slot, RE::FormID a_spell)
    {
        OnMain([a_slot, a_spell]() {
            auto actor = ActorOf(a_slot);
            auto sp = Lookup<RE::SpellItem>(a_spell);
            if (!actor || !sp) {
                return;
            }
            bool had = false;
            {
                std::lock_guard lock(g_lock);
                auto&           list = g_slots[a_slot].spells;
                auto            it = std::find(list.begin(), list.end(), a_spell);
                had = it != list.end();
                if (had) {
                    list.erase(it);
                }
            }
            if (had) {
                actor->RemoveSpell(sp);
                Out(std::format("Removed spell {}", sp->GetName()));
            } else {
                AddSlotSpell(a_slot, sp);
                Out(std::format("Added spell {}", sp->GetName()));
            }
        });
    }

    void SetStat(int a_slot, const char* a_avName, float a_value)
    {
        std::string av = a_avName;
        OnMain([a_slot, av, a_value]() {
            auto actor = ActorOf(a_slot);
            if (!actor) {
                return;
            }
            {
                std::lock_guard lock(g_lock);
                auto&           d = g_slots[a_slot].statDefaults;
                if (!d.contains(av)) {
                    d[av] = actor->AsActorValueOwner()->GetPermanentActorValue(StatAV(av));  // the value before (Reset), without damage
                }
            }
            Papyrus::CallMethod(actor, "Actor", "ForceActorValue", {}, RE::BSFixedString(av), a_value);
        });
    }

    void ResetStat(int a_slot, const char* a_avName)
    {
        std::string av = a_avName;
        OnMain([a_slot, av]() { RestoreStats(a_slot, av); });
    }

    void ResetAllStats(int a_slot)
    {
        OnMain([a_slot]() {
            RestoreStats(a_slot);
            SetNotice("Stats and skills are back to their values before you changed them.");
        });
    }

    void LoadAllSpells()
    {
        OnMain([]() {
            const auto before = CurrentLists()->spells.size();
            {
                std::lock_guard lock(g_lock);
                g_allSpells = true;
            }
            BuildLists();
            SetNotice(std::format("Added {} spells.", CurrentLists()->spells.size() - before));
        });
    }
}
