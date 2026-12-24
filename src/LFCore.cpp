// LFCore - Lazy Followers' shared state and basic helpers (split from LF.cpp): the slot list, form
// lookups, actor / name helpers, diagnostic logs (worn gear, bones, body morphs), main-thread timers
// (OnMain / After), free spots next to the player and the gear a follower wore (Redress).

#include "LFInternal.h"

namespace LF::detail
{

    // ---- forms (kDataLoaded) ----
    bool                                    g_formsFound = false;
    std::vector<RE::Actor*>                 g_actors;  // the slots' actors (persistent references); nullptr for real NPC entries
    int                                     g_lfCount = 0;  // NG 1.2: g_slots = the esp's slots, then kRealSlots real NPC entries
    // main thread only (NG perf): Apply to All for a follower whose 3D is not loaded = its full apply when it
    // loads.
    std::vector<std::uint8_t> g_fullOnLoad;
    std::array<RE::TESGlobal*, static_cast<int>(Global::kCount)> g_globals{};
    std::array<RE::TESCombatStyle*, kStyles> g_styles{};
    std::array<std::array<float, kStyleValues>, kStyles> g_styleDefaults{};
    RE::BGSListForm*  g_femaleVoicesList = nullptr;
    RE::BGSListForm*  g_maleVoicesList = nullptr;
    RE::BGSListForm*  g_spellsList = nullptr;
    RE::BGSListForm*  g_classesList = nullptr;
    RE::TESFaction*   g_faction = nullptr;
    RE::TESFaction*   g_followerFaction = nullptr;  // Skyrim CurrentFollowerFaction
    RE::TESObjectREFR* g_marker = nullptr;
    RE::BGSColorForm* g_hairColor = nullptr;        // RaceMenu.esp 801 (the scripts' rmHairColor)
    RE::TESQuest*     g_fgtQuest = nullptr;         // Follower Goes on a Trip's FGTDialogueQuest

    // ---- state (main thread writes; the menu copies it under the lock) ----
    std::recursive_mutex g_lock;
    std::vector<Slot>    g_slots;
    std::array<std::string, kStyles> g_styleNames;
    std::vector<Choice>  g_extraFemaleVoices;  // voices met (crosshair NPCs / config), saved in the co-save
    std::vector<Choice>  g_extraMaleVoices;
    std::vector<RE::FormID> g_extraRaces;      // non-playable races met (crosshair NPCs / config)
    bool g_stylesEnabled = true;               // MCM property _LazyFollowersCombatStyleEnabled (esp: true)
    bool g_classesEnabled = true;              // _LazyFollowersClassEnabled (esp: true)
    bool g_autoEquip = false;
    bool g_includeEquip = true;  // NG (user): Copy Kit also copies the armor / weapons you wear (off: only the rest)
    std::atomic<bool> g_keepPending{ false };  // a new game waits for RaceMenu to close, then gets the kept followers
    std::unordered_set<int> g_stayPut;  // main thread: real NPC entries whose next full apply must not bring them to the player
    std::unordered_set<RE::FormID> g_restoring;  // main thread: real NPCs whose give-back (RestoreRealLook) still runs
    bool g_allSpells = false;
    bool g_spellsEnabled = true;               // new (Settings): off greys out the Spells page
    // NG (user): Settings > Full Inventory Player / NPC - the inventory hooks' every-item lists (read by the hooks)
    // (185, user: a Nexus report took the shown body / script items for a bug) both off by default
    std::atomic<bool> g_fullInvPlayer{ false };
    std::atomic<bool> g_fullInvNpc{ false };
    // NG (150, user: "Storage doesn't keep the current equip state"): Settings > Keep Clothes - the game's outfit update
    // (OutfitUpdateHook) is skipped for active followers. g_keepRefs = their refs, read by the hook on any thread
    // (own lock, never held while calling the game; taken after g_lock, never before it).
    std::atomic<bool>       g_safeMode{ false };  // (190) no presets are put on followers
    std::atomic<bool>       g_safeForced{ false };  // (203) the Safe Mode key was held for this load: on until the next one
    std::vector<KeptFollower> g_keptHeld;     // (203) kept followers Safe Mode left out of this new game (Followers page list); g_lock
    std::set<int>           g_safeFull;           // (190) slots whose full pass Safe Mode held back (main thread)
    std::atomic<bool>       g_keepClothes{ true };
    std::shared_mutex       g_keepMutex;
    std::vector<RE::FormID> g_keepRefs;
    float g_scanRadius = kDefaultScanRadius;   // Nearby Actors scan radius (metres)
    int   g_nearbyRows = kDefaultNearbyRows;   // Nearby Actors table rows before it scrolls
    std::vector<float>         g_nearbyWidths;  // Nearby Actors column widths (empty = default)
    int                        g_presetRows = kDefaultNearbyRows;  // NG (user): Settings > Presets table rows before it scrolls
    std::vector<float>         g_presetWidths;  // ... and its column widths (empty = default)
    std::atomic<std::uint64_t> g_openKey{ 0 };  // Open Window hotkey: vk | mods << 32 (read by the hotkey thread)
    std::atomic<std::uint64_t> g_summonKey{ 0 };  // Summon hotkey, same layout
    std::atomic<std::uint64_t> g_summonAllKey{ 0 };  // Summon All hotkey, same layout
    std::atomic<std::uint64_t> g_storeKey{ 0 };      // NG (user): Storage hotkey, same layout
    std::atomic<std::uint64_t> g_savePresetKey{ 0 };  // Save Player Preset hotkey, same layout
    std::atomic<std::uint64_t> g_openInvKey{ 0 };     // NG (user): Open Inventory hotkey, same layout
    std::atomic<std::uint64_t> g_nearbyWinKey{ 0 };   // NG (user): Nearby Actors Window hotkey, same layout
    std::atomic<std::uint64_t> g_equipKey{ VK_CONTROL };  // NG 1.5.5 (user): Inventory Equip Toggle, same layout; Ctrl by default
    std::atomic<std::uint64_t> g_safeKey{ kSafeKeyDefault };  // (203, user): Safe Mode hold key, same layout; Alt + R by default
    std::shared_ptr<const Lists> g_lists = std::make_shared<Lists>();

    std::atomic<bool>     g_inGame{ false };
    std::atomic<unsigned> g_generation{ 0 };  // bumped on every load / revert: old delayed jobs stop
    std::atomic<int>      g_selectRequest{ -1 };
    std::atomic<bool>     g_selectMoved{ false };  // the request comes from a take-over / give-back (Apply)

    std::mutex          g_crossLock;
    RE::ObjectRefHandle g_crosshair;       // under the crosshair now (none when it leaves)
    RE::ObjectRefHandle g_lastCrossActor;  // NG (user): the last actor (not you) under the crosshair - kept when it leaves

    std::mutex        g_snapLock;
    std::shared_ptr<const Snapshot> g_snap = std::make_shared<Snapshot>();
    std::atomic<bool> g_snapQueued{ false };
    std::atomic<int>  g_snapSelected{ 0 };

    std::mutex               g_nearbyLock;
    std::vector<NearbyActor> g_nearby;
    std::atomic<bool>        g_scanning{ false };

    std::mutex  g_noticeLock;
    std::string g_notice;
    std::atomic<unsigned> g_noticeSerial{ 0 };  // NG: bumped by every SetNotice
    bool        g_noticeError = false;

    RE::FormID IdOf(const RE::TESForm* a_form) { return a_form ? a_form->GetFormID() : 0; }

    // A slot's preset is the bare name ("Ciel", the MCM's parsePreset): RaceMenu's CharGen.Load*Ex add
    // "SKSE\Plugins\CharGen\Exported\<name>.jslot" and "Textures\CharGen\Exported\<name>.dds" themselves.
    // Build 1.0.0 stored "../Exported/<name>", which broke the tint path (face lost its textures); strip it.
    std::string PresetKey(std::string a_preset)
    {
        constexpr std::string_view kOld = "../Exported/";
        if (a_preset.starts_with(kOld)) {
            a_preset.erase(0, kOld.size());
        }
        return a_preset;
    }

    // Log line (the scripts' dout). NG (user): Logging is an on / off toggle now - the old "Console" mode
    // (console printing) is gone; off = only warnings and errors reach the log (ApplyLogLevel).
    void Out(const std::string& a_text) { logger::info("{}", a_text); }

    // The log level follows the Logging toggle (global _LazyFollowersTraceMode): 2 (off) = warnings and errors
    // only, else everything.
    void ApplyLogLevel()
    {
        const auto g = g_globals[static_cast<int>(Global::kTrace)];
        const bool errorsOnly = g && g->value > 1.5f;
        if (auto log = spdlog::default_logger()) {
            log->set_level(errorsOnly ? spdlog::level::warn : spdlog::level::info);
        }
    }

    // Every form in a FormList (esp entries + ones scripts added), in GetAt order.
    std::vector<RE::TESForm*> ListForms(RE::BGSListForm* a_list)
    {
        std::vector<RE::TESForm*> out;
        if (!a_list) {
            return out;
        }
        for (auto f : a_list->forms) {
            out.push_back(f);
        }
        if (a_list->scriptAddedTempForms) {
            for (auto id : *a_list->scriptAddedTempForms) {
                out.push_back(RE::TESForm::LookupByID(id));
            }
        }
        return out;
    }

    // The slot's actor. NG 1.2: a real NPC entry's actor is looked up by its reference each time (it can be
    // unloaded); nullptr when it is not in the game right now or the entry is free.
    RE::Actor* ActorOf(int a_slot)
    {
        if (a_slot < 0 || a_slot >= static_cast<int>(g_actors.size())) {
            return nullptr;
        }
        if (g_actors[a_slot]) {
            return g_actors[a_slot];
        }
        RE::FormID ref = 0;
        {
            std::lock_guard lock(g_lock);
            if (a_slot < static_cast<int>(g_slots.size()) && g_slots[a_slot].real) {
                ref = g_slots[a_slot].ref;
            }
        }
        return ref ? RE::TESForm::LookupByID<RE::Actor>(ref) : nullptr;
    }

    // A slot's default name (a real NPC: its own name).
    std::string DefaultName(int a_slot)
    {
        std::lock_guard lock(g_lock);
        return a_slot >= 0 && a_slot < static_cast<int>(g_slots.size()) ? g_slots[a_slot].defaultName : std::string{};
    }

    // NG 1.2: a_slot is a real NPC entry (Slot::real).
    bool IsReal(int a_slot)
    {
        std::lock_guard lock(g_lock);
        return a_slot >= 0 && a_slot < static_cast<int>(g_slots.size()) && g_slots[a_slot].real;
    }

    // The last actor you looked at (Nearby Actors picks it up by itself).
    RE::Actor* CrosshairActor()
    {
        std::lock_guard lock(g_crossLock);
        auto            ref = g_lastCrossActor.get();
        return ref ? ref->As<RE::Actor>() : nullptr;
    }

    std::atomic<RE::FormID> g_lastConsoleActor{ 0 };  // NG: the last actor (not you) clicked in the console

    // The console's target actor (nullptr: nothing selected in the console). NG fix (user video 08-19-05: Vicky
    // clicked in the console, then a click on her hit the light beam in front of her - FXAmbBeamDust01 - and the
    // crosshair won again): while ANY reference is selected in the console it is the console's turn; a non-actor
    // selection keeps the last actor clicked there.
    RE::Actor* ConsoleActor()
    {
        auto ref = RE::Console::GetSelectedRef();
        if (!ref) {
            return nullptr;
        }
        if (auto actor = ref->As<RE::Actor>()) {
            if (!actor->IsPlayerRef()) {
                g_lastConsoleActor = actor->GetFormID();
                return actor;
            }
        }
        const auto last = g_lastConsoleActor.load();
        return last ? RE::TESForm::LookupByID<RE::Actor>(last) : nullptr;
    }

    // Something (actor or not) is selected in the console right now.
    bool ConsoleHasSelection() { return static_cast<bool>(RE::Console::GetSelectedRef()); }

    std::string DisplayName(RE::TESObjectREFR* a_ref)
    {
        if (!a_ref) {
            return {};
        }
        const char* n = a_ref->GetDisplayFullName();
        return n && *n ? n : std::format("{:08X}", a_ref->GetFormID());
    }

    // The slot (esp slot or real NPC entry) of a_actor, -1 = none. By reference ID (= a slot's ref).
    int SlotOfActor(const RE::Actor* a_actor)
    {
        if (!a_actor) {
            return -1;
        }
        const auto      id = a_actor->GetFormID();
        std::lock_guard lock(g_lock);
        for (int i = 0; i < static_cast<int>(g_slots.size()); ++i) {
            if (g_slots[i].ref == id) {
                return i;
            }
        }
        return -1;
    }

    bool Following(RE::Actor* a_actor)
    {
        return a_actor && g_followerFaction && a_actor->GetFactionRank(g_followerFaction, false) >= 1;
    }

    // Diagnostics (user: followers' clothes come off after a load / storage): the armor, weapons and ammo a_actor
    // wears right now, for the log. Main thread.
    std::string WornLog(RE::Actor* a_actor)
    {
        if (!a_actor) {
            return "worn: (no actor)";
        }
        std::string list;
        int         n = 0;
        auto inv = a_actor->GetInventory([](RE::TESBoundObject& a_obj) { return a_obj.IsArmor() || a_obj.IsWeapon() || a_obj.IsAmmo(); });
        for (auto& [obj, data] : inv) {
            if (obj && data.second && data.second->IsWorn()) {
                const char* name = obj->GetName();
                list += std::format("{}{} {:08X}", n++ ? ", " : "", name && *name ? name : "?", obj->GetFormID());
            }
        }
        return std::format("worn {}: {}", n, n ? list : "nothing");
    }

    // Diagnostics (144, user: the belly sticks out after a summon / re-dress - "CBPC belly bone?"): the belly and
    // breast nodes of a_actor's 3rd-person skeleton - local position (what CBPC / physics move) and scale (RaceMenu
    // / morph transforms), for the log. Main thread.
    std::string BoneLog(RE::Actor* a_actor)
    {
        auto root = a_actor ? a_actor->Get3D(false) : nullptr;
        if (!root) {
            return "bones: (no 3D)";
        }
        std::string out = "bones:";
        for (const char* name : { "NPC L Breast", "NPC R Breast" }) {
            auto node = root->GetObjectByName(name);
            if (!node) {
                out += std::format(" [{}: none]", name);
                continue;
            }
            const auto& t = node->local.translate;
            out += std::format(" [{}: pos {:.2f} {:.2f} {:.2f}, scale {:.2f}]", name, t.x, t.y, t.z, node->local.scale);
        }
        // (144c, user video 00-57-25: the belly still sticks out while "NPC Belly" is back at rest and no body
        // morph is set) EVERY node whose name has "belly" in it (UBE / 3BA / SMP / CBPC have more belly bones)
        std::function<void(RE::NiAVObject*)> walk = [&](RE::NiAVObject* a_obj) {
            if (!a_obj) {
                return;
            }
            std::string n = a_obj->name.c_str();
            std::string low = n;
            std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (low.find("belly") != std::string::npos) {
                const auto& t = a_obj->local.translate;
                out += std::format(" [{}: pos {:.2f} {:.2f} {:.2f}, scale {:.2f}]", n, t.x, t.y, t.z, a_obj->local.scale);
            }
            if (auto node = a_obj->AsNode()) {
                for (auto& child : node->GetChildren()) {
                    walk(child.get());
                }
            }
        };
        walk(root);
        // (145d, user: "log her genital bone") CBPC's belly bulge (HDT Belly) is pushed while a BellyBulgeNodes node
        // (TNG / SOS "Genitals01" first) is in the vagina collider: every node whose name has "genital" or "vagina"
        // in it, as its position in the pelvis' frame (same numbers wherever she stands / looks), to see whether her
        // own penis sits inside her after a summon
        auto pelvis = root->GetObjectByName("NPC Pelvis [Pelv]");
        if (!pelvis) {
            out += " [NPC Pelvis [Pelv]: none]";
            return out;
        }
        const auto inv = pelvis->world.rotate.Transpose();
        const float s = pelvis->world.scale > 0.0f ? pelvis->world.scale : 1.0f;
        std::function<void(RE::NiAVObject*)> genitals = [&](RE::NiAVObject* a_obj) {
            if (!a_obj) {
                return;
            }
            std::string n = a_obj->name.c_str();
            std::string low = n;
            std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (low.find("genital") != std::string::npos || low.find("vagina") != std::string::npos) {
                const auto rel = (inv * (a_obj->world.translate - pelvis->world.translate)) / s;
                out += std::format(" [{}: {:.1f} {:.1f} {:.1f} from pelvis]", n, rel.x, rel.y, rel.z);
            }
            if (auto node = a_obj->AsNode()) {
                for (auto& child : node->GetChildren()) {
                    genitals(child.get());
                }
            }
        };
        genitals(root);
        // (145e, log 01:37: her own penis stayed in front of her pelvis even after a summon) CBPC counts OTHER actors'
        // BellyBulgeNodes too: every loaded actor near her (you included) whose "Genitals0x" bones come within 30
        // units of her pelvis, in her pelvis' frame
        auto checkOther = [&](RE::Actor* a_other) {
            if (!a_other || a_other == a_actor) {
                return;
            }
            auto oroot = a_other->Get3D(false);
            if (!oroot || a_other->GetPosition().GetDistance(a_actor->GetPosition()) > 300.0f) {
                return;
            }
            for (int k = 1; k <= 6; ++k) {
                auto g = oroot->GetObjectByName(std::format("NPC Genitals0{} [Gen0{}]", k, k));
                if (!g) {
                    continue;
                }
                const auto rel = (inv * (g->world.translate - pelvis->world.translate)) / s;
                if (rel.Length() <= 30.0f) {
                    out += std::format(" [OTHER {} Gen0{}: {:.1f} {:.1f} {:.1f} from her pelvis]", DisplayName(a_other), k, rel.x, rel.y, rel.z);
                }
            }
        };
        checkOther(RE::PlayerCharacter::GetSingleton());
        if (auto pl = RE::ProcessLists::GetSingleton()) {
            for (auto& h : pl->highActorHandles) {
                if (auto other = h.get()) {
                    checkOther(other.get());
                }
            }
        }
        return out;
    }

    // Worn gear + belly / breast bones in one log text (the diagnostics lines of load, preset pass and summon).
    std::string GearLog(RE::Actor* a_actor) { return WornLog(a_actor) + "; " + BoneLog(a_actor); }

    std::vector<std::string> StringsOf(const Papyrus::Variable& a_var)
    {
        std::vector<std::string> out;
        if (a_var.IsArray()) {
            if (auto arr = a_var.GetArray()) {
                for (std::uint32_t i = 0; i < arr->size(); ++i) {
                    if ((*arr)[i].IsString()) {
                        out.emplace_back((*arr)[i].GetString());
                    }
                }
            }
        }
        return out;
    }

    void MorphNextKey(std::shared_ptr<MorphScan> a_s)
    {
        if (a_s->ki >= a_s->keys.size()) {
            ++a_s->ni;
            MorphNextName(a_s);
            return;
        }
        const RE::BSFixedString name(a_s->names[a_s->ni]);
        const RE::BSFixedString key(a_s->keys[a_s->ki]);
        const bool ok = Papyrus::CallStatic("NiOverride", "GetMorphValue", [a_s](const Papyrus::Variable& a_v) {
            const float v = a_v.IsFloat() ? a_v.GetFloat() : 0.0f;
            if (std::fabs(v) > 0.001f) {
                a_s->out += std::format(" [{} / {} = {:.3f}]", a_s->names[a_s->ni], a_s->keys[a_s->ki], v);
                ++a_s->count;
            }
            ++a_s->ki;
            MorphNextKey(a_s);
        }, static_cast<RE::TESObjectREFR*>(a_s->actor), name, key);
        if (!ok) {
            Out(std::format("{} - body morphs: GetMorphValue call failed", a_s->label));
        }
    }

    void MorphNextName(std::shared_ptr<MorphScan> a_s)
    {
        if (a_s->ni >= a_s->names.size()) {
            Out(std::format("{} - body morphs ({} set):{}", a_s->label, a_s->count, a_s->count ? a_s->out : " none"));
            return;
        }
        const RE::BSFixedString name(a_s->names[a_s->ni]);
        const bool ok = Papyrus::CallStatic("NiOverride", "GetMorphKeys", [a_s](const Papyrus::Variable& a_v) {
            a_s->keys = StringsOf(a_v);
            a_s->ki = 0;
            MorphNextKey(a_s);
        }, static_cast<RE::TESObjectREFR*>(a_s->actor), name);
        if (!ok) {
            Out(std::format("{} - body morphs: GetMorphKeys call failed", a_s->label));
        }
    }

    void MorphLog(RE::Actor* a_actor, std::string a_label)
    {
        if (!a_actor || !Papyrus::HasFunction("NiOverride", "GetMorphNames") || !Papyrus::HasFunction("NiOverride", "GetMorphKeys") ||
            !Papyrus::HasFunction("NiOverride", "GetMorphValue")) {
            Out(std::format("{} - body morphs: NiOverride morph functions not found", a_label));
            return;
        }
        if (!Papyrus::GameReady()) {  // (199) a pass starts while the save still loads: only this log line is skipped, no warning
            Out(std::format("{} - body morphs: not read, the game is still loading", a_label));
            return;
        }
        auto s = std::make_shared<MorphScan>();
        s->actor = a_actor;
        s->label = std::move(a_label);
        Papyrus::CallStatic("NiOverride", "GetMorphNames", [s](const Papyrus::Variable& a_v) {
            s->names = StringsOf(a_v);
            s->ni = 0;
            MorphNextName(s);
        }, static_cast<RE::TESObjectREFR*>(a_actor));
    }

    // Runs a_fn on the main thread (SKSE task).
    void OnMain(std::function<void()> a_fn)
    {
        SKSE::GetTaskInterface()->AddTask([fn = std::move(a_fn)]() { fn(); });
    }

    // Delayed jobs (NG perf): one timer thread runs them in time order (was one new thread per job, many at
    // once when a save with several followers loads).
    std::mutex                                                               g_timerLock;
    std::condition_variable                                                  g_timerWake;
    std::multimap<std::chrono::steady_clock::time_point, std::function<void()>> g_timerJobs;

    void TimerLoop()
    {
        std::unique_lock lock(g_timerLock);
        for (;;) {
            if (g_timerJobs.empty()) {
                g_timerWake.wait(lock);
                continue;
            }
            const auto due = g_timerJobs.begin()->first;
            if (std::chrono::steady_clock::now() < due) {
                g_timerWake.wait_until(lock, due);  // woken early by a sooner job, or due now
                continue;
            }
            auto fn = std::move(g_timerJobs.begin()->second);
            g_timerJobs.erase(g_timerJobs.begin());
            lock.unlock();
            OnMain(std::move(fn));
            lock.lock();
        }
    }

    // Runs a_fn on the main thread after a_seconds, unless a game was loaded meanwhile.
    void After(float a_seconds, std::function<void()> a_fn)
    {
        static std::once_flag started;
        std::call_once(started, []() { std::thread(TimerLoop).detach(); });
        const unsigned gen = g_generation.load();
        const auto     due = std::chrono::steady_clock::now() + std::chrono::milliseconds(static_cast<int>(std::max(0.0f, a_seconds) * 1000.0f));
        {
            std::lock_guard lock(g_timerLock);
            g_timerJobs.emplace(due, [gen, fn = std::move(a_fn)]() {
                if (gen == g_generation.load() && g_inGame.load()) {
                    fn();
                }
            });
        }
        g_timerWake.notify_one();
    }


    // (145j) The loaded actor (you included, a_actor itself not) closest to a_point: distance and name.
    std::pair<float, std::string> NearestOther(RE::Actor* a_actor, const RE::NiPoint3& a_point)
    {
        std::pair<float, std::string> best{ 1.0e9f, {} };
        auto check = [&](RE::Actor* a_other) {
            if (!a_other || a_other == a_actor || a_other->IsDisabled() || !a_other->Is3DLoaded()) {
                return;
            }
            if (const float d = a_other->GetPosition().GetDistance(a_point); d < best.first) {
                best = { d, DisplayName(a_other) };
            }
        };
        check(RE::PlayerCharacter::GetSingleton());
        if (auto pl = RE::ProcessLists::GetSingleton()) {
            for (auto& h : pl->highActorHandles) {
                if (auto other = h.get()) {
                    check(other.get());
                }
            }
        }
        return best;
    }
    std::vector<TakenSpot> g_takenSpots;

    std::tuple<float, float, int> FreeSpot(RE::Actor* a_actor, RE::TESObjectREFR* a_target)
    {
        constexpr float kDeg = 3.14159265f / 180.0f;
        const float     facing = a_target->GetAngleZ();  // radians, 0 = north (+Y), clockwise
        const auto      base = a_target->GetPosition();
        const auto      now = std::chrono::steady_clock::now();
        std::erase_if(g_takenSpots, [now](const TakenSpot& t) { return t.until < now; });
        std::tuple<float, float, int> pick{ kSummonFront * std::sin(facing), kSummonFront * std::cos(facing), 0 };  // all taken: in front
        for (int deg : { 0, -40, 40, -80, 80, -120, 120 }) {
            const float        ang = facing + deg * kDeg;
            const float        dx = kSummonFront * std::sin(ang);
            const float        dy = kSummonFront * std::cos(ang);
            const RE::NiPoint3 p(base.x + dx, base.y + dy, base.z);
            const bool         reserved = std::any_of(g_takenSpots.begin(), g_takenSpots.end(),
                        [&p](const TakenSpot& t) { return t.pos.GetDistance(p) < kClearance; });
            if (!reserved && NearestOther(a_actor, p).first >= kClearance) {
                pick = { dx, dy, deg };
                break;
            }
        }
        g_takenSpots.push_back({ RE::NiPoint3(base.x + std::get<0>(pick), base.y + std::get<1>(pick), base.z), now + std::chrono::seconds(5) });
        return pick;
    }

    // Diagnostics (145h, user: belly / breasts randomly stuck after a summon, not the outfit, not SMP, re-equip
    // doesn't help, another Storage -> Summon does): one short line every 0.25 s for 8 s after a summon - the 3D
    // root's address (a new one = the 3D was rebuilt) and the breast / HDT Belly offsets - to see at which step
    // (3D creation, re-dress, LoadCharacterEx) the bones jump.
    void TrackBones(RE::ActorHandle a_handle, std::string a_name, int a_step)
    {
        auto ptr = a_handle.get();
        auto a = ptr.get();
        if (!a || a_step > 32) {
            return;
        }
        std::string line = std::format("{} - track {:.2f} s:", a_name, a_step * 0.25f);
        auto root = a->Get3D(false);
        if (!root) {
            line += " no 3D";
        } else {
            line += std::format(" 3D {:X}", reinterpret_cast<std::uintptr_t>(root) & 0xFFFFFF);
            for (const char* n : { "NPC L Breast", "NPC R Breast", "HDT Belly" }) {
                if (auto node = root->GetObjectByName(n)) {
                    const auto& t = node->local.translate;
                    line += std::format(" | {} {:.1f} {:.1f} {:.1f}", n, t.x, t.y, t.z);
                }
            }
            // (145j) a body overlapping hers pushes these bones (CBPC collision between actors)
            if (const auto [d, who] = NearestOther(a, a->GetPosition()); !who.empty()) {
                line += std::format(" | nearest {} {:.0f}", who, d);
            }
        }
        Out(line);
        After(0.25f, [a_handle, a_name, a_step]() { OnMain([a_handle, a_name, a_step]() { TrackBones(a_handle, a_name, a_step + 1); }); });
    }
    // ---- per-follower game changes (main thread) ----

    // (142, user: "the enable and disable we added causes the actors to unequip their armor"; log 2026-11-22: Vicky
    // bare right after the summon's Disable / MoveTo / Enable, Ciel / Vicky bare as soon as they loaded in from
    // home) a follower whose 3D is built new by one of our moves loses the armor / weapons it wore. What it wears is
    // remembered before the move (Storage, summon, Override apply) and put back once it has loaded again.
    std::vector<RE::FormID> WornIds(RE::Actor* a_actor)
    {
        std::vector<RE::FormID> out;
        if (!a_actor) {
            return out;
        }
        // (142b) playable items only: non-playable ones (HDTSMPObjectBase / HDTSmpCollision...) are put on and
        // swapped by their own physics mod - re-equipping an old one would fight it
        auto inv = a_actor->GetInventory([](RE::TESBoundObject& a_obj) { return (a_obj.IsArmor() || a_obj.IsWeapon() || a_obj.IsAmmo()) && a_obj.GetPlayable(); });
        for (auto& [obj, data] : inv) {
            if (obj && data.second && data.second->IsWorn()) {
                out.push_back(obj->GetFormID());
            }
        }
        return out;
    }

    // Remembers what a_slot's actor wears now. a_overwrite false: a list already there (e.g. from Storage) is kept.
    void RememberWorn(int a_slot, RE::Actor* a_actor, bool a_overwrite)
    {
        if (!a_actor || a_slot < 0) {
            return;
        }
        auto            ids = WornIds(a_actor);
        std::lock_guard lock(g_lock);
        if (a_slot < static_cast<int>(g_slots.size()) && (a_overwrite || g_slots[a_slot].dress.empty())) {
            g_slots[a_slot].dress = std::move(ids);
        }
    }

    // Puts a_slot's remembered gear back on once its actor is enabled with 3D (checked 4x a second, 10 s at most;
    // not there by then: the list stays for the next summon). Only items it still has and does not wear.
    void Redress(int a_slot, int a_tries)
    {
        auto actor = ActorOf(a_slot);
        if (!actor) {
            return;
        }
        std::vector<RE::FormID> ids;
        {
            std::lock_guard lock(g_lock);
            if (a_slot >= static_cast<int>(g_slots.size()) || g_slots[a_slot].dress.empty()) {
                return;
            }
            ids = g_slots[a_slot].dress;
        }
        if (!actor->Is3DLoaded() || actor->IsDisabled()) {
            if (a_tries > 0) {
                After(0.25f, [a_slot, a_tries]() { OnMain([a_slot, a_tries]() { Redress(a_slot, a_tries - 1); }); });
            }
            return;
        }
        {
            std::lock_guard lock(g_lock);
            g_slots[a_slot].dress.clear();
        }
        auto       mgr = RE::ActorEquipManager::GetSingleton();
        const auto worn = WornIds(actor);
        auto       inv = actor->GetInventory();
        int        n = 0;
        int        gone = 0;
        for (auto id : ids) {
            auto obj = RE::TESForm::LookupByID<RE::TESBoundObject>(id);
            if (!mgr || !obj || std::find(worn.begin(), worn.end(), id) != worn.end()) {
                continue;
            }
            if (auto it = inv.find(obj); it == inv.end() || it->second.first <= 0) {
                ++gone;  // given away / taken meanwhile
                continue;
            }
            mgr->EquipObject(actor, obj, nullptr, 1, nullptr, false, false, false, true);  // not queued: worn when the pass end reads it
            ++n;
        }
        if (n || gone) {  // (142b) the list is kept after every pass: no line when everything was still on
            Out(std::format("{} - re-dressed: {} of {} remembered items put back on ({} no longer in its inventory); {}", DisplayName(actor), n, ids.size(), gone, BoneLog(actor)));
        }
        if (n) {  // diagnostics (144): the bones once the new body mesh is attached and physics ran a moment
            After(1.0f, [a_slot]() {
                OnMain([a_slot]() {
                    if (auto a = ActorOf(a_slot)) {
                        Out(std::format("{} - 1 s after the re-dress: {}", DisplayName(a), BoneLog(a)));
                    }
                });
            });
        }
    }
}
