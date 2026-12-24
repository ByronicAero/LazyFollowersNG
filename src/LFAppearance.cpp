// LFAppearance - a follower's look (split from LF.cpp): the appearance passes (one per follower at a time),
// name / sex / hair / skin / base NPC, the RaceMenu preset and its face tint, the Erin race preset, the
// player's face refresh, Mu Dynamic NPC Replacer checks, spells / stats, and a real NPC's own head data.

#include "LFInternal.h"
#include "Status.h"

namespace LF::detail
{
    std::vector<PassState> g_passes;     // per slot
    std::vector<std::uint8_t> g_resetLook;  // per slot: next full pass first clears the preset (Apply Settings)
    std::vector<std::chrono::steady_clock::time_point> g_freshUntil;  // per slot: a full apply just finished on the loaded actor - lite passes until then skip the reload
    std::vector<std::uint8_t> g_loadWait;  // per slot (g_lock): after a load its 3D was not there yet - WaitForLoad polls (109)
    std::vector<std::chrono::steady_clock::time_point> g_loadedAt;  // per slot (g_lock): when its 3D last loaded (3D-load event) (145i)

    // A chain step that waits a_seconds (main-thread timer), then lets the chain go on.
    Papyrus::Chain::Step WaitStep(float a_seconds)
    {
        return [a_seconds](Papyrus::Done a_done) {
            After(a_seconds, [a_done]() { a_done(Papyrus::Variable{}); });
            return true;
        };
    }

    // Waits until a_actor's 3D is there (checked every 0.25 s, a_tries times at most), then reports to a_done.
    // Does not wait for an actor that is disabled or in a cell that is not loaded (storage).
    void WaitLoaded(RE::Actor* a_actor, int a_tries, Papyrus::Done a_done)
    {
        auto cell = a_actor->GetParentCell();
        if (a_tries <= 0 || a_actor->Is3DLoaded() || a_actor->IsDisabled() || !cell || !cell->IsAttached()) {
            a_done(Papyrus::Variable{});
            return;
        }
        After(0.25f, [a_actor, a_tries, a_done]() { WaitLoaded(a_actor, a_tries - 1, a_done); });
    }

    // NG (user): Mu Dynamic NPC Replacer adds its keyword MuDynamicNPCReplacer (MuDynamicNPCReplacer.esp
    // 0xFFE) to the base NPC it changed when its config lists that keyword (REA: ApplyActorData1 adds the
    // preset's keywords to TESNPC's keyword form). Such a follower's look is Mu Dynamic's: we leave its
    // race, RaceMenu preset and sex alone (our ClearPreset / SetRace / LoadCharacterEx wiped it).
    // NG 1.2 (user log 2026-11-11 10:35: Mu put its keyword on the real Sofia right after she got Ciel's preset -
    // its config matched her new look / name - and Remove then left her look alone): a real NPC entry is never
    // left to Mu.
    bool MuManaged(RE::Actor* a_actor)
    {
        if (const int slot = SlotOfActor(a_actor); slot >= 0 && IsReal(slot)) {
            return false;
        }
        static RE::BGSKeyword* const kw = []() -> RE::BGSKeyword* {
            auto dh = RE::TESDataHandler::GetSingleton();
            return dh && dh->LookupModByName("MuDynamicNPCReplacer.esp") ? dh->LookupForm<RE::BGSKeyword>(0xFFE, "MuDynamicNPCReplacer.esp") : nullptr;
        }();
        auto npc = a_actor ? a_actor->GetActorBase() : nullptr;
        return kw && npc && npc->HasKeyword(kw);
    }

    // NG (user crash 2026-11-12, Sofia + Ciel_Erin): Mu Dynamic NPC Replacer also changes a_owner's look - its
    // config targets the NPC (Files::MuReplacerConfig) or its keyword is already on the base. Two mods putting
    // presets on one NPC crashed the game, so a take-over is refused with a notice saying what to delete.
    // "" = no conflict.
    std::string MuConflict(RE::Actor* a_owner)
    {
        auto npc = a_owner ? a_owner->GetActorBase() : nullptr;
        auto file = npc ? npc->GetFile(0) : nullptr;
        if (!npc || !file) {
            return {};
        }
        const std::uint32_t local = file->IsLight() ? (npc->GetFormID() & 0xFFF) : (npc->GetFormID() & 0xFFFFFF);
        if (auto cfg = Files::MuReplacerConfig(file->fileName, local); !cfg.empty()) {
            return std::format("{} has a Mu Dynamic NPC Replacer config ({}) - delete it first (MO2: the Overwrite folder,\n"
                               "SKSE/Plugins/MuDynamicNPCReplacer), then load the game again. Two mods changing one NPC's look can crash the game.",
                DisplayName(a_owner), cfg);
        }
        static RE::BGSKeyword* const kw = []() -> RE::BGSKeyword* {
            auto dh = RE::TESDataHandler::GetSingleton();
            return dh && dh->LookupModByName("MuDynamicNPCReplacer.esp") ? dh->LookupForm<RE::BGSKeyword>(0xFFE, "MuDynamicNPCReplacer.esp") : nullptr;
        }();
        if (kw && npc->HasKeyword(kw)) {
            return std::format("{} is changed by Mu Dynamic NPC Replacer - remove it there (its config / preset) first,\n"
                               "then load the game again. Two mods changing one NPC's look can crash the game.",
                DisplayName(a_owner));
        }
        return {};
    }

    std::atomic<unsigned> g_playerFaceTicket{ 0 };

    // RaceMenu side effect (old mod too): after a preset is loaded on a follower the PLAYER's face can lose
    // its textures until "showracemenu". Same refresh here: the player's tint masks (SKSE
    // Game.UpdateTintMaskColors) + new head (Actor.RegenerateHead) + 3D update (RaceMenu re-applies overlays).
    // Several requests close together (Summon All) = one refresh 1 s after the last.
    void RefreshPlayerFace()
    {
        const unsigned ticket = ++g_playerFaceTicket;
        After(1.0f, [ticket]() {
            auto player = RE::PlayerCharacter::GetSingleton();
            if (ticket != g_playerFaceTicket.load() || !player) {
                return;
            }
            auto chain = Papyrus::Chain::Make();
            // Test 1 (tint masks + 3D update only) did not fix it: also regenerate the head (SKSE
            // Actor.RegenerateHead = new FaceGen head + tint texture, what opening RaceMenu does).
            chain->Then([](Papyrus::Done d) { return Papyrus::CallStatic("Game", "UpdateTintMaskColors", d); });
            chain->Then([player](Papyrus::Done d) { return Papyrus::CallMethod(player, "Actor", "RegenerateHead", d); });
            chain->Then([player](Papyrus::Done d) { return Papyrus::CallMethod(player, "Actor", "QueueNiNodeUpdate", d); });
            chain->ThenDo([]() { logger::info("Player face refreshed (tint masks + head regenerated + 3D update)"); });
            chain->Run();
        });
    }

    // The slot's name on the base NPC + the reference's display name (the scripts' checkmyPresetName).
    // The game drops it again (SetRace / packages - the old script re-set it in OnPackageStart), so this
    // also runs after every preset apply and when a follower's package starts.
    // a_ref = false: base NPC only (while a save is being reverted the references are not ready).
    void ApplyName(int a_slot, bool a_ref)
    {
        auto actor = ActorOf(a_slot);
        auto npc = actor ? actor->GetActorBase() : nullptr;
        if (!npc) {
            return;
        }
        std::string name;
        {
            std::lock_guard lock(g_lock);
            const auto&     s = g_slots[a_slot];
            if (s.real && !s.Active()) {
                return;  // NG 1.2: a real NPC without preset keeps its own name (Remove restores it, RestoreRealBase)
            }
            name = s.Active() && !s.name.empty() ? s.name : s.defaultName;
        }
        if (name != npc->GetName()) {
            npc->fullName = name;
        }
        if (a_ref) {
            // The reference needs its own display name (ExtraTextDisplayData) like the script's
            // SetDisplayName gave it; the base name alone was not enough for the crosshair "Talk" text.
            // Set through SKSE's Papyrus SetDisplayName (the game's own rename); C++ fallback when the
            // VM can't be called (loading: straight to the fallback, no "not called" warning - 1.5.5).
            // Unused slots are left alone unless they still show an old follower name (after Dismiss).
            const char* shown = actor->GetDisplayFullName();
            const bool  own = actor->extraList.HasType(RE::ExtraDataType::kTextDisplayData);
            bool        active = false;
            {
                std::lock_guard lock(g_lock);
                active = g_slots[a_slot].Active();
            }
            const bool differs = !shown || name != shown;
            if (active ? (!own || differs) : (own && differs)) {
                if (!Papyrus::GameReady() ||
                    !Papyrus::CallMethod(actor, "ObjectReference", "SetDisplayName", {}, RE::BSFixedString(name), true)) {
                    actor->SetDisplayName(name, true);
                }
            }
        }
    }

    // The slot's sex on its base NPC (NG: any slot can be male or female). Not in the save; the next 3D
    // load / preset apply (LoadCharacterEx resets the 3D) builds the body with it.
    void ApplySex(int a_slot)
    {
        auto actor = ActorOf(a_slot);
        auto npc = actor ? actor->GetActorBase() : nullptr;
        if (!npc || MuManaged(actor)) {
            return;  // Mu Dynamic NPC Replacer sets the sex of its NPCs
        }
        bool female = false;
        {
            std::lock_guard lock(g_lock);
            const auto&     s = g_slots[a_slot];
            female = s.Active() ? s.female : s.defaultFemale;
        }
        if (npc->IsFemale() != female) {
            if (female) {
                npc->actorData.actorBaseFlags.set(RE::ACTOR_BASE_DATA::Flag::kFemale);
            } else {
                npc->actorData.actorBaseFlags.reset(RE::ACTOR_BASE_DATA::Flag::kFemale);
            }
        }
    }

    // NG 1.2 (user: a modded voice, e.g. JJSofiaVoiceType, and the follower has no "Talk" at all).
    // Follower dialogue (vanilla, RDO...) is only offered to voice types in voice-type form lists
    // (GetIsVoiceType <list>, e.g. Skyrim.esm VoicesFollowerAll 0C78E7); a custom voice is in none. Such a
    // voice is added to every form list that holds FemaleEvenToned (13ADD) / MaleEvenToned (13AD2), so the
    // follower gets EvenToned's dialogue (lines without audio of that voice show subtitles only). Form-list
    // additions are not saved by us: done again after every load (g_dialogueVoices is cleared then).
    // Every voice not in VoicesFollowerAll, base-game ones too (FemaleChild...). (114) limited this to modded voices
    // (it gave a doubled "Follow me. I need your help." with RDO's own FemaleChild line), but that took dialogue
    // away - reverted (user, 2026-11-20): the doubled recruit line is accepted.
    std::unordered_set<RE::FormID> g_dialogueVoices;  // main thread: voices already handled this load

    std::unordered_set<RE::FormID> g_ownFollowerVoices;  // (186) VoicesFollowerAll as the plugins define it (KeepFollowerVoices)

    // (186) kDataLoaded, before a save or script can add to it (the game's AddForm uses the same array as the plugins'
    // members, so later they can't be told apart): the voices VoicesFollowerAll has from the plugins.
    void KeepFollowerVoices()
    {
        g_ownFollowerVoices.clear();
        if (auto all = Lookup<RE::BGSListForm>(0x0C78E7)) {
            for (auto f : all->forms) {
                if (f) {
                    g_ownFollowerVoices.insert(f->GetFormID());
                }
            }
        }
    }

    // (186) A dialogue mod has follower lines for a_voice: it is in RDO's aaa_RDOVoicesFollowerAll or NFF's nwsFFvoicesFollower.
    bool DialogueModHandles(RE::BGSVoiceType* a_voice)
    {
        auto       dh = RE::TESDataHandler::GetSingleton();
        const auto in = [&](RE::FormID a_id, std::string_view a_file) {
            auto list = dh ? dh->LookupForm<RE::BGSListForm>(a_id, a_file) : nullptr;
            return list && list->HasForm(a_voice);
        };
        return in(0x11767C, "Relationship Dialogue Overhaul.esp") || in(0x28E719, kNffFile);
    }

    void GiveFollowerDialogue(RE::BGSVoiceType* a_voice, bool a_female)
    {
        if (!a_voice || g_dialogueVoices.contains(a_voice->GetFormID())) {
            return;
        }
        g_dialogueVoices.insert(a_voice->GetFormID());
        auto all = Lookup<RE::BGSListForm>(0x0C78E7);  // VoicesFollowerAll
        auto tmpl = Lookup<RE::BGSVoiceType>(a_female ? 0x013ADD : 0x013AD2);
        auto dh = RE::TESDataHandler::GetSingleton();
        if (!all || !tmpl || !dh) {
            return;
        }
        // A voice in VoicesFollowerAll has follower dialogue: nothing is added - when a plugin put it there, or a dialogue
        // mod handles it (177: FemaleNord with RDO + NFF; adding it to the EvenToned-only lists broke its lines).
        // (186, user video 2026-12-21, 1.5.97 without either: FemaleNord speaks but no talk menu) else it only got into that
        // one list at runtime (Unofficial Patch, USKPRetroactive133), while the follower topics ask for
        // VoicesFollowerNeutral / Rough / Orc: it still needs the other lists.
        if (all->HasForm(a_voice)) {
            if (g_ownFollowerVoices.contains(a_voice->GetFormID()) || DialogueModHandles(a_voice)) {
                Out(std::format("Voice {:08X}: has follower dialogue already - no voice lists changed", a_voice->GetFormID()));
                return;
            }
            Out(std::format("Voice {:08X}: in VoicesFollowerAll only since the game started - the other lists are added", a_voice->GetFormID()));
        }
        int n = 0;
        for (auto list : dh->GetFormArray<RE::BGSListForm>()) {
            // (133, user video 18-24-57: Sofia's voice in Female Voice) not Lazy Followers' own Female / Male Voices
            // lists - they hold FemaleEvenToned too, and an addition stays in the save
            if (list == g_femaleVoicesList || list == g_maleVoicesList) {
                continue;
            }
            if (list && list->HasForm(tmpl) && !list->HasForm(a_voice)) {
                list->AddForm(a_voice);
                ++n;
            }
        }
        Out(std::format("Voice {:08X}: added to {} voice lists like {} (follower dialogue)", a_voice->GetFormID(), n, a_female ? "FemaleEvenToned" : "MaleEvenToned"));
    }

    void ApplyRealSkin(int a_slot)
    {
        auto actor = ActorOf(a_slot);
        auto npc = actor ? actor->GetActorBase() : nullptr;
        if (!npc) {
            return;
        }
        RE::TESObjectARMO* skin = nullptr;
        {
            std::lock_guard lock(g_lock);
            const auto&     s = g_slots[a_slot];
            if (!s.real || !s.Active()) {
                return;  // its own skin comes back with RestoreRealHead (while its head is not shown)
            }
            skin = nullptr;
        }
        if (npc->skin != skin) {
            npc->skin = skin;
        }
        npc->defaultOutfit = nullptr;  // NG 1.2: it wears the follower's gear, the game must not dress it again
        // NG 1.2 (user: a real NPC must be as tall as the follower with the same preset): the slot NPCs' height
        // (LazyFollowers.esp NAM6, 1.0 on all 100) instead of its own (Sofia: 1.03); race and preset scale do the
        // rest as on the slot. Its own height comes back with RestoreHeadData (Remove / another save).
        npc->height = kSlotHeight;
    }

    // NG 1.2 (user: black hair on followers like Ciel): the preset's hair colour (.jslot actor.hairColor) is set by
    // us on the base NPC - one colour form per follower (a real NPC kept its own colour form, head-mesh presets
    // shared RaceMenu's one) - and on the shown hair after every preset pass (a_shown). Base NPC edit, not saved:
    // set again by every ApplyBase. No preset: a slot's own colour back (real NPCs: RestoreHeadData).
    std::unordered_map<int, RE::BGSColorForm*> g_hairForms;  // main thread: slot -> its colour form


    void ApplyPresetHair(int a_slot, bool a_shown)
    {
        auto actor = ActorOf(a_slot);
        auto npc = actor ? actor->GetActorBase() : nullptr;
        if (!npc) {
            return;
        }
        std::string preset;
        {
            std::lock_guard lock(g_lock);
            const auto&     s = g_slots[a_slot];
            if (!s.Active()) {
                if (!s.real && npc->headRelatedData) {
                    npc->SetHairColor(Lookup<RE::BGSColorForm>(s.defaultHair));
                }
                return;
            }
            preset = s.preset;
        }
        if (const auto edited = AskEditedLook(a_slot, false); !edited.look.empty()) {
            preset = edited.look;
        }
        const auto color = Files::PresetHairColor(preset + ".jslot");
        if (!color) {
            return;
        }
        auto& form = g_hairForms[a_slot];
        if (!form) {
            if (auto factory = RE::IFormFactory::GetConcreteFormFactoryByType<RE::BGSColorForm>()) {
                form = factory->Create();
            }
        }
        if (!form) {
            return;
        }
        form->color = RE::Color(static_cast<std::uint8_t>(*color >> 16), static_cast<std::uint8_t>(*color >> 8), static_cast<std::uint8_t>(*color), 0);
        if (!npc->headRelatedData || npc->headRelatedData->hairColor != form) {
            npc->SetHairColor(form);
        }
        if (a_shown && actor->Is3DLoaded()) {
            actor->UpdateHairColor();
        }
    }

    // The message to ShowRaceMenu NPC; same layout in its RealMenu.cpp.
    struct EditedLookQuery
    {
        std::uint32_t version = 1;
        RE::FormID    ref = 0;
        const char*   preset = nullptr;
        const char*   erinPreset = nullptr;
        RE::FormID    slotRace = 0;
        bool          apply = false;
        bool          mine = false;      // answers from here on
        RE::FormID    race = 0;
        RE::FormID    originalRace = 0;  // not 0: the slot holds the edited race, this is the one from before
        char          look[260]{};
        char          erin[260]{};
    };

    EditedLook AskEditedLook(int a_slot, bool a_apply)
    {
        EditedLook  out;
        std::string preset, erin, name;
        EditedLookQuery query;
        if (!HasShowRaceMenuNPC()) {
            return out;  // nobody to ask (SKSE would log a warning each time)
        }
        {
            std::lock_guard lock(g_lock);
            const auto&     s = g_slots[a_slot];
            if (!s.Active() || s.ref == 0) {
                return out;
            }
            preset = s.preset;
            erin = s.erinPreset;
            name = s.name;
            query.ref = s.ref;
            query.slotRace = s.race;
        }
        query.preset = preset.c_str();
        query.erinPreset = erin.c_str();
        query.apply = a_apply;
        constexpr std::uint32_t kLook = 'LFLK';
        SKSE::GetMessagingInterface()->Dispatch(kLook, &query, sizeof(query), "ShowRaceMenu NPC");
        query.look[sizeof(query.look) - 1] = query.erin[sizeof(query.erin) - 1] = 0;
        out.mine = query.mine;
        out.look = query.look;
        out.erin = query.erin;
        out.race = Lookup<RE::TESRace>(query.race) ? query.race : 0;
        if (query.originalRace && Lookup<RE::TESRace>(query.originalRace)) {
            std::lock_guard lock(g_lock);
            if (auto& s = g_slots[a_slot]; s.race == query.slotRace) {
                s.race = query.originalRace;
                logger::info("{} - the slot's race is the original one again: {:08X} -> {:08X} (ShowRaceMenu NPC keeps the edited one)", name,
                    query.slotRace, query.originalRace);
            }
        }
        return out;
    }

    // Name, voice, combat style, class on the base NPC (the scripts' checkmyPresetName / checkMyVoice /
    // SetCombatStyle / SetClass) and the sex (NG). None of these are in the save.
    void ApplyBase(int a_slot, bool a_ref)
    {
        auto actor = ActorOf(a_slot);
        auto npc = actor ? actor->GetActorBase() : nullptr;
        if (!npc) {
            return;
        }
        Slot s;
        {
            std::lock_guard lock(g_lock);
            s = g_slots[a_slot];
        }
        ApplyName(a_slot, a_ref);
        ApplySex(a_slot);
        ApplyPresetHair(a_slot, false);
        if (s.real) {
            ApplyRealSkin(a_slot);
            // NG 1.2 (user): a real NPC's voice can be changed too
            if (auto v = Lookup<RE::BGSVoiceType>(s.Active() ? s.voice : s.defaultVoice)) {
                npc->voiceType = v;
            }
            // NG (user: "the user loses the ability to add skill, class, etc. on the Override follower"): combat style
            // and class like a slot's (Behaviour section); its own ones until one is picked and again when given back
            if (auto cs = Lookup<RE::TESCombatStyle>(s.Active() && g_stylesEnabled ? s.style : s.defaultStyle)) {
                npc->combatStyle = cs;
            }
            if (auto c = Lookup<RE::TESClass>(s.Active() && g_classesEnabled ? s.npcClass : s.defaultClass)) {
                npc->npcClass = c;
            }
            return;
        }
        if (auto v = Lookup<RE::BGSVoiceType>(s.Active() ? s.voice : s.defaultVoice)) {
            npc->voiceType = v;
            if (s.Active()) {
                GiveFollowerDialogue(v, s.female);
                Voice::Prepare(v);  // NG 1.2: its mod's lines, swapped in by Voice's hook
            }
        }
        if (auto cs = Lookup<RE::TESCombatStyle>(s.Active() && g_stylesEnabled ? s.style : s.defaultStyle)) {
            npc->combatStyle = cs;
        }
        if (auto c = Lookup<RE::TESClass>(s.Active() && g_classesEnabled ? s.npcClass : s.defaultClass)) {
            npc->npcClass = c;
        }
    }

    // The scripts' checkRelationship: relationship rank with the player at least 3 (ally).
    void CheckRelationship(RE::Actor* a_actor)
    {
        auto player = RE::PlayerCharacter::GetSingleton();
        Papyrus::CallMethod(a_actor, "Actor", "GetRelationshipRank", [a_actor, player](const Papyrus::Variable& a_rank) {
            if (a_rank.IsInt() && a_rank.GetSInt() < 3) {
                Papyrus::CallMethod(a_actor, "Actor", "SetRelationshipRank", {}, static_cast<RE::Actor*>(player), std::int32_t(3));
            }
        }, static_cast<RE::Actor*>(player));
    }

    // 1.5.5 (user): RaceMenu's preset loaders (CharGen.LoadCharacterEx / LoadExternalCharacterEx /
    // LoadCharacterPresetEx) return false when the .jslot could not be read (missing / broken). Wraps a chain
    // step's Done: a warning then (Plugin Status), and the chain goes on as before. a_ok: set to whether it loaded.
    Papyrus::Done PresetLoaded(Papyrus::Done a_done, std::string a_name, std::string a_preset, const char* a_fn, std::shared_ptr<std::atomic<bool>> a_ok)
    {
        return [d = std::move(a_done), name = std::move(a_name), preset = std::move(a_preset), a_fn, ok = std::move(a_ok)](const Papyrus::Variable& a_v) {
            *ok = !a_v.IsBool() || a_v.GetBool();
            if (a_v.IsBool() && !a_v.GetBool()) {
                logger::warn("{}: preset {} didn't load - the file is missing or damaged (RaceMenu {})", name, preset, a_fn);
            }
            d(a_v);
        };
    }

    // NG fix (user screenshot 2026-11-12: the taken-over Sofia had Ciel's face but no eye make-up / eyeliner).
    // A preset's tint layers (eyeliner, eye sockets, lips...) are the preset's tint .dds
    // (Textures\CharGen\Exported\<preset>.dds), which RaceMenu only puts on the face in its RegenerateHead hook
    // (PresetInterface::ApplyMappedPreset); on a real NPC the face kept another tint. Puts the .dds on the face
    // as a RaceMenu node override (texture 6 = tint, persistent: back on every 3D load, removed by Remove's
    // RemoveAllReferenceNodeOverrides). Main thread; a_done runs once in every case.
    void SetRealFaceTint(RE::Actor* a_actor, const std::string& a_preset, const std::string& a_name, Papyrus::Done a_done)
    {
        const std::string tint = "Textures\\CharGen\\Exported\\" + a_preset + ".dds";
        std::error_code   ec;
        auto              npc = a_actor->GetActorBase();
        auto              obj = a_actor->Is3DLoaded() ? a_actor->GetHeadPartObject(RE::BGSHeadPart::HeadPartType::kFace) : nullptr;
        const bool        file = std::filesystem::exists(std::filesystem::path("Data") / tint, ec);
        if (!file || !npc || !obj || obj->name.empty()) {
            if (!file) {
                // 1.5.5 (user): a warning (Plugin Status) - the preset's make-up / tint layers can't show
                logger::warn("{}: no make-up / face colours - the preset's tint file is missing (Data\\{})", a_name, tint);
            } else {
                Out(std::format("{} - face tint not set (no loaded face)", a_name));  // normal while far away
            }
            a_done(Papyrus::Variable{});
            return;
        }
        std::string shown = "none";
        if (auto geo = obj->AsGeometry()) {
            auto prop = geo->GetGeometryRuntimeData().shaderProperty.get();
            auto shader = prop ? netimmerse_cast<RE::BSLightingShaderProperty*>(prop) : nullptr;
            auto mat = shader ? shader->material : nullptr;
            if (mat && mat->GetFeature() == RE::BSShaderMaterial::Feature::kFaceGen) {
                if (auto t = static_cast<RE::BSLightingShaderMaterialFacegen*>(mat)->tintTexture.get(); t && !t->name.empty()) {
                    shown = t->name.c_str();
                }
            }
        }
        Out(std::format("{} - face tint {} -> {} (face {})", a_name, shown, tint, obj->name.c_str()));
        if (!Papyrus::CallStatic("NiOverride", "AddNodeOverrideString", a_done, static_cast<RE::TESObjectREFR*>(a_actor), npc->IsFemale(),
                RE::BSFixedString(obj->name), std::int32_t(9), std::int32_t(6), RE::BSFixedString(tint), true)) {
            a_done(Papyrus::Variable{});
        }
    }

    // NG (user: the Erin race's extra preset - extra tints, eye colour set, skin, head-part adjust - is not in the
    // .jslot; Mu Dynamic NPC Replacer loads it through the Erin race's interface). REA of MuErinRace.dll 1.4.28:
    // its SKSE listener (any sender) answers a message of type 'MUER' by writing its interface
    // (ERIN::ErinRaceInterface) into the pointer the message's data points to. Its vtable: [1] = version (6),
    // [3] = ExtraPreset::LoadErinExtraPresetForActor(actor, name, all parts 0x1F) -> bool; the name is a path
    // relative to Data/SKSE/Plugins (".ini" added if missing). The Erin race keeps it in its own co-save.
    void*                   g_erin = nullptr;

    // (187, 191) Skyrim 1.7.104: Erin Presets work there with the head part list kept clean (CleanHeadPartList). Tested by
    // the user as a test build first, on for everyone since 1.5.8. The only 1.7 version it was tested on.
    bool ErinNeedsCleanList()
    {
        static const bool on = REL::Module::get().version() == REL::Version(1, 7, 104, 0);
        return on;
    }

    // (187) Erin's crash on 1.7.104: it walks the head part list the game keeps for a race-changed NPC
    // (24791 list / 24792 count) without a null check, and that list had empty entries there (both crash logs: 30 long,
    // empty at 8 / 24). The game never puts one in, so something empties them later. Drops them and hands the rest back
    // through the game's own setter (24793: copies the array; the same code on 1.6.1170 and 1.7.104). Logs the entries
    // (first 60 times). True when something was removed. Main thread.
    bool CleanHeadPartList(RE::Actor* a_actor, std::string_view a_when)
    {
        auto npc = a_actor ? a_actor->GetActorBase() : nullptr;
        if (!ErinNeedsCleanList() || !npc || !npc->HasOverlays()) {
            return false;
        }
        const auto count = npc->GetNumBaseOverlays();
        auto       parts = npc->GetBaseOverlays();
        if (!parts || count == 0 || count > 256) {
            return false;
        }
        std::vector<RE::BGSHeadPart*> kept;
        std::string                   empty;
        for (std::uint32_t i = 0; i < count; ++i) {
            if (parts[i]) {
                kept.push_back(parts[i]);
            } else {
                empty += std::format("{}{} (after {})", empty.empty() ? "" : ", ", i,
                    i && parts[i - 1] ? parts[i - 1]->formEditorID.c_str() : "-");
            }
        }
        if (empty.empty()) {
            return false;
        }
        static int logged = 0;
        if (logged < 60) {
            ++logged;
            logger::info("Erin 1.7.104: {} - {}: {} of {} head part entries were empty: {}{}", DisplayName(a_actor), a_when, count - kept.size(), count, empty,
                kept.empty() ? " - all of them, left alone" : " - removed");
        }
        if (kept.empty()) {
            return false;
        }
        using Set = void(RE::TESNPC*, RE::BGSHeadPart**, std::uint32_t);
        static REL::Relocation<Set> set{ REL::ID(24793) };
        set(npc, kept.data(), static_cast<std::uint32_t>(kept.size()));
        return true;
    }

    // (187, 1.7.104 only) Checks the list of every loaded Erin-race follower about 100 times a second, until the game is
    // left (After drops its jobs then). (189) Also logs when the race-change mark (originalRace) comes or goes. Called again at each load / pass: runs once per load. Main thread.
    void WatchHeadParts()
    {
        static unsigned running = ~0u;
        if (!ErinNeedsCleanList() || running == g_generation.load()) {
            return;
        }
        running = g_generation.load();
        struct Loop
        {
            static void Step()
            {
                for (int i = 0; i < static_cast<int>(g_slots.size()); ++i) {
                    {
                        std::lock_guard lock(g_lock);
                        if (!g_slots[i].Active()) {
                            continue;
                        }
                    }
                    auto actor = ActorOf(i);
                    auto race = actor && actor->Is3DLoaded() ? actor->GetRace() : nullptr;
                    auto file = race ? race->GetFile(0) : nullptr;
                    if (file && _stricmp(file->fileName, "ErinRace.esm") == 0) {
                        CleanHeadPartList(actor, "watch");
                        static std::map<int, RE::FormID> marks;  // slot -> mark seen last
                        auto                             npc = actor->GetActorBase();
                        const RE::FormID                 mark = npc && npc->originalRace ? npc->originalRace->GetFormID() : 0;
                        if (auto [it, added] = marks.try_emplace(i, 0); it->second != mark) {
                            logger::info("Erin 1.7.104: {} - race-change mark {:08X} -> {:08X}", DisplayName(actor), it->second, mark);
                            it->second = mark;
                        }
                    }
                }
                After(0.01f, Step);
            }
        };
        logger::info("Erin 1.7.104: watching the followers' head part lists");
        Loop::Step();
    }

    // (173, user 2026-12-17: "block the Erin drop-down for that Skyrim and RaceMenu until there is a fix") Erin Presets
    // are off on Skyrim 1.7+ and with RaceMenu 0.5, except on 1.7.104 (191, ErinNeedsCleanList): there an Erin preset on an NPC crashes inside MuErinRace.dll (null
    // entry in the NPC's base-overlay head parts, crash-2026-12-16-17-06-12 / 2026-12-17-06-05-45; the same preset on
    // the same follower works on 1.6.1170 + RaceMenu 0.4.20). The follower keeps its Erin Preset setting.
    bool ErinPresetBlocked()
    {
        return !ErinNeedsCleanList() && (REL::Module::get().version() >= REL::Version(1, 7, 0, 0) || Status::RaceMenuBeta());
    }

    // (188) Time stands still: a menu that pauses the game, or its freezeTime switch (SKSE Menu Framework's
    // FreezeTimeOnMenu, on by default = our own window is open). Erin checks the same two.
    bool TimeFrozen()
    {
        auto ui = RE::UI::GetSingleton();
        auto main = RE::Main::GetSingleton();
        return (ui && ui->GameIsPaused()) || (main && main->GetRuntimeData().freezeTime);
    }

    // (188, user: the game hung on Remove, 1.7.104; stacks read from the frozen game) Erin's re-verify ([5]) waits on the
    // main thread for the actor's animation threads to end. One in the middle of a blink (MuErinRace.dll+22B910) only
    // counts its time while the game isn't paused, so with our window open both waited for each other for good.
    // Runs a_fn (calls into Erin) now, or once time runs again: two checks in a row 0.1 s apart, as Erin updates its own
    // pause flag a frame later. What waits runs in the order it came (a reset before the next preset); a load drops it.
    // Main thread.
    void ErinWhenRunning(std::string_view a_what, std::function<void()> a_fn)
    {
        static std::vector<std::function<void()>> waiting;
        static unsigned                           gen = ~0u;
        if (gen != g_generation.load()) {
            gen = g_generation.load();
            waiting.clear();
        }
        if (waiting.empty() && !TimeFrozen()) {
            a_fn();
            return;
        }
        Out(std::format("{} - waits until the game is no longer paused", a_what));
        waiting.push_back(std::move(a_fn));
        if (waiting.size() > 1) {
            return;  // already being checked
        }
        struct Loop
        {
            static void Step(int a_running)
            {
                a_running = TimeFrozen() ? 0 : a_running + 1;
                if (a_running < 2) {
                    After(0.1f, [a_running]() { Loop::Step(a_running); });
                    return;
                }
                auto jobs = std::exchange(waiting, {});
                for (auto& job : jobs) {
                    job();
                }
            }
        };
        After(0.1f, []() { Loop::Step(0); });
    }

    // (188) The slot's Erin Preset, once the game isn't paused (LoadErinPreset). Main thread.
    void ApplyErinPreset(int a_slot)
    {
        if (g_erin) {
            auto actor = ActorOf(a_slot);
            ErinWhenRunning(std::format("{} - Erin check", actor ? DisplayName(actor) : std::format("Follower {}", a_slot + 1)), [a_slot]() { LoadErinPreset(a_slot); });
        }
    }

    // The slot's Erin Preset on its actor (every pass, after the RaceMenu preset); with none (or Erin Presets off, 173),
    // an Erin-race actor is only checked again by Erin. Main thread, 3D loaded only.
    void LoadErinPreset(int a_slot)
    {
        std::string file, name;
        {
            std::lock_guard lock(g_lock);
            file = g_slots[a_slot].erinPreset;
            name = g_slots[a_slot].name;
        }
        auto actor = ActorOf(a_slot);
        if (!g_erin || !actor || !actor->Is3DLoaded()) {
            return;
        }
        auto vtbl = *reinterpret_cast<void***>(g_erin);
        // NG fix (user screenshot 2026-12-17, 1.7.104: head invisible after a save load, no Erin Preset picked):
        // at the load Erin first saw her with the slot's own race (NordFemale01 -> "is not erin") and kept that
        // answer after the RaceMenu preset made her Erin (ErinRace.log: every later check "not erin"), so Erin
        // never set up her Erin head. Without an Erin Preset nothing called [5] (re-verify) - now every pass does
        // when her race comes from ErinRace.esm.
        if (file.empty() || ErinPresetBlocked()) {
            auto race = actor->GetRace();
            auto src = race ? race->GetFile(0) : nullptr;
            if (src && _stricmp(std::string(src->GetFilename()).c_str(), "ErinRace.esm") == 0) {
                reinterpret_cast<void (*)(void*, RE::Actor*)>(vtbl[5])(g_erin, actor);
                Out(std::format("{} - Erin race without an Erin Preset: Erin asked to check her again (its result: ErinRace.log \"is erin\")", name));
            }
            return;
        }
        const auto edited = AskEditedLook(a_slot, false);
        // Edited onto another race (ShowRaceMenu NPC): Erin's tints and parts don't belong on it. The slot keeps the preset for
        // the original look.
        if (edited.mine && !edited.look.empty()) {
            auto race = actor->GetRace();
            auto src = race ? race->GetFile(0) : nullptr;
            const char* id = race ? race->GetFormEditorID() : nullptr;
            if (!(src && _stricmp(std::string(src->GetFilename()).c_str(), "ErinRace.esm") == 0) && !(id && _strnicmp(id, "ErinRace", 8) == 0)) {
                reinterpret_cast<void (*)(void*, RE::Actor*)>(vtbl[5])(g_erin, actor);
                Out(std::format("{} - Erin preset {} not used: its look was edited onto {}", name, file, id ? id : "another race"));
                return;
            }
        }
        const auto path = edited.erin.empty() ? "ErinRace\\Preset\\" + file : edited.erin;
        // NG fix (user: Ciel lost her skin once Mu Dynamic NPC Replacer was off; ErinRace.log "Ciel is not erin"):
        // Erin's isErinActor keeps its answer per actor (ActorManager map, REA) - it was asked while the NPC
        // still had its own race (Sofia = not Erin), so the Erin skin never went on her body. [5] = re-verify
        // (RemoveErinActorMap drops that answer, Erin checks the actor again with the race it has now); the
        // preset after it registers the tints / skin again.
        // NG fix (review 2026-11-20: "could not be loaded" warning while ErinRace.log said "Extra preset ... Loaded"):
        // [3]'s bool is always false in MuErinRace 1.4.28 (its loader 0x2790c0 has one return, "xor al, al", right
        // after that log line), so it says nothing. The file's presence is checked here instead; Erin's own result
        // is in ErinRace.log.
        if (!std::filesystem::exists(std::filesystem::path("Data\\SKSE\\Plugins") / path)) {
            logger::warn("{}: Erin preset {} is missing, so it wasn't loaded (Data\\SKSE\\Plugins\\{})", name, file, path);
            return;
        }
        if (ErinNeedsCleanList()) {  // (187) nothing empty in the list when Erin reads it; the log line survives a crash
            WatchHeadParts();
            auto n = actor->GetActorBase();
            const bool own = n && n->HasOverlays();
            logger::info("Erin 1.7.104: {} - loading Erin preset {} (race-change list: {}, {} entries)", name, file, own ? "yes" : "no", own ? n->GetNumBaseOverlays() : 0);
            CleanHeadPartList(actor, "before the Erin preset");
        }
        reinterpret_cast<void (*)(void*, RE::Actor*)>(vtbl[5])(g_erin, actor);
        reinterpret_cast<void (*)(void*, RE::Actor*, const char*)>(vtbl[3])(g_erin, actor, path.c_str());
        CleanHeadPartList(actor, "right after the Erin preset");
        Out(std::format("{} - Erin preset {} sent to the Erin race (its result: ErinRace.log \"Extra preset ... Loaded\")", name, file));
    }

    // NG (ShowRaceMenu NPC, 2026-11-19): RaceMenu (the game's RaceSex Menu) is open - it may be editing a follower
    // (ShowRaceMenu NPC), so no race / preset pass may run then (her 3D reload after a race change put the slot's
    // old race + preset back ~1 s later). The race she has when it closes becomes the slot's (RaceMenuClosed).
    bool RaceMenuOpen()
    {
        auto ui = RE::UI::GetSingleton();
        return ui && ui->IsMenuOpen(RE::RaceSexMenu::MENU_NAME);
    }

    // No head after a save load (user 2026-12-21, 1.7.104, seen live in the game's memory): the save keeps an NPC's
    // originalRace (race changed: Nord -> Erin) but not the game's head part list for it. While originalRace is set the head
    // build only uses that list, so an empty one gives a face node with nothing on it. originalRace emptied = its own head
    // parts are used (RaceMenu's ApplyPreset does the same).
    // (189, user 2026-12-22, 1.7.104, seen live: after a load her lashes / eyes / brows were the race's standard ones) the
    // list can also be filled - with the race's standard parts, while the preset's parts sit unused in headParts. So once
    // the preset is on (a_presetOn) the mark comes off with a filled list too. The list itself stays: with no mark nobody
    // reads it, and Erin's threads may be reading it right now.
    // True: its head has to be built again. Main thread.
    bool RepairEmptyHead(RE::Actor* a_actor, const std::string& a_name, std::string_view a_when, bool a_presetOn)
    {
        auto npc = a_actor ? a_actor->GetActorBase() : nullptr;
        if (!npc || !npc->race) {
            return false;
        }
        const bool marked = npc->originalRace && npc->originalRace != npc->race;
        const auto listed = marked ? npc->GetNumBaseOverlays() : 0;
        bool       standard = false;  // the shown head is made of the race's standard parts
        if (marked && listed > 0 && a_presetOn && npc->numHeadParts > 0) {
            Out(std::format("{} - {}: race-change mark {:08X} -> {:08X} taken off - its own {} head parts are used, not the race's {} standard ones", a_name, a_when,
                npc->originalRace->GetFormID(), npc->race->GetFormID(), static_cast<int>(npc->numHeadParts), listed));
            npc->originalRace = nullptr;
            standard = true;
        } else if (marked && listed == 0) {
            Out(std::format("{} - {}: race-change mark {:08X} -> {:08X} without head parts taken off - its own {} head parts are used", a_name, a_when,
                npc->originalRace->GetFormID(), npc->race->GetFormID(), static_cast<int>(npc->numHeadParts)));
            npc->originalRace = nullptr;
        }
        auto face = a_actor->Is3DLoaded() && !a_actor->IsDisabled() && npc->numHeadParts > 0 ? a_actor->GetFaceNodeSkinned() : nullptr;
        if (!face) {
            return false;
        }
        if (standard) {
            return true;
        }
        for (auto& child : face->GetChildren()) {
            if (child) {
                return false;
            }
        }
        Out(std::format("{} - {}: nothing on its face node (no head) - head built again", a_name, a_when));
        return true;
    }

    void RefreshAppearance(int a_slot, bool a_full, bool a_playerFace, bool a_body, std::function<void()> a_then)
    {
        auto actor = ActorOf(a_slot);
        if (!actor) {
            return;
        }
        if (RaceMenuOpen()) {
            Out(std::format("{} - RaceMenu is open: no preset pass", DisplayName(actor)));
            if (a_then) {
                a_then();
            }
            return;
        }
        Slot s;
        {
            std::lock_guard lock(g_lock);
            s = g_slots[a_slot];
            if (g_passes.size() < g_slots.size()) {
                g_passes.resize(g_slots.size());
                g_resetLook.resize(g_slots.size(), 0);
            }
            if (g_freshUntil.size() < g_slots.size()) {
                g_freshUntil.resize(g_slots.size());
            }
        }
        if (!s.Active()) {
            return;
        }
        if (MuManaged(actor)) {
            Out(std::format("{} - look left to Mu Dynamic NPC Replacer (its keyword is on the NPC)", s.name));
            g_resetLook[a_slot] = 0;
            if (a_then) {
                a_then();
            }
            return;
        }
        // (190, user: Safe Mode) the follower is there and keeps its settings, but no race / preset / Erin preset goes on
        if (g_safeMode.load() || g_safeForced.load()) {
            Out(std::format("{} - Safe Mode is on: no preset pass", s.name));
            if (a_full) {
                g_safeFull.insert(a_slot);  // the full one is made up for when Safe Mode goes off (SetSafeMode)
            }
            Redress(a_slot, 0);
            if (a_then) {
                a_then();
            }
            return;
        }
        const unsigned gen = g_generation.load();
        auto&          ps = g_passes[a_slot];
        const auto     now = std::chrono::steady_clock::now();
        if (ps.running && ps.gen == gen && now - ps.started < std::chrono::seconds(30)) {  // 30 s: a pass that never reported back
            ps.pending = true;
            ps.full = ps.full || a_full;
            ps.playerFace = ps.playerFace || a_playerFace;
            ps.body = ps.body || a_body;
            if (a_then) {
                ps.thens.push_back(std::move(a_then));
            }
            return;
        }
        // NG 1.2 (user: "a lot of rebuilding"): a lite pass (no body) right after this follower's full apply
        // (summon arrival, its 3D load) does not load the preset again - the full apply just did, and RaceMenu
        // restores its data on a 3D load. Only the cheap part: overlays again + the player's face.
        // NG (user): one RaceMenu Mode for every pass (the esp's RMLiteMode global; RMFullMode is unused)
        const auto fullMode = std::int32_t(GetGlobal(Global::kLiteMode));
        const auto liteMode = std::int32_t(a_body ? fullMode : (fullMode & ~2));
        if (!a_full && !a_body && a_slot < static_cast<int>(g_freshUntil.size()) && now < g_freshUntil[a_slot] && ps.gen == gen) {
            Redress(a_slot, 0);  // (142b) remembered gear first, like a full lite pass
            if (liteMode & 1) {
                Papyrus::CallStatic("NiOverride", "ApplyNodeOverrides", {}, static_cast<RE::TESObjectREFR*>(actor));
            }
            RefreshPlayerFace();
            Out(std::format("{} - preset just applied, no reload (overlays + player face only)", s.name));
            if (a_then) {
                a_then();
            }
            return;
        }
        ps = PassState{};
        ps.running = true;
        ps.gen = gen;
        ps.started = now;

        auto chain = Papyrus::Chain::Make();
        // NG fix (crash 2026-11-12 14:40:57, user video 14-40-11: Override moved from Ciel to Vicky - Sofia, just
        // given back with her own head, got Vicky's race while shown; the head rebuilt from her head part mesh
        // SofiaHeadHP and face animation (MuFacialExpressionExtended) crashed on it, as in (70) / (76)): a shown
        // real NPC is disabled BEFORE race + preset (like Remove's "head taken away first") and enabled after.
        auto hidden = std::make_shared<bool>(false);
        if (a_full && s.real && actor->Is3DLoaded() && !actor->IsDisabled()) {
            RememberWorn(a_slot, actor, true);  // (142) its 3D is rebuilt below (Disable / Enable): gear put back at the end
        }
        if (a_full && s.real) {
            chain->Then([actor, hidden](Papyrus::Done d) {
                *hidden = actor->Is3DLoaded() && !actor->IsDisabled();
                return *hidden && Papyrus::CallMethod(actor, "ObjectReference", "Disable", d, false);
            });
            chain->Then([hidden](Papyrus::Done d) { return *hidden && WaitStep(kSettle)(d); });
        }
        // Apply Settings (user: a preset applied with the wrong race needed Remove to fix): first
        // clear the base NPC's RaceMenu preset (Reset's appearance part). NG 1.2: no detour through the slot's
        // own race any more (one head rebuild less); the SetRace below still changes a wrong race.
        if (a_full && g_resetLook[a_slot]) {
            g_resetLook[a_slot] = 0;
            if (auto npc = actor->GetActorBase()) {
                chain->Then([npc](Papyrus::Done d) { return Papyrus::CallStatic("CharGen", "ClearPreset", d, npc); });
            }
        }
        // its look edited in RaceMenu (s is this pass's own copy: the slot keeps the original preset and race)
        if (const auto edited = AskEditedLook(a_slot, true); edited.mine) {
            if (edited.race) {
                s.race = edited.race;
            }
            if (!edited.look.empty()) {
                Out(std::format("{} - ShowRaceMenu NPC's edited look is used: {} instead of {}, race {:08X}", s.name, edited.look, s.preset, s.race));
                s.preset = edited.look;
                s.headMesh.clear();  // the original's exported head
            }
        }
        auto race = Lookup<RE::TESRace>(s.race);
        if (!race) {
            race = actor->GetRace();
        }
        const RE::BSFixedString preset(s.preset);
        // RaceMenu's LoadCharacterPresetEx reads SKSE\Plugins\CharGen\Presets\<name>.jslot (source:
        // PapyrusCharGen.cpp), not Exported like the other loaders: our presets live in Exported, so that call
        // gets "../Exported/<name>" (what the old mod passed; only the tint path broke with the prefix).
        const RE::BSFixedString presetFromPresets("../Exported/" + s.preset);
        // NG fix: never the head-mesh loaders on a real NPC - LoadExternalCharacterEx copies the preset's .nif /
        // .dds over FaceGeom / FaceTint\<the NPC's plugin>\<id> on disk, i.e. the NPC mod's own face files
        const bool head = !s.headMesh.empty() && !s.real;
        auto                    hair = g_hairColor;

        // the race check runs when the chain gets there (the reset above may have changed it); after a
        // SetRace wait for the new head before loading the preset
        auto raceSet = std::make_shared<bool>(false);
        chain->Then([actor, race, raceSet](Papyrus::Done d) {
            if (actor->GetRace() == race) {
                return false;
            }
            *raceSet = Papyrus::CallMethod(actor, "Actor", "SetRace", d, race);
            return *raceSet;
        });
        chain->Then([raceSet](Papyrus::Done d) { return *raceSet && WaitStep(kSettle)(d); });
        // NG 1.2: a real NPC's body is rebuilt before a full apply, so the race skin that replaced its own skin
        // (ApplyRealSkin) shows at once. Before, not after (user: hair colour lost right after Apply - the
        // rebuild after the preset load put the NPC's own hair colour back).
        if (a_full && s.real) {
            chain->Then([actor](Papyrus::Done d) { return Papyrus::CallMethod(actor, "Actor", "QueueNiNodeUpdate", d); });
            chain->Then(WaitStep(kSettle));
        }
        // NG 1.2 fix (user: small head on a summoned follower - Ciel.jslot scales "NPC Head" x1.4, a
        // RaceMenu transform, mode bit 4): the lite pass of a summon started a few ms after the MoveTo, before
        // the follower's 3D was there, so RaceMenu had no skeleton to put the preset's transforms on. A lite
        // pass now waits for the 3D first (5 s at most).
        if (!a_full) {
            chain->Then([actor](Papyrus::Done d) {
                WaitLoaded(actor, 20, d);
                return true;
            });
            // (145i) then until its 3D has been there kPhysicsSettle seconds (see there)
            chain->Then([a_slot, name = s.name](Papyrus::Done d) {
                std::chrono::steady_clock::time_point at{};
                {
                    std::lock_guard lock(g_lock);
                    if (a_slot < static_cast<int>(g_loadedAt.size())) {
                        at = g_loadedAt[a_slot];
                    }
                }
                const float left = kPhysicsSettle - std::chrono::duration<float>(std::chrono::steady_clock::now() - at).count();
                if (left <= 0.0f) {
                    return false;
                }
                Out(std::format("{} - 3D loaded {:.2f} s ago: preset load waits {:.2f} s (body physics settle)", name, kPhysicsSettle - left, left));
                return WaitStep(left)(d);
            });
        }
        auto              loaded = std::make_shared<std::atomic<bool>>(false);  // the preset went on (PresetLoaded)
        const std::string what = a_full ? (head ? "Headmesh Full" : "Full") : (head ? "HeadMesh Lite" : "Lite");
        chain->ThenDo([what, name = s.name, p = s.preset, actor]() {
            Out(std::format("{} - applying preset - {} - {}", name, what, p));
            OnMain([actor, name]() { Out(std::format("{} - before the preset load: {}", name, GearLog(actor))); });  // diagnostics (gear)
        });
        // (142b, user video 2026-11-25 00-08-58: Penny stayed bare - the re-dress at the summon ran 0.6 s after it, on
        // a 3D that was built new right after; Vicky's belly / breast physics off - her clothes went on after the
        // preset had set the body up) remembered gear goes back on HERE: 3D there (a lite pass waited for it), before
        // the preset / body morphs and node transforms load. A real NPC's full pass rebuilds the 3D later: pass end.
        if (!a_full) {
            chain->Then([a_slot](Papyrus::Done d) {
                OnMain([a_slot, d]() {
                    Redress(a_slot, 0);
                    d(Papyrus::Variable{});
                });
                return true;
            });
        }
        // its head parts are used by the head the preset load builds
        chain->Then([actor, name = s.name](Papyrus::Done d) {
            OnMain([actor, name, d]() {
                RepairEmptyHead(actor, name, "before the preset load", false);
                d(Papyrus::Variable{});
            });
            return true;
        });
        if (a_full) {
            // NG fix (user: "sometimes the belly protrudes"): preset body morphs are saved under the key of
            // whoever made them (Penny.jslot: "OBody"); morphs already on the actor that the preset does not
            // list (OBody's random body on a fresh slot) stayed and added up. A full apply with Body (2)
            // first clears the actor's body morphs, like Mu Dynamic NPC Replacer does before its apply.
            if (fullMode & 2) {
                chain->Then([actor](Papyrus::Done d) {
                    return Papyrus::CallStatic("NiOverride", "ClearMorphs", d, static_cast<RE::TESObjectREFR*>(actor));
                });
            }
            if (head) {
                chain->Then([=, name = s.name, p = s.preset](Papyrus::Done d) {
                    return Papyrus::CallStatic("CharGen", "LoadCharacterPresetEx", PresetLoaded(d, name, p, "LoadCharacterPresetEx", loaded), actor, presetFromPresets, hair, fullMode);
                });
            } else {
                chain->Then([=, name = s.name, p = s.preset](Papyrus::Done d) {
                    return Papyrus::CallStatic("CharGen", "LoadCharacterEx", PresetLoaded(d, name, p, "LoadCharacterEx", loaded), actor, race, preset, fullMode);
                });
            }
        } else {
            if (head) {
                chain->Then([=, name = s.name, p = s.preset](Papyrus::Done d) {
                    return Papyrus::CallStatic("CharGen", "LoadExternalCharacterEx", PresetLoaded(d, name, p, "LoadExternalCharacterEx", loaded), actor, race, preset, liteMode);
                });
            } else {
                chain->Then([=, name = s.name, p = s.preset](Papyrus::Done d) {
                    return Papyrus::CallStatic("CharGen", "LoadCharacterEx", PresetLoaded(d, name, p, "LoadCharacterEx", loaded), actor, race, preset, liteMode);
                });
            }
        }
        // NG fix (user video 2026-11-12 10-37-01: with Override on, the taken-over Sofia kept her own look - nothing
        // of Ciel.jslot showed - while Sofia copies placed with ModEx had it): a slot always arrives from the
        // storage cell with a new 3D, a real NPC keeps the 3D it had, and the head / body rebuild the preset load
        // queues did not show on it. After a full apply a shown real NPC is disabled and enabled again (as
        // Remove does), so its head and body are built new from the preset; then wait for the new 3D.
        if (a_full && s.real) {
            // NG fix (user picture 2026-11-12, Override ticked: Sofia taken over while far away showed Ciel's head
            // but not her body, name "Sofia"; log "face tint not set (no loaded face)"): the rebuild and tint need
            // her 3D. Not loaded -> she is moved in front of the player (as the summon after the apply would) and
            // the pass waits for her 3D (10 s at most). Only AFTER race + preset (crash 2026-11-12 12:54:26: moved in
            // before them, she loaded half-changed with her own SofiaHeadHP mesh and face animation crashed).
            // NG (user): a new game's kept take-over without Pre Summon stays where it is - not brought in;
            // its next 3D load gets the full apply (rebuild + tint need the 3D)
            const bool stay = g_stayPut.erase(a_slot) > 0;
            auto moved = std::make_shared<bool>(false);
            chain->Then([actor, moved, stay, a_slot, hidden](Papyrus::Done d) {
                auto player = RE::PlayerCharacter::GetSingleton();
                if (*hidden || !player || (actor->Is3DLoaded() && !actor->IsDisabled())) {
                    return false;  // hidden by us above (it is near): Enable below
                }
                if (stay) {
                    OnMain([a_slot]() {
                        if (a_slot < static_cast<int>(g_fullOnLoad.size())) {
                            g_fullOnLoad[a_slot] = 1;
                        }
                    });
                    return false;
                }
                const float angle = player->GetAngleZ();
                *moved = Papyrus::CallMethod(actor, "ObjectReference", "MoveTo", d, static_cast<RE::TESObjectREFR*>(player),
                    120.0f * std::sin(angle), 120.0f * std::cos(angle), 0.0f, true);
                return *moved;
            });
            chain->Then([actor, moved](Papyrus::Done d) {
                if (!*moved) {
                    return false;
                }
                WaitLoaded(actor, 40, d);
                return true;
            });
            chain->ThenDo([actor, moved, name = s.name]() {
                if (*moved) {
                    Out(std::format("{} - was not loaded: brought to the player after the preset (3D loaded {})", name, actor->Is3DLoaded()));
                }
            });
            // hidden before race + preset: shown again now - its new 3D is built from the preset (no second rebuild)
            chain->Then([actor, hidden](Papyrus::Done d) { return *hidden && Papyrus::CallMethod(actor, "ObjectReference", "Enable", d, false); });
            chain->Then([actor, hidden](Papyrus::Done d) {
                if (!*hidden) {
                    return false;
                }
                WaitLoaded(actor, 20, d);
                return true;
            });
            chain->ThenDo([name = s.name, hidden]() {
                if (*hidden) {
                    Out(std::format("{} - hidden during race + preset, shown again (real NPC)", name));
                }
            });
            auto shown = std::make_shared<bool>(false);
            chain->Then(WaitStep(kSettle));
            chain->Then([actor, shown, hidden](Papyrus::Done d) {
                *shown = !*hidden && actor->Is3DLoaded() && !actor->IsDisabled();
                return *shown && Papyrus::CallMethod(actor, "ObjectReference", "Disable", d, false);
            });
            chain->Then([shown](Papyrus::Done d) { return *shown && WaitStep(kSettle)(d); });
            chain->Then([actor, shown](Papyrus::Done d) { return *shown && Papyrus::CallMethod(actor, "ObjectReference", "Enable", d, false); });
            chain->Then([actor, shown](Papyrus::Done d) {
                if (!*shown) {
                    return false;
                }
                WaitLoaded(actor, 20, d);
                return true;
            });
            chain->ThenDo([name = s.name, shown]() {
                if (*shown) {
                    Out(std::format("{} - 3D rebuilt after the preset (real NPC)", name));
                }
            });
            // the preset's make-up (tint .dds) on the new face, see SetRealFaceTint
            chain->Then([actor, preset = s.preset, name = s.name](Papyrus::Done d) {
                OnMain([actor, preset, name, d]() { SetRealFaceTint(actor, preset, name, d); });
                return true;
            });
        }
        // NG 1.2: the old mod's second LoadCharacterEx (flag 2, "tattoo fix") after a full apply is gone - it
        // only forced another head rebuild; the body comes with the mode's own Body bit and the overlays with
        // ApplyNodeOverrides below.
        // NG fix (user: face paint / makeup overlays sometimes missing after a load or Apply Settings).
        // RaceMenu (REA, ApplyPreset FUN_180083080) with Overrides (1): removes the actor's node overrides,
        // queues SKSETaskRevertOverlays, then stores the preset's overrides again. AddOverlays (which
        // re-applies) is only queued when the actor has no overlays yet - so from the second load on, the
        // revert task runs after the new data and blanks the overlays until the next 3D reset. Once the
        // head has settled, apply the stored node overrides again.
        // Same for the transforms (4, small head fix above): once the head has settled, the stored node
        // transforms (head / bone scales) are put on the shown skeleton again.
        const auto mode = a_full ? fullMode : liteMode;
        if (mode & 5) {
            chain->Then(WaitStep(kSettle));
        }
        if (mode & 1) {
            chain->Then([actor](Papyrus::Done d) {
                return Papyrus::CallStatic("NiOverride", "ApplyNodeOverrides", d, static_cast<RE::TESObjectREFR*>(actor));
            });
        }
        if (mode & 4) {
            chain->Then([actor](Papyrus::Done d) {
                return actor->Is3DLoaded() && Papyrus::CallStatic("NiOverride", "UpdateAllReferenceTransforms", d, static_cast<RE::TESObjectREFR*>(actor));
            });
            // Diagnostics (166, user on 1.7.104: the preset's head size did not reach the follower): the head scale
            // RaceMenu stored for the actor (key RSMPlugin = RaceMenu's head-size slider) and the shown head node's scale
            chain->Then([actor, name = s.name](Papyrus::Done d) {
                auto npc = actor->GetActorBase();
                return npc && Papyrus::CallStatic("NiOverride", "GetNodeTransformScale", [actor, name, d](const Papyrus::Variable& a_v) {
                    const float stored = a_v.IsFloat() ? a_v.GetFloat() : -1.0f;
                    OnMain([actor, name, stored, d]() {
                        auto root = actor->Get3D(false);
                        auto head = root ? root->GetObjectByName("NPC Head [Head]") : nullptr;
                        Out(std::format("{} - head scale: stored by RaceMenu {:.2f} (RSMPlugin), shown head node {}", name, stored,
                            head ? std::format("{:.2f}", head->local.scale) : std::string("none")));
                        d(Papyrus::Variable{});
                    });
                }, static_cast<RE::TESObjectREFR*>(actor), false, npc->IsFemale(), RE::BSFixedString("NPC Head [Head]"), RE::BSFixedString("RSMPlugin"));
            });
        }
        // still no head: built once more, before Erin is asked to check it (Erin looks at the shown head)
        auto noHead = std::make_shared<bool>(false);
        chain->Then([actor, noHead, loaded, name = s.name](Papyrus::Done d) {
            OnMain([actor, noHead, loaded, name, d]() {
                *noHead = RepairEmptyHead(actor, name, "after the preset load", *loaded);
                d(Papyrus::Variable{});
            });
            return true;
        });
        chain->Then([actor, noHead](Papyrus::Done d) { return *noHead && Papyrus::CallMethod(actor, "Actor", "QueueNiNodeUpdate", d); });
        chain->Then([noHead](Papyrus::Done d) { return *noHead && WaitStep(kSettle)(d); });
        // SetRace / the preset can drop the display name: set it again at the end
        chain->ThenDo([a_slot]() {
            OnMain([a_slot]() {
                ApplyName(a_slot);
                ApplyPresetHair(a_slot, true);  // NG 1.2: the preset's hair colour on the shown hair
                ApplyErinPreset(a_slot);        // NG (user): the Erin race's extra preset after the RaceMenu one
            });
        });
        // NG 1.2 (user: the player's skin / face went dark again): every preset load on a follower can cost
        // the PLAYER its textures (RaceMenu side effect), not only the ones after Apply / Summon - so every
        // pass ends with the (debounced) player refresh. The old follow-up lite pass after a full apply is
        // gone: the full apply already uses the RaceMenu Mode (overlays / skin bits included).
        // NG fix (user: "a lot of re-apply" - log 16:00:28 / 16:00:31: a summoned follower got two Lite reloads, one
        // from its 3D load event and one from the summon's arrival): any pass that ended with the follower's 3D
        // there (full, or lite - which waits for the 3D first) counts as "just applied" for 8 s, not only a full one
        chain->ThenDo([a_slot, loaded]() {
            OnMain([a_slot, loaded]() {
                RefreshPlayerFace();
                Redress(a_slot);  // (142) after a real NPC's rebuild (nothing remembered: does nothing)
                auto a = ActorOf(a_slot);
                // (142b) what it wears now is what the next pass puts back (a follower dismissed by Storage is no
                // teammate until recruited again; the game takes a non-teammate's clothes on every 3D rebuild -
                // Vicky 00:10:22). Not while the re-dress above still waits for the 3D.
                if (a && a->Is3DLoaded() && !a->IsDisabled()) {
                    RememberWorn(a_slot, a, true);
                }
                if (a) {  // diagnostics (user: clothes come off after a load): worn at the end of the pass and 10 s later
                    Out(std::format("{} - preset pass done: {}", DisplayName(a), GearLog(a)));
                    MorphLog(a, DisplayName(a) + " - preset pass done");  // diagnostics (144b)
                    After(10.0f, [a_slot, loaded]() {
                        OnMain([a_slot, loaded]() {
                            if (auto b = ActorOf(a_slot)) {
                                Out(std::format("{} - 10 s after the preset pass: {}", DisplayName(b), GearLog(b)));
                                MorphLog(b, DisplayName(b) + " - 10 s after the preset pass");
                                if (RepairEmptyHead(b, DisplayName(b), "10 s after the preset pass", *loaded)) {
                                    Papyrus::CallMethod(b, "Actor", "QueueNiNodeUpdate", [](const Papyrus::Variable&) {});
                                    After(kSettle, [a_slot]() { OnMain([a_slot]() { ApplyErinPreset(a_slot); }); });
                                }
                            }
                        });
                    });
                }
                if (a && a->Is3DLoaded() && a_slot < static_cast<int>(g_freshUntil.size())) {
                    g_freshUntil[a_slot] = std::chrono::steady_clock::now() + std::chrono::seconds(8);
                }
            });
        });
        if (a_then) {
            chain->ThenDo([a_then]() { OnMain(a_then); });
        }
        // the next pass of this follower may start kSettle seconds after this one
        chain->ThenDo([a_slot, gen]() { After(kSettle, [a_slot, gen]() { FinishPass(a_slot, gen); }); });
        chain->Run();
    }

    // A pass is over: run the merged request that came meanwhile, if any.
    void FinishPass(int a_slot, unsigned a_gen)
    {
        if (a_slot < 0 || a_slot >= static_cast<int>(g_passes.size())) {
            return;
        }
        auto& ps = g_passes[a_slot];
        if (ps.gen != a_gen || !ps.running) {
            return;
        }
        PassState next = std::move(ps);
        ps = PassState{};
        // NG fix (user: "a lot of re-applying" after an Override apply - log: Full, then 2 more Lite passes): keep
        // the game's generation, else RefreshAppearance's "preset just applied, no reload" check (ps.gen == gen)
        // failed for every request merged while the full pass ran (summon, 3D load events)
        ps.gen = a_gen;
        if (!next.pending) {
            return;
        }
        std::function<void()> then;
        if (!next.thens.empty()) {
            then = [thens = std::move(next.thens)]() {
                for (auto& t : thens) {
                    t();
                }
            };
        }
        RefreshAppearance(a_slot, next.full, next.playerFace, next.body, std::move(then));
    }

    // The scripts' updateMyData: for an active, enabled follower re-apply name / voice / relationship /
    // style / class and the preset (lite unless a_full).
    void UpdateFollower(int a_slot, bool a_full, bool a_playerFace, bool a_body)
    {
        auto actor = ActorOf(a_slot);
        {
            std::lock_guard lock(g_lock);
            if (!actor || a_slot >= static_cast<int>(g_slots.size()) || !g_slots[a_slot].Active()) {
                return;
            }
        }
        if (actor->IsDisabled()) {
            return;
        }
        if (RaceMenuOpen()) {  // NG: no re-apply (race, sex, preset) while RaceMenu may be editing her
            Out(std::format("{} - RaceMenu is open: no update", DisplayName(actor)));
            return;
        }
        ApplyBase(a_slot);
        if (!IsReal(a_slot)) {
            CheckRelationship(actor);  // a real NPC's relationship is its own mod's business
            HideNffImport(a_slot);     // (184) followers already out in an older save
        }
        RefreshAppearance(a_slot, a_full, a_playerFace, a_body);
    }

    void ScheduleUpdate(int a_slot, bool a_full, bool a_playerFace, bool a_body)
    {
        After(kLoadDelay, [a_slot, a_full, a_playerFace, a_body]() { UpdateFollower(a_slot, a_full, a_playerFace, a_body); });
    }
    // when the call already scheduled runs (main thread only; a time, not a flag: After() drops jobs on a load)
    std::chrono::steady_clock::time_point g_cbpcRebindDue{};

    void CbpcRebind(const std::string& a_why)
    {
        const auto now = std::chrono::steady_clock::now();
        if (now < g_cbpcRebindDue) {
            return;  // one is coming: it sees this 3D too
        }
        g_cbpcRebindDue = now + std::chrono::milliseconds(static_cast<int>(kCbpcRebindDelay * 1000.0f));
        After(kCbpcRebindDelay, [a_why]() {
            if (!Papyrus::GameReady() || !Papyrus::HasFunction("CBPCPluginScript", "ReloadConfig")) {
                return;  // no CBPC (or its script) installed
            }
            Papyrus::CallStatic("CBPCPluginScript", "ReloadConfig", {});
            Out(std::format("CBPC physics re-bound to the current 3D (ReloadConfig) - {}", a_why));
        });
    }

    // Spells: add / remove on the actor (the game saves added spells itself).
    void RemoveSlotSpells(int a_slot)
    {
        auto actor = ActorOf(a_slot);
        std::vector<RE::FormID> spells;
        {
            std::lock_guard lock(g_lock);
            spells.swap(g_slots[a_slot].spells);
        }
        if (!actor) {
            return;
        }
        for (auto id : spells) {
            if (auto sp = Lookup<RE::SpellItem>(id)) {
                actor->RemoveSpell(sp);
            }
        }
    }

    void AddSlotSpell(int a_slot, RE::SpellItem* a_spell)
    {
        auto actor = ActorOf(a_slot);
        if (!actor || !a_spell) {
            return;
        }
        std::lock_guard lock(g_lock);
        auto&           list = g_slots[a_slot].spells;
        if (std::find(list.begin(), list.end(), a_spell->GetFormID()) == list.end()) {
            list.push_back(a_spell->GetFormID());
            actor->AddSpell(a_spell);
        }
    }

    // The Papyrus actor value names of the Stats page (stats, then skills).
    RE::ActorValue StatAV(std::string_view a_name)
    {
        for (auto& [n, av] : kStats) {
            if (a_name == n) {
                return av;
            }
        }
        for (auto& [n, av] : kSkills) {
            if (a_name == n) {
                return av;
            }
        }
        return RE::ActorValue::kNone;
    }

    // Stats page values back to what they were before they were changed (a_name empty = all of them).
    void RestoreStats(int a_slot, const std::string& a_name)
    {
        auto                         actor = ActorOf(a_slot);
        std::map<std::string, float> restore;
        {
            std::lock_guard lock(g_lock);
            auto&           d = g_slots[a_slot].statDefaults;
            if (a_name.empty()) {
                restore.swap(d);
            } else if (auto it = d.find(a_name); it != d.end()) {
                restore.insert(*it);
                d.erase(it);
            }
        }
        for (auto& [name, value] : restore) {
            if (actor) {
                Papyrus::CallMethod(actor, "Actor", "ForceActorValue", {}, RE::BSFixedString(name), value);
            }
        }
    }
    std::unordered_map<RE::FormID, HeadData> g_headData;  // base NPC -> its own head data (written at kDataLoaded only)

    // kDataLoaded: the head data of every unique NPC (the player excluded).
    void KeepHeadData()
    {
        auto dh = RE::TESDataHandler::GetSingleton();
        if (!dh) {
            return;
        }
        for (auto npc : dh->GetFormArray<RE::TESNPC>()) {
            if (!npc || !npc->IsUnique() || npc->GetFormID() == 0x7) {
                continue;
            }
            HeadData h;
            for (std::int8_t i = 0; npc->headParts && i < npc->numHeadParts; ++i) {
                h.parts.push_back(npc->headParts[i]);
            }
            if (npc->faceData) {
                h.hasFace = true;
                h.face = *npc->faceData;
            }
            if (npc->headRelatedData) {
                h.hasHead = true;
                h.hairColor = npc->headRelatedData->hairColor;
                h.faceDetails = npc->headRelatedData->faceDetails;
            }
            h.height = npc->height;
            h.weight = npc->weight;
            h.bodyTint = npc->bodyTintColor;
            h.faceNPC = npc->faceNPC;
            h.skin = npc->skin;
            h.outfit = npc->defaultOutfit;
            h.voice = npc->voiceType;
            h.style = npc->combatStyle;
            h.npcClass = npc->npcClass;
            g_headData.emplace(npc->GetFormID(), std::move(h));
        }
        logger::info("Head data of {} unique NPCs kept (real NPC followers: Remove gives it back)", g_headData.size());
    }

    // NG fix: a real NPC entry's own skin, outfit, voice (and combat style, class). Read from the kDataLoaded snapshot when there is one:
    // the base NPC itself may still carry our edits (a save reloaded in the same session while its 3D was
    // loaded keeps skin = none, so Remove would have left it the race's skin). Else from the base NPC.
    void OwnDefaults(const RE::TESNPC* a_npc, Slot& a_slot)
    {
        if (auto it = g_headData.find(a_npc->GetFormID()); it != g_headData.end()) {
            a_slot.defaultSkin = IdOf(it->second.skin);
            a_slot.defaultOutfit = IdOf(it->second.outfit);
            a_slot.defaultVoice = IdOf(it->second.voice);
            a_slot.defaultStyle = IdOf(it->second.style);
            a_slot.defaultClass = IdOf(it->second.npcClass);
            return;
        }
        a_slot.defaultSkin = IdOf(a_npc->skin);
        a_slot.defaultOutfit = IdOf(a_npc->defaultOutfit);
        a_slot.defaultVoice = IdOf(a_npc->voiceType);
        a_slot.defaultStyle = IdOf(a_npc->combatStyle);
        a_slot.defaultClass = IdOf(a_npc->npcClass);
    }

    // The kept head data back on a_npc (main thread). False = none kept (not a unique NPC).
    bool RestoreHeadData(RE::TESNPC* a_npc)
    {
        auto it = a_npc ? g_headData.find(a_npc->GetFormID()) : g_headData.end();
        if (it == g_headData.end()) {
            return false;
        }
        const auto& h = it->second;
        // a new array (the current one may be RaceMenu's; left alone, a few bytes)
        auto parts = RE::calloc<RE::BGSHeadPart*>(std::max<std::size_t>(1, h.parts.size()));
        for (std::size_t i = 0; i < h.parts.size(); ++i) {
            parts[i] = h.parts[i];
        }
        a_npc->headParts = parts;
        a_npc->numHeadParts = static_cast<std::int8_t>(h.parts.size());
        if (a_npc->faceData) {
            if (h.hasFace) {
                *a_npc->faceData = h.face;
            } else {
                std::fill(std::begin(a_npc->faceData->morphs), std::end(a_npc->faceData->morphs), 0.0f);
            }
        }
        if (a_npc->headRelatedData) {
            a_npc->headRelatedData->hairColor = h.hasHead ? h.hairColor : nullptr;
            a_npc->headRelatedData->faceDetails = h.hasHead ? h.faceDetails : nullptr;
        }
        a_npc->height = h.height;
        a_npc->weight = h.weight;
        a_npc->bodyTintColor = h.bodyTint;
        a_npc->faceNPC = h.faceNPC;
        return true;
    }

    // NG 1.2: a real NPC's own skin and head data back on its base NPC. Only while its head is not shown (crash
    // 2026-11-11 10:59:50 in the face animation, MuFacialExpressionExtended -> game face morphing: the head
    // parts were swapped while the preset's head was still shown, and its morph data was read for parts that
    // were never loaded).
    void RestoreRealHead(RE::TESNPC* a_npc, RE::FormID a_skin, const std::string& a_name)
    {
        a_npc->skin = Lookup<RE::TESObjectARMO>(a_skin);
        if (!RestoreHeadData(a_npc)) {
            Out(std::format("{} - no kept head data (not a unique NPC): its face comes back after a game restart", a_name));
        }
    }

    void RestoreRealBase(int a_slot, bool a_ref, bool a_head)
    {
        auto actor = ActorOf(a_slot);
        auto npc = actor ? actor->GetActorBase() : nullptr;
        if (!npc) {
            return;
        }
        std::string        name;
        bool               female = false;
        RE::TESObjectARMO* skin = nullptr;
        {
            std::lock_guard lock(g_lock);
            name = g_slots[a_slot].defaultName;
            female = g_slots[a_slot].defaultFemale;
            skin = Lookup<RE::TESObjectARMO>(g_slots[a_slot].defaultSkin);
            npc->defaultOutfit = Lookup<RE::BGSOutfit>(g_slots[a_slot].defaultOutfit);
            if (auto v = Lookup<RE::BGSVoiceType>(g_slots[a_slot].defaultVoice)) {
                npc->voiceType = v;
            }
            if (auto cs = Lookup<RE::TESCombatStyle>(g_slots[a_slot].defaultStyle)) {
                npc->combatStyle = cs;  // NG: its own combat style / class back (Behaviour section)
            }
            if (auto c = Lookup<RE::TESClass>(g_slots[a_slot].defaultClass)) {
                npc->npcClass = c;
            }
        }
        (void)skin;
        if (a_head && !actor->Is3DLoaded()) {
            RestoreRealHead(npc, IdOf(skin), name);  // head not shown: safe (else RestoreRealLook does it)
        }
        if (!name.empty() && name != npc->GetName()) {
            npc->fullName = name;
        }
        bool textSaved = false;
        Slot text;
        {
            std::lock_guard lock(g_lock);
            textSaved = g_slots[a_slot].textSaved;
            if (textSaved) {
                text = g_slots[a_slot];
            }
        }
        if (a_ref && textSaved) {
            RestoreText(actor, text);  // its own name data exactly as it was (quest / message link included)
        } else if (a_ref && actor->extraList.HasType(RE::ExtraDataType::kTextDisplayData)) {
            const char* shown = actor->GetDisplayFullName();
            if (!name.empty() && (!shown || name != shown) &&
                (!Papyrus::GameReady() || !Papyrus::CallMethod(actor, "ObjectReference", "SetDisplayName", {}, RE::BSFixedString(name), true))) {
                actor->SetDisplayName(name, true);  // loading: no Papyrus, no warning (1.5.5)
            }
        }
        if (!MuManaged(actor) && npc->IsFemale() != female) {
            if (female) {
                npc->actorData.actorBaseFlags.set(RE::ACTOR_BASE_DATA::Flag::kFemale);
            } else {
                npc->actorData.actorBaseFlags.reset(RE::ACTOR_BASE_DATA::Flag::kFemale);
            }
        }
    }

    // NG fix (RaceMenu source, PresetInterface::ApplyPreset): RaceMenu keeps body morphs, node overrides, skin
    // overrides and transforms per reference in its co-save and puts them back on every 3D load; ClearPreset
    // drops none of them, and an apply only adds skin overrides (never removes old ones). Remove clears all four,
    // so a real NPC loses e.g. the preset's head scale and a reused slot starts clean.
    void AddRaceMenuCleanup(Papyrus::Chain& a_chain, RE::Actor* a_actor)
    {
        for (const char* fn : { "ClearMorphs", "RemoveAllReferenceNodeOverrides", "RemoveAllReferenceSkinOverrides", "RemoveAllReferenceTransforms" }) {
            a_chain.Then([a_actor, fn](Papyrus::Done d) { return Papyrus::CallStatic("NiOverride", fn, d, static_cast<RE::TESObjectREFR*>(a_actor)); });
        }
    }

    // NG fix (crash 2026-11-12 10:20:52, a Sofia placed after Remove, MuFacialExpressionExtended -> game face
    // morphing on a plain BSTriShape "SofiaHeadHP"): the game's TESNPC::SetRace (1.6.1170 +3B7300) gives an NPC
    // moved to a race other than its originalRace a generated face and puts it in a table (+3C1D50 set / clear,
    // +3C1CD0 lookup) that turns its prebaked FaceGen head off. RaceMenu's ApplyPreset empties originalRace, so
    // the race change back (Remove) counts as a new change: the NPC stays in the table, every head of it is
    // built from its head part meshes, and a mod head mesh without morph shapes crashes face animation. Once it
    // is back in its own race: originalRace emptied and its table entry removed (1.6.1170 only, code checked).
    void ClearRaceChangeFace(RE::TESNPC* a_npc, RE::TESRace* a_race, const std::string& a_name)
    {
        if (!a_npc || !a_race || a_npc->race != a_race) {
            return;
        }
        a_npc->originalRace = nullptr;
        static const auto fns = []() -> std::pair<std::uintptr_t, std::uintptr_t> {
            if (REL::Module::get().version() != REL::Version(1, 6, 1170, 0)) {
                return { 0, 0 };
            }
            constexpr std::uint8_t setStart[] = { 0x48, 0x85, 0xC9, 0x0F, 0x84 };          // test rcx, rcx / je
            constexpr std::uint8_t getStart[] = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20 };    // push rbx / sub rsp, 20
            const auto             set = REL::Offset(0x3C1D50).address();
            const auto             get = REL::Offset(0x3C1CD0).address();
            if (std::memcmp(reinterpret_cast<const void*>(set), setStart, sizeof(setStart)) != 0 ||
                std::memcmp(reinterpret_cast<const void*>(get), getStart, sizeof(getStart)) != 0) {
                return { 0, 0 };
            }
            return { set, get };
        }();
        if (!fns.first) {
            logger::info("{} - race-change face not cleared (game is not 1.6.1170 or its code differs)", a_name);
            return;
        }
        using Get = std::uint32_t(RE::TESNPC*);
        using Set = void(RE::TESNPC*, void*, std::uint32_t);
        if (reinterpret_cast<Get*>(fns.second)(a_npc) != 0) {
            reinterpret_cast<Set*>(fns.first)(a_npc, nullptr, 0);  // 0 = remove (as SetRace does)
            logger::info("{} - race-change face removed: its own prebaked face is used again", a_name);
        }
    }

    // NG (user: "Remove should take the Erin preset off a taken-over NPC too"): the Erin race's skin and its
    // per-actor registrations (extra tints, glow head parts, animation) off, then Erin checks the actor again with
    // its own race - an Erin NPC gets its own Erin setup back, another race is dropped. REA (MuErinRace.dll
    // 1.4.28): interface [9] = SkinManager::UnRegisterActorSkin(actor), [5] = re-verify (RemoveErinActorMap +
    // ActorManager unregister + TrackingActors). Main thread.
    // NG fix (user: "make a fix" for the known limit): [5] does not drop the old preset's head-part positions
    // (kept per actor in Erin's actor data, co-saved) nor its tri morph (own map) - an NPC that is an Erin race by
    // its own race kept moved eyes / brows and the preset's face shape. a_oldPreset (the Erin preset that was on
    // it): first a reset preset is loaded through the interface's [7] (load with a part mask) with only head-part
    // positions (4) + tri morph (8): the same head-part slots as the old preset, all neutral (no move / rotation,
    // scale 1), TriMorphType Default (Files::ErinResetPreset). Before [5]: Erin only sets positions on an actor it
    // still counts as Erin (its cached answer, dropped by [5]).
    // (188) Waits while the game is paused (ErinWhenRunning).
    void ResetErin(RE::Actor* a_actor, const std::string& a_oldPreset)
    {
        if (g_erin && a_actor) {
            ErinWhenRunning(std::format("{} - Erin preset off", DisplayName(a_actor)), [actor = RE::NiPointer<RE::Actor>(a_actor), a_oldPreset]() { TakeErinOff(actor.get(), a_oldPreset); });
        }
    }

    // ResetErin's work, time running. Main thread.
    void TakeErinOff(RE::Actor* a_actor, const std::string& a_oldPreset)
    {
        auto vtbl = *reinterpret_cast<void***>(g_erin);
        // (173) Erin Presets off: none was loaded on it, so no reset preset either (a preset load is what crashes there)
        if (!ErinPresetBlocked()) {
            if (const auto reset = Files::ErinResetPreset(a_oldPreset); !reset.empty()) {
                reinterpret_cast<void (*)(void*, RE::Actor*, const char*, std::uint32_t)>(vtbl[7])(g_erin, a_actor, reset.c_str(), 4 | 8);
                Out(std::format("{} - Erin head-part positions + face shape (tri morph) of {} set back to neutral", DisplayName(a_actor), a_oldPreset));
            } else {
                logger::warn("{}: couldn't undo the Erin preset {} (eye / brow positions and face shape stay)", DisplayName(a_actor), a_oldPreset);
            }
        }
        reinterpret_cast<void (*)(void*, RE::Actor*)>(vtbl[9])(g_erin, a_actor);
        reinterpret_cast<void (*)(void*, RE::Actor*)>(vtbl[5])(g_erin, a_actor);
        Out(std::format("{} - Erin preset taken off (Erin skin + extra tints unregistered, checked again)", DisplayName(a_actor)));
    }
}
