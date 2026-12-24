#pragma once

// LFInternal - what the LF*.cpp files share (LF.cpp was split by feature in 2026-12): the slot state,
// settings and helpers that were file-local in LF.cpp, now in LF::detail. Declarations only; every
// definition stays in its LF*.cpp file. Not for other parts of the plugin (they use LF.h).

#include "LF.h"

#include "EslIds.h"
#include "Files.h"
#include "Hooks.h"
#include "Papyrus.h"
#include "Tint.h"
#include "Voice.h"

#include <shared_mutex>

// CommonLibSSE-NG 3.7 only declares TESPackageEvent (the event behind Papyrus OnPackageStart); layout as
// in powerof3's CommonLibSSE. We only read the actor and the type.
namespace RE
{
    struct TESPackageEvent
    {
        NiPointer<TESObjectREFR> actor;    // 00
        FormID                   package;  // 08
        std::uint32_t            type;     // 0C: 0 start, 1 change, 2 end
    };
    static_assert(sizeof(TESPackageEvent) == 0x10);
}

namespace LF
{
    namespace detail
    {
    }
    using namespace detail;
}

namespace LF::detail
{
    constexpr std::string_view kPlugin = "LazyFollowers.esp";

    // LazyFollowers.esp local form IDs. The esp is ESL-flagged (Tools/eslify.py renumbered its forms to
    // 0x800+); written here as the 0.42.3 IDs (Tools/esp.py on the old esp) and mapped with EslIds.h.
    constexpr RE::FormID kNPCsList = EslId(0x014F62);
    constexpr RE::FormID kStylesList = EslId(0x014F5F);
    constexpr RE::FormID kFemaleVoicesList = EslId(0x014F5D);
    constexpr RE::FormID kMaleVoicesList = EslId(0x014F5E);
    constexpr RE::FormID kSpellsList = EslId(0x033588);
    constexpr RE::FormID kClassesList = EslId(0x0479B5);
    constexpr RE::FormID kFaction = EslId(0x014F73);
    constexpr RE::FormID kCellMarker = EslId(0x014F61);  // REFR of _LazyFollowersCellMarker in the storage cell
    constexpr RE::FormID kRacesList = EslId(0x014F72);
    constexpr std::array<RE::FormID, static_cast<int>(Global::kCount)> kGlobalIDs{ EslId(0x060EF4), EslId(0x060EF2), EslId(0x060EF3), EslId(0x060EF5),
        EslId(0x0701F6) };
    static_assert(kNPCsList && kStylesList && kFemaleVoicesList && kMaleVoicesList && kSpellsList && kClassesList && kFaction && kCellMarker && kRacesList &&
                  kGlobalIDs[0] && kGlobalIDs[1] && kGlobalIDs[2] && kGlobalIDs[3] && kGlobalIDs[4]);
    constexpr std::array<int, static_cast<int>(Global::kCount)>        kGlobalDefaults{ 1, 0, 11, 1, 1 };  // values in the esp

    // Names the MCM showed for its form lists (its VMAD string arrays, same order as the lists).
    constexpr std::array<const char*, 18> kFemaleVoiceNames{ "EvenToned*", "Nord", "Commoner", "Commander", "Condescending*", "ElfHaughty", "DarkElf",
        "YoungEager*", "Sultry*", "Orc", "Khajiit", "Shrill", "Coward", "OldGrumpy", "OldKindly", "Argonian", "DarkElfCommoner", "Vampire" };
    constexpr std::array<const char*, 26> kMaleVoiceNames{ "EvenToned*", "Nord*", "EvenTonedAccented*", "YoungEager*", "ElfHaughty", "Commoner",
        "Commander", "DarkElf*", "Orc*", "CommonerAccented", "Brute*", "Drunk*", "Khajiit*", "SlyCynical", "Soldier", "Condescending", "Argonian*",
        "NordCommander", "Warlock", "OldGrumpy", "Coward", "OldKindly", "DarkElfCommoner", "bandit", "DarkElfCynical", "Guard" };
    constexpr std::array<const char*, 19> kClassNames{ "LazyClass", "Assassin", "Barbarian", "MageConjurer", "MageDestruction", "MageElemental",
        "MageNecro", "Monk", "Mystic", "NightBlade", "NightingGale", "Ranger", "Rogue", "Scout", "Sorcerer", "Spellsword", "Thief", "Warrior1H",
        "Warrior2H" };
    constexpr std::array<const char*, kStyles> kStyleDefaultNames{ "1H (spell)Sword", "Magic Archer", "1H tank", "Caster", "CombatStyle #4",
        "CombatStyle #5", "CombatStyle #6", "CombatStyle #7", "CombatStyle #8", "CombatStyle #9" };

    // Stats page values (Papyrus actor value names, for ForceActorValue) and skills.
    constexpr std::array<std::pair<const char*, RE::ActorValue>, kStatCount> kStats{ {
        { "WeaponSpeedMult", RE::ActorValue::kWeaponSpeedMult },
        { "BowSpeedBonus", RE::ActorValue::kBowSpeedBonus },
        { "AttackDamageMult", RE::ActorValue::kAttackDamageMult },
        { "SpeedMult", RE::ActorValue::kSpeedMult },
        { "DamageResist", RE::ActorValue::kDamageResist },
        { "MagicResist", RE::ActorValue::kResistMagic },
        { "Health", RE::ActorValue::kHealth },
        { "Stamina", RE::ActorValue::kStamina },
        { "Magicka", RE::ActorValue::kMagicka },
        { "HealRate", RE::ActorValue::kHealRate },
        { "StaminaRate", RE::ActorValue::kStaminaRate },
        { "MagickaRate", RE::ActorValue::kMagickaRate },
    } };
    constexpr std::array<std::pair<const char*, RE::ActorValue>, kSkillCount> kSkills{ {
        { "OneHanded", RE::ActorValue::kOneHanded },
        { "TwoHanded", RE::ActorValue::kTwoHanded },
        { "Marksman", RE::ActorValue::kArchery },
        { "Block", RE::ActorValue::kBlock },
        { "Smithing", RE::ActorValue::kSmithing },
        { "HeavyArmor", RE::ActorValue::kHeavyArmor },
        { "LightArmor", RE::ActorValue::kLightArmor },
        { "Pickpocket", RE::ActorValue::kPickpocket },
        { "Lockpicking", RE::ActorValue::kLockpicking },
        { "Sneak", RE::ActorValue::kSneak },
        { "Alchemy", RE::ActorValue::kAlchemy },
        { "Speechcraft", RE::ActorValue::kSpeech },
        { "Alteration", RE::ActorValue::kAlteration },
        { "Conjuration", RE::ActorValue::kConjuration },
        { "Destruction", RE::ActorValue::kDestruction },
        { "Illusion", RE::ActorValue::kIllusion },
        { "Restoration", RE::ActorValue::kRestoration },
        { "Enchanting", RE::ActorValue::kEnchanting },
    } };
    extern bool                                    g_formsFound;
    extern std::vector<RE::Actor*>                 g_actors;
    extern int                                     g_lfCount;
    extern std::vector<std::uint8_t> g_fullOnLoad;
    extern std::array<RE::TESGlobal*, static_cast<int>(Global::kCount)> g_globals;
    extern std::array<RE::TESCombatStyle*, kStyles> g_styles;
    extern std::array<std::array<float, kStyleValues>, kStyles> g_styleDefaults;
    extern RE::BGSListForm*  g_femaleVoicesList;
    extern RE::BGSListForm*  g_maleVoicesList;
    extern RE::BGSListForm*  g_spellsList;
    extern RE::BGSListForm*  g_classesList;
    extern RE::TESFaction*   g_faction;
    extern RE::TESFaction*   g_followerFaction;
    extern RE::TESObjectREFR* g_marker;
    extern RE::BGSColorForm* g_hairColor;
    extern RE::TESQuest*     g_fgtQuest;
    extern std::recursive_mutex g_lock;
    extern std::vector<Slot>    g_slots;
    extern std::array<std::string, kStyles> g_styleNames;
    extern std::vector<Choice>  g_extraFemaleVoices;
    extern std::vector<Choice>  g_extraMaleVoices;
    extern std::vector<RE::FormID> g_extraRaces;
    extern bool g_stylesEnabled;
    extern bool g_classesEnabled;
    extern bool g_autoEquip;
    extern bool g_includeEquip;
    extern std::atomic<bool> g_keepPending;
    extern std::unordered_set<int> g_stayPut;
    extern std::unordered_set<RE::FormID> g_restoring;
    extern bool g_allSpells;
    extern bool g_spellsEnabled;
    extern std::atomic<bool> g_fullInvPlayer;
    extern std::atomic<bool> g_fullInvNpc;
    extern std::atomic<bool>       g_safeMode;
    extern std::atomic<bool>       g_safeForced;
    extern std::vector<KeptFollower> g_keptHeld;
    extern std::set<int>           g_safeFull;
    extern std::atomic<bool>       g_keepClothes;
    extern std::shared_mutex       g_keepMutex;
    extern std::vector<RE::FormID> g_keepRefs;
    extern float g_scanRadius;
    extern int   g_nearbyRows;
    extern std::vector<float>         g_nearbyWidths;
    extern int                        g_presetRows;
    extern std::vector<float>         g_presetWidths;
    extern std::atomic<std::uint64_t> g_openKey;
    extern std::atomic<std::uint64_t> g_summonKey;
    extern std::atomic<std::uint64_t> g_summonAllKey;
    extern std::atomic<std::uint64_t> g_storeKey;
    extern std::atomic<std::uint64_t> g_savePresetKey;
    extern std::atomic<std::uint64_t> g_openInvKey;
    extern std::atomic<std::uint64_t> g_nearbyWinKey;
    extern std::atomic<std::uint64_t> g_equipKey;
    constexpr std::uint64_t        kSafeKeyDefault = 'R' | (static_cast<std::uint64_t>(kModAlt) << 32);  // Alt + R
    extern std::atomic<std::uint64_t> g_safeKey;
    extern std::shared_ptr<const Lists> g_lists;
    extern std::atomic<bool>     g_inGame;
    extern std::atomic<unsigned> g_generation;
    extern std::atomic<int>      g_selectRequest;
    extern std::atomic<bool>     g_selectMoved;
    extern std::mutex          g_crossLock;
    extern RE::ObjectRefHandle g_crosshair;
    extern RE::ObjectRefHandle g_lastCrossActor;
    extern std::mutex        g_snapLock;
    extern std::shared_ptr<const Snapshot> g_snap;
    extern std::atomic<bool> g_snapQueued;
    extern std::atomic<int>  g_snapSelected;
    extern std::mutex               g_nearbyLock;
    extern std::vector<NearbyActor> g_nearby;
    extern std::atomic<bool>        g_scanning;
    extern std::mutex  g_noticeLock;
    extern std::string g_notice;
    extern std::atomic<unsigned> g_noticeSerial;
    extern bool        g_noticeError;

    // ---- small helpers ----

    template <class T = RE::TESForm>
    T* Lookup(RE::FormID a_id)
    {
        return a_id ? RE::TESForm::LookupByID<T>(a_id) : nullptr;
    }
    RE::FormID IdOf(const RE::TESForm* a_form);
    std::string PresetKey(std::string a_preset);
    void Out(const std::string& a_text);
    void ApplyLogLevel();
    std::vector<RE::TESForm*> ListForms(RE::BGSListForm* a_list);
    RE::Actor* ActorOf(int a_slot);
    std::string DefaultName(int a_slot);
    bool IsReal(int a_slot);
    RE::Actor* CrosshairActor();
    extern std::atomic<RE::FormID> g_lastConsoleActor;
    RE::Actor* ConsoleActor();
    bool ConsoleHasSelection();
    std::string DisplayName(RE::TESObjectREFR* a_ref);
    int SlotOfActor(const RE::Actor* a_actor);
    bool Following(RE::Actor* a_actor);
    std::string WornLog(RE::Actor* a_actor);
    std::string BoneLog(RE::Actor* a_actor);
    std::string GearLog(RE::Actor* a_actor);

    // Diagnostics (144b, user pictures 2026-11-25: Vicky's belly stays out, naked too - not the clothes, and the belly
    // bone is back at rest): every body morph RaceMenu's NiOverride holds for a_actor - morph name, key (who set it:
    // a preset file, "OBody", a mod...) and value - one log line "<a_label> - body morphs: ...". Papyrus calls one
    // after another (GetMorphNames -> GetMorphKeys -> GetMorphValue); non-zero values only.
    struct MorphScan
    {
        RE::Actor*               actor = nullptr;
        std::string              label;
        std::vector<std::string> names;
        std::size_t              ni = 0;
        std::vector<std::string> keys;
        std::size_t              ki = 0;
        std::string              out;
        int                      count = 0;
    };
    std::vector<std::string> StringsOf(const Papyrus::Variable& a_var);
    void MorphNextKey(std::shared_ptr<MorphScan> a_s);
    void MorphNextName(std::shared_ptr<MorphScan> a_s);
    void MorphLog(RE::Actor* a_actor, std::string a_label);
    void OnMain(std::function<void()> a_fn);
    extern std::mutex                                                               g_timerLock;
    extern std::condition_variable                                                  g_timerWake;
    extern std::multimap<std::chrono::steady_clock::time_point, std::function<void()>> g_timerJobs;
    void TimerLoop();
    void After(float a_seconds, std::function<void()> a_fn);
    std::pair<float, std::string> NearestOther(RE::Actor* a_actor, const RE::NiPoint3& a_point);

    // (145j, log 2026-11-25 13:02: every summon put its follower on the same point, 120 units in front of you -
    // Vicky landed on Penny, and both got stuck breast / belly bones the moment the other's body appeared; CBPC
    // collides actors' bodies) where a summoned follower lands, as an offset from a_target: 120 units in front,
    // else the first point around it (40 degree steps, left / right) with no other loaded actor within kClearance.
    // Returns dx, dy and the angle from straight ahead (degrees).
    constexpr float kSummonFront = 120.0f;
    constexpr float kClearance = 70.0f;

    // A spot picked in the last 5 s counts as taken (the follower sent there may not have arrived yet:
    // Summon of several followers one after another). Main thread only.
    struct TakenSpot
    {
        RE::NiPoint3                          pos;
        std::chrono::steady_clock::time_point until;
    };
    extern std::vector<TakenSpot> g_takenSpots;
    std::tuple<float, float, int> FreeSpot(RE::Actor* a_actor, RE::TESObjectREFR* a_target);
    void TrackBones(RE::ActorHandle a_handle, std::string a_name, int a_step = 0);
    std::vector<RE::FormID> WornIds(RE::Actor* a_actor);
    void RememberWorn(int a_slot, RE::Actor* a_actor, bool a_overwrite);
    void Redress(int a_slot, int a_tries = 40);

    // NG fix (user crash log: skee64 SKSETaskApplyMorphNormals on a head still being built; "small head"):
    // RaceMenu rebuilds the head on a background thread after every SetRace / LoadCharacterEx, and our
    // passes (full apply, its lite pass, the summon's lite pass, the 3D-load pass) used to start within
    // ~50 ms of each other. Now one appearance pass per follower at a time, kSettle seconds after each
    // before the next; requests that come meanwhile are merged into one. Inside a pass a wait follows
    // every head rebuild (SetRace, then LoadCharacterEx before the body-only one).
    constexpr float kSettle = 1.0f;

    // A follower's appearance pass state (main thread only). gen = the load it belongs to (a load drops
    // timers, so a pass of an older load counts as finished).
    struct PassState
    {
        bool                                  running = false;
        unsigned                              gen = 0;
        std::chrono::steady_clock::time_point started{};
        bool                               pending = false;  // a request came while running: run it afterwards
        bool                               full = false;
        bool                               playerFace = false;
        bool                               body = false;
        std::vector<std::function<void()>> thens;
    };
    extern std::vector<PassState> g_passes;
    extern std::vector<std::uint8_t> g_resetLook;
    extern std::vector<std::chrono::steady_clock::time_point> g_freshUntil;
    extern std::vector<std::uint8_t> g_loadWait;
    extern std::vector<std::chrono::steady_clock::time_point> g_loadedAt;

    // (145i, log 2026-11-25 11:33:02: "HDT Belly" 0 -> 11 and a breast to 5 the moment our preset load ran 0.25 s
    // after the summoned follower's 3D appeared; stuck there) a lite pass loads the preset only once the 3D has
    // been there this long, so CBPC has settled on the new body first.
    constexpr float kPhysicsSettle = 1.5f;
    Papyrus::Chain::Step WaitStep(float a_seconds);
    void WaitLoaded(RE::Actor* a_actor, int a_tries, Papyrus::Done a_done);
    bool MuManaged(RE::Actor* a_actor);
    std::string MuConflict(RE::Actor* a_owner);
    extern std::atomic<unsigned> g_playerFaceTicket;
    void RefreshPlayerFace();
    void ApplyName(int a_slot, bool a_ref = true);
    void ApplySex(int a_slot);
    extern std::unordered_set<RE::FormID> g_dialogueVoices;
    void GiveFollowerDialogue(RE::BGSVoiceType* a_voice, bool a_female);

    // NG 1.2 (user video 2026-11-11 10-08-49: Sofia's body stayed dark with Ciel's preset): a real NPC can have
    // its own skin (NPC WNAM, Sofia: 020758C5), which wins over the race's skin - the preset race's body
    // textures were never used. While a real NPC entry has a preset its own skin is off (the race's skin is
    // used); otherwise (Remove, revert) it is back. Base NPC edit: not saved, set again on every load.
    constexpr float kSlotHeight = 1.0f;  // NAM6 of the 100 slot NPCs in LazyFollowers.esp
    void ApplyRealSkin(int a_slot);
    extern std::unordered_map<int, RE::BGSColorForm*> g_hairForms;
    void ApplyPresetHair(int a_slot, bool a_shown);
    void ApplyBase(int a_slot, bool a_ref = true);
    void CheckRelationship(RE::Actor* a_actor);
    Papyrus::Done PresetLoaded(Papyrus::Done a_done, std::string a_name, std::string a_preset, const char* a_fn, std::shared_ptr<std::atomic<bool>> a_ok);
    // ShowRaceMenu NPC (Full Global) keeps a follower's RaceMenu edit in its own file: which look and race to put on instead of
    // the slot's preset / race. The slot and the save keep the original ones, so without that mod the follower is as before.
    struct EditedLook
    {
        bool        mine = false;  // it takes care of this follower's race: the slot keeps its own
        std::string look;          // for RaceMenu's loaders instead of the preset ("" = the preset)
        std::string erin;          // Erin preset file, relative to Data\\SKSE\\Plugins ("" = the slot's)
        RE::FormID  race = 0;      // 0 = the slot's race
    };
    // a_apply: the look goes on now (it takes the old race's bone keys off first). May set the slot's race back to the
    // original one (saves from before the edits had their own file). Main thread.
    EditedLook AskEditedLook(int a_slot, bool a_apply);

    void SetRealFaceTint(RE::Actor* a_actor, const std::string& a_preset, const std::string& a_name, Papyrus::Done a_done);
    extern void*                   g_erin;
    constexpr std::uint32_t kErinRequest = 'MUER';
    constexpr std::uint32_t kErinMinVersion = 6;
    bool ErinNeedsCleanList();
    bool ErinPresetBlocked();
    bool CleanHeadPartList(RE::Actor* a_actor, std::string_view a_when);
    void WatchHeadParts();
    bool TimeFrozen();
    void ErinWhenRunning(std::string_view a_what, std::function<void()> a_fn);
    void ApplyErinPreset(int a_slot);
    void LoadErinPreset(int a_slot);
    bool RaceMenuOpen();
    void RefreshAppearance(int a_slot, bool a_full, bool a_playerFace = false, bool a_body = false, std::function<void()> a_then = {});
    // The scripts' refreshAppearance(fullRefresh): race, then the RaceMenu preset (full = menu flags,
    // lite = the flags used when an NPC loads; head-mesh presets use the preset / external functions),
    // then LoadCharacterEx with flag 2 (the scripts' "tattoo fix"). Runs as one Papyrus chain.
    // a_playerFace: afterwards refresh the player's face (after Apply / Summon, see RefreshPlayerFace).
    // a_body (NG, user): the preset's body morphs (flag 2) only in the pass right after a full apply; every
    // other lite pass (loads, summons) leaves the body alone, so a body changed later (OBody, RaceMenu
    // sliders - RaceMenu saves those itself) is kept instead of going back to the preset's.
    // a_then (main thread): runs once the whole chain has finished (Apply Settings: then summon).
    // NG: one pass per follower at a time (see kSettle); a request while one runs is merged and runs after
    // it. Followers whose look is Mu Dynamic NPC Replacer's get no pass (a_then still runs).
    void FinishPass(int a_slot, unsigned a_gen);
    void UpdateFollower(int a_slot, bool a_full, bool a_playerFace = false, bool a_body = false);

    // OnLoad of the actor script: a moment after the follower loads, update it. NG (user): the Apply Delay setting
    // is gone - a fixed 1 s (the esp's default); the lite pass also waits for the 3D itself (WaitLoaded).
    constexpr float kLoadDelay = 1.0f;
    void ScheduleUpdate(int a_slot, bool a_full, bool a_playerFace = false, bool a_body = false);

    // (145k, Docs/cbpc-structure.md; user: "build it") CBPC 1.7.3 binds an actor's physics ONCE (by form ID) and keeps raw
    // pointers to that 3D's nodes for its colliders; a new 3D (our Disable / MoveTo / Enable, Storage -> Summon, a
    // follower loading in again) is never re-bound, so the old body's colliders stay as phantoms inside the new
    // one: "HDT Belly" gets CBPC's belly bulge (up to 20), the breasts are pushed to their limits, until the next
    // cell change / load. CBPCPluginScript.ReloadConfig() (= console "cbpc reload") makes CBPC re-bind every actor
    // to its current 3D on its next frame. Called once, kCbpcRebindDelay after a follower's 3D loaded; several
    // loads in that time share one call (it re-reads CBPC's config files: a short hitch).
    constexpr float kCbpcRebindDelay = 0.75f;
    extern std::chrono::steady_clock::time_point g_cbpcRebindDue;
    void CbpcRebind(const std::string& a_why);
    void RemoveSlotSpells(int a_slot);
    void AddSlotSpell(int a_slot, RE::SpellItem* a_spell);
    RE::ActorValue StatAV(std::string_view a_name);
    void RestoreStats(int a_slot, const std::string& a_name = {});

    // NG 1.2 (user video 2026-11-11 10-17-22: Severa's face broken after Remove, mouth wide open): a RaceMenu
    // preset changes the base NPC's head parts, face morphs, hair colour, face texture, height and weight in
    // memory; ClearPreset does not put them back, so her own face mesh was built with Ciel's head parts.
    // Every unique NPC's own head data is kept as loaded (kDataLoaded, before any preset) and written back by
    // Remove / before another save is loaded (RestoreHeadData). Tint layers are not kept (NPCs with a face
    // mesh of their own use its baked texture).
    struct HeadData
    {
        std::vector<RE::BGSHeadPart*> parts;
        bool                          hasFace = false;
        RE::TESNPC::FaceData          face{};
        bool                          hasHead = false;
        RE::BGSColorForm*             hairColor = nullptr;
        RE::BGSTextureSet*            faceDetails = nullptr;
        float                         height = 1.0f;
        float                         weight = 50.0f;
        RE::Color                     bodyTint{};
        RE::TESNPC*                   faceNPC = nullptr;
        RE::TESObjectARMO*            skin = nullptr;    // NG fix: its own skin / outfit / voice as loaded (see OwnDefaults)
        RE::BGSOutfit*                outfit = nullptr;
        RE::BGSVoiceType*             voice = nullptr;
        RE::TESCombatStyle*           style = nullptr;   // NG (user: style / class on a taken-over NPC): its own ones
        RE::TESClass*                 npcClass = nullptr;
    };
    extern std::unordered_map<RE::FormID, HeadData> g_headData;
    void KeepHeadData();
    void KeepFollowerVoices();
    void OwnDefaults(const RE::TESNPC* a_npc, Slot& a_slot);
    bool RestoreHeadData(RE::TESNPC* a_npc);
    void RestoreRealHead(RE::TESNPC* a_npc, RE::FormID a_skin, const std::string& a_name);
    void RestoreRealBase(int a_slot, bool a_ref, bool a_head);
    void AddRaceMenuCleanup(Papyrus::Chain& a_chain, RE::Actor* a_actor);
    void ClearRaceChangeFace(RE::TESNPC* a_npc, RE::TESRace* a_race, const std::string& a_name);
    void ResetErin(RE::Actor* a_actor, const std::string& a_oldPreset);
    void TakeErinOff(RE::Actor* a_actor, const std::string& a_oldPreset);

    // NG (user video 2026-11-21 15-36-10: Sofia given back, then she teleported back to the player): a real NPC
    // that follows you through its own mod stays recruited there after a give-back, and that mod's catch-up
    // (Sofia: SofiaCatchUpEnabled / SofiaCatchUpDistance 3000) brings it back. Its own dismiss is used: every
    // quest it fills an alias of whose script has DismissFollower (vanilla FollowerScript clones, Sofia's
    // SofiaFollowerScript: DismissFollower(Int iMessage, Int iSayLine)). Main thread.
    struct DismissCall
    {
        RE::TESQuest* quest;
        std::string   script;
        std::uint32_t params;  // 0 or 2 (Int iMessage = -1 = no message, Int iSayLine = 0 = no line)
        std::string   alias;   // the ReferenceAlias property that holds the actor (Store: free again before a re-recruit)
    };
    std::vector<DismissCall> FindOwnDismiss(RE::Actor* a_actor);
    std::string OwnFollowerSystem(RE::Actor* a_actor);
    extern std::unordered_map<const RE::TESFile*, std::string> g_pluginFollowerScripts;
    // NG (user: "a warning when Override is used on such modded actors"): the script of a_actor's own follower system
    // ("" = none): the quest script with DismissFollower whose follower alias it fills now (FindOwnDismiss), else
    // one from a quest of its own plugin (not recruited yet - e.g. Sofia's SofiaFollowerScript). Main thread.
    // (130b) Only quests of the NPC's OWN plugin count: Skyrim's DialogueFollower (Skyrim.esm, NFF hooks it) has
    // DismissFollower too and holds Vicky (Cubbi, recruited by vanilla dialogue) - no warning for her. NPCs of the
    // base game files are skipped (Skyrim.esm would always match DialogueFollower).
    std::string PluginFollowerScript(const RE::TESFile* a_file);
    std::string OwnFollowerWarning(RE::Actor* a_actor, const std::string& a_name);
    std::string FollowState(RE::Actor* a_actor);

    // NG (user: Vicky = taken-over Cubbi kept following after Storage; log 2026-11-28: she was in NFF's aliases, not in
    // DialogueFollower) Nether's Follower Framework keeps its followers in its own quests - FindOwnDismiss does not
    // find them (no single follower alias property, and NFF's dismiss is RemoveFollower). NFF 2.8.6 (pex): quest
    // nwsFollowerController 0x00434F, nwsFollowerControllerScript.RemoveFollower(Actor, Int iMessage, Int iSayLine)
    // (-1 = no message, 0 = no line: runs RemoveAction at once) and RecruitFollower(Actor) (what NFF's own
    // DialogueFollowerScript.SetFollower calls). Main thread.
    constexpr std::string_view kNffFile = "nwsFollowerFramework.esp";
    constexpr std::string_view kNffScript = "nwsFollowerControllerScript";
    RE::TESQuest* NffController();
    bool NffHolds(RE::Actor* a_actor);
    void HideNffImport(int a_slot);
    extern std::chrono::steady_clock::time_point g_nffNextRecruit;
    void NffWatch(RE::ActorHandle a_handle, int a_checks, int a_try);
    void NffRecruit(RE::Actor* a_actor, int a_try = 0);
    std::string AliasQuests(RE::Actor* a_actor);
    void AddOwnDismiss(Papyrus::Chain& a_chain, RE::Actor* a_actor, bool a_nff = false, DismissCall* a_first = nullptr);
    extern std::unordered_set<RE::FormID> g_wwmRegistered;
    extern std::unordered_map<RE::FormID, std::string> g_wwmLastState;
    bool HasWayfarer();
    void WwmUnregister(RE::FormID a_id);
    void WwmSync();
    void WwmLoop();
    void SetKeepRefsLocked();
    void KeepLoop();
    void RestoreRealLook(RE::Actor* a_actor, RE::FormID a_race, RE::FormID a_skin, RE::FormID a_outfit, std::string a_erin = {}, std::vector<std::pair<RE::FormID, std::int32_t>> a_gear = {}, std::vector<RE::FormID> a_worn = {});
    void ResetSlot(int a_slot, std::function<void(Papyrus::Chain&)> a_then = {});
    void SummonTo(RE::Actor* a_actor, RE::TESObjectREFR* a_target, std::function<void()> a_then = {});
    std::vector<RE::TESBoundObject*> WornGear(RE::Actor* a_actor);
    void AddChoice(std::vector<Choice>& a_list, RE::FormID a_id, std::string a_name, int a_group = 0);
    int SpellSchool(RE::SpellItem* a_spell);
    std::string VoiceName(const RE::BGSVoiceType* a_v);
    std::string RaceName(const RE::TESRace* a_r);
    bool BaseGameRaceFile(const RE::TESFile* a_file);
    std::string RaceLabel(const RE::TESRace* a_r);
    std::string VoiceLabel(const RE::BGSVoiceType* a_v, std::string a_name);
    void BuildLists();
    std::shared_ptr<const Lists> CurrentLists();
    void Meet(RE::Actor* a_actor);
    void FillWhere(RE::Actor* a_actor, Snapshot& a_snap);
    void BuildSnapshot();

    // ---- co-save ----
    constexpr std::uint32_t kCosaveID = 'LFNG';
    constexpr std::uint32_t kRecSettings = 'SETS';
    constexpr std::uint32_t kRecStyles = 'STYL';
    constexpr std::uint32_t kRecMet = 'MEET';
    constexpr std::uint32_t kRecSlot = 'SLOT';
    constexpr std::uint32_t kRecSex = 'SEXF';  // NG 1.1: per active slot its ref + sex (1 = female)
    constexpr std::uint32_t kRecAdded = 'ADDF';  // NG 1.1: ref of a slot in the Followers list without a preset
    constexpr std::uint32_t kRecStats = 'STAT';  // NG 1.1: ref + Stats page values before they were changed
    constexpr std::uint32_t kRecKeep = 'KEEP';   // NG (user): ref of a slot with Keep in New Game ticked
    constexpr std::uint32_t kRecPreSummon = 'PSUM';  // NG (user): ref of a slot with Pre Summon ticked
    constexpr std::uint32_t kRecErin = 'ERIN';       // NG (user): ref + Erin Preset file of an active slot
    constexpr std::uint32_t kRecHome = 'HOME';       // (141b): ref of a taken-over NPC sent home by Storage
    constexpr std::uint32_t kRecDress = 'DRES';      // (142): ref + the gear it wore before Storage (put back on its summon)
    constexpr std::uint32_t kRecRejoin = 'RJIN';     // NG: ref + the follower system Storage dismissed it from (kind, quest, script, alias)
    constexpr std::uint32_t kRecRealText = 'RTXT';  // NG: a real NPC's own reference name data (after its REAL)
    constexpr std::uint32_t kRecOwnGear = 'OWNG';  // NG: ref + a real NPC's own gear taken off at the take-over (after its REAL)
    constexpr std::uint32_t kRecReal = 'REAL';   // NG 1.2: a real NPC entry: ref, base, its own name / race / sex (before SLOT...)
    constexpr std::uint32_t kVersion = 2;     // 2 = written with the ESL-flagged esp; 1 = old esp IDs (mapped on load)
    extern std::uint32_t           g_loadVersion;
    void WriteString(SKSE::SerializationInterface* a_intfc, const std::string& a_s);
    bool ReadString(SKSE::SerializationInterface* a_intfc, std::string& a_s);
    void WriteForm(SKSE::SerializationInterface* a_intfc, RE::FormID a_id);
    RE::FormID ReadForm(SKSE::SerializationInterface* a_intfc);
    void OnSave(SKSE::SerializationInterface* a_intfc);
    void ResetAll();

    // ---- Settings page file (LazyFollowersNGSettings.json) ----
    // The old mod kept these in the save (esp globals + MCM script); the user wants them like other SMF
    // mods: one file, the same in every save and a new game. Applied after every load / new game.
    // nullptr = not in the file (NG, user: Apply Delay removed; an old "ApplyDelay" entry is ignored)
    constexpr std::array<const char*, static_cast<int>(Global::kCount)> kGlobalKeys{ nullptr, "RMFullMode", "RMLiteMode",
        "LoggingMode", "Sandboxing" };
    void SaveSettings();
    void LoadUiSettings(const nlohmann::json& a_j);
    void LoadSettings();
    void OnRevert(SKSE::SerializationInterface*);
    void OnLoad(SKSE::SerializationInterface* a_intfc);

    // ---- events ----

    // Crosshair event sink: the reference under the crosshair (none when it leaves) + the last actor looked at.
    class CrosshairSink : public RE::BSTEventSink<SKSE::CrosshairRefEvent>
    {
    public:
        RE::BSEventNotifyControl ProcessEvent(const SKSE::CrosshairRefEvent* a_event, RE::BSTEventSource<SKSE::CrosshairRefEvent>*) override
        {
            std::lock_guard lock(g_crossLock);
            g_crosshair = a_event && a_event->crosshairRef ? a_event->crosshairRef->GetHandle() : RE::ObjectRefHandle{};
            if (auto actor = a_event && a_event->crosshairRef ? a_event->crosshairRef->As<RE::Actor>() : nullptr; actor && !actor->IsPlayerRef()) {
                g_lastCrossActor = actor->GetHandle();
            }
            return RE::BSEventNotifyControl::kContinue;
        }
    };

    // NG (user): Nearby Actors scans by itself after a save loads and when you enter a new cell, kScanDelay
    // seconds later (the NPCs there need to load first). Several requests in a row (walking through
    // exterior cells) end in one scan.
    constexpr float           kScanDelay = 2.0f;
    extern std::atomic<unsigned>     g_autoScanTicket;
    void AutoScanSoon();

    // The player entered a cell (PlayerCharacter's BGSActorCellEvent, kEnter): scan nearby NPCs soon.
    class CellSink : public RE::BSTEventSink<RE::BGSActorCellEvent>
    {
    public:
        RE::BSEventNotifyControl ProcessEvent(const RE::BGSActorCellEvent* a_event, RE::BSTEventSource<RE::BGSActorCellEvent>*) override
        {
            if (a_event && a_event->flags == RE::BGSActorCellEvent::CellFlag::kEnter && g_inGame.load()) {
                AutoScanSoon();
            }
            return RE::BSEventNotifyControl::kContinue;
        }
    };
    bool TakeLoadWait(int a_slot);

    constexpr int kLoadWaitTries = 240;  // 0.25 s each = 60 s
    void WaitForLoad(int a_slot, int a_tries);

    // A follower's 3D loaded = the actor script's OnLoad: update it after the apply delay.
    class LoadSink : public RE::BSTEventSink<RE::TESObjectLoadedEvent>
    {
    public:
        RE::BSEventNotifyControl ProcessEvent(const RE::TESObjectLoadedEvent* a_event, RE::BSTEventSource<RE::TESObjectLoadedEvent>*) override
        {
            if (!a_event || !a_event->loaded || !g_inGame.load()) {
                return RE::BSEventNotifyControl::kContinue;
            }
            int i = -1;
            {
                std::lock_guard lock(g_lock);
                for (int k = 0; k < static_cast<int>(g_slots.size()); ++k) {
                    if (g_slots[k].ref && g_slots[k].ref == a_event->formID) {
                        i = k;
                        break;
                    }
                }
            }
            if (i >= 0) {
                {
                    std::lock_guard lock(g_lock);
                    if (g_loadedAt.size() < g_slots.size()) {
                        g_loadedAt.resize(g_slots.size());
                    }
                    g_loadedAt[i] = std::chrono::steady_clock::now();  // (145i) for kPhysicsSettle
                }
                {
                    std::string who;
                    {
                        std::lock_guard lock(g_lock);
                        who = g_slots[i].name;
                    }
                    OnMain([who]() { CbpcRebind(who + "'s 3D loaded"); });  // (145k)
                }
                if (TakeLoadWait(i)) {
                    std::string name;
                    {
                        std::lock_guard lock(g_lock);
                        name = g_slots[i].name;
                    }
                    Out(std::format("{} - 3D-load event after the load - preset pass", name));
                }
                if (i < static_cast<int>(g_fullOnLoad.size()) && g_fullOnLoad[i]) {
                    g_fullOnLoad[i] = 0;
                    ScheduleUpdate(i, true);  // Apply to All while it was not loaded
                } else {
                    ScheduleUpdate(i, false);
                }
            }
            return RE::BSEventNotifyControl::kContinue;
        }
    };
    std::string StackLog();
    std::string OutfitLog(RE::Actor* a_actor);

    class EquipSink : public RE::BSTEventSink<RE::TESEquipEvent>
    {
    public:
        RE::BSEventNotifyControl ProcessEvent(const RE::TESEquipEvent* a_event, RE::BSTEventSource<RE::TESEquipEvent>*) override
        {
            if (!a_event || !a_event->actor || !g_inGame.load()) {
                return RE::BSEventNotifyControl::kContinue;
            }
            const auto  id = a_event->actor->GetFormID();
            std::string name;
            {
                std::lock_guard lock(g_lock);
                for (const auto& s : g_slots) {
                    if (s.ref && s.ref == id && s.Active()) {
                        name = s.name;
                        break;
                    }
                }
            }
            if (!name.empty()) {
                auto item = RE::TESForm::LookupByID(a_event->baseObject);
                auto a = a_event->actor->As<RE::Actor>();
                Out(std::format("{} - equip event: {} {} {:08X} (3D {}, disabled {}, teammate {}, {}) stack:{}", name, a_event->equipped ? "ON " : "OFF",
                    item ? item->GetName() : "?", a_event->baseObject, a_event->actor->Is3DLoaded(), a_event->actor->IsDisabled(),
                    a && a->IsPlayerTeammate(), OutfitLog(a), StackLog()));
            }
            return RE::BSEventNotifyControl::kContinue;
        }
    };

    // A follower's package started = the actor script's OnPackageStart: set its name again (the game
    // tends to drop it; the old script did the same).
    class PackageSink : public RE::BSTEventSink<RE::TESPackageEvent>
    {
    public:
        RE::BSEventNotifyControl ProcessEvent(const RE::TESPackageEvent* a_event, RE::BSTEventSource<RE::TESPackageEvent>*) override
        {
            if (!a_event || a_event->type != 0 || !g_inGame.load()) {
                return RE::BSEventNotifyControl::kContinue;
            }
            auto ref = a_event->actor.get();
            if (const int i = SlotOfActor(ref ? ref->As<RE::Actor>() : nullptr); i >= 0) {
                OnMain([i]() { ApplyName(i); });  // ApplyName only writes when the name differs
            }
            return RE::BSEventNotifyControl::kContinue;
        }
    };
    Files::NPCData ToNPCData(int a_slot);
    void ApplyNPCData(int a_slot, const Files::NPCData& a_n, bool a_summon = false);
    void WriteKeepFile();
    KeptFollower KeptEntry(const nlohmann::json& a_value);
    void RestoreKept();
    void TryRestoreKept(int a_tries);
    void RaceMenuClosed(std::string_view a_how = "changed in RaceMenu");
    extern std::atomic<bool> g_invShowAll;
    void ClearShowAllIfNotOpen();

    // RaceMenu (the game's RaceSex Menu) closed: race changes made in it become the slots' races, and a new game
    // that waits for its kept followers gets them. NG: a ContainerMenu closed ends Open Inventory's "show every item".
    class MenuSink : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
    {
    public:
        RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
        {
            if (a_event && !a_event->opening && a_event->menuName == RE::ContainerMenu::MENU_NAME) {
                g_invShowAll = false;
            }
            if (!a_event || a_event->opening || a_event->menuName != RE::RaceSexMenu::MENU_NAME) {
                return RE::BSEventNotifyControl::kContinue;
            }
            OnMain([]() { RaceMenuClosed(); });
            if (g_keepPending.load()) {
                Out("Keep in New Game: RaceMenu closed - followers come back in 0.5 s");
                After(0.5f, []() { TryRestoreKept(30); });
            }
            return RE::BSEventNotifyControl::kContinue;
        }
    };

    // (175, user: a Nexus crash log while talking to a follower - game code, faction condition, no clue which follower
    // or voice) the player activates (talks to) one of our followers: one log line with who, race and voice, so the
    // next crash log has its context in LazyFollowersNG.log (written at once: the log flushes on every info line).
    class ActivateSink : public RE::BSTEventSink<RE::TESActivateEvent>
    {
    public:
        RE::BSEventNotifyControl ProcessEvent(const RE::TESActivateEvent* a_event, RE::BSTEventSource<RE::TESActivateEvent>*) override
        {
            auto player = RE::PlayerCharacter::GetSingleton();
            if (!a_event || !player || a_event->actionRef.get() != player || !a_event->objectActivated) {
                return RE::BSEventNotifyControl::kContinue;
            }
            auto actor = a_event->objectActivated->As<RE::Actor>();
            if (!actor || SlotOfActor(actor) < 0) {
                return RE::BSEventNotifyControl::kContinue;
            }
            // a form's name for the log: editor ID when the game keeps it, else form ID + plugin
            const auto formName = [](const RE::TESForm* a_form) -> std::string {
                if (!a_form) {
                    return "none";
                }
                const char* ed = a_form->GetFormEditorID();
                const auto  file = a_form->GetFile(0);
                return std::format("{} {:08X} ({})", ed && ed[0] ? ed : "", a_form->GetFormID(), file ? file->GetFilename() : "?"sv);
            };
            const auto npc = actor->GetActorBase();
            const auto voice = npc ? npc->voiceType : nullptr;
            // (180, user: NFF's talk options missing on a new game, there after a save load) the follower state the
            // follower / NFF topics check: teammate, CurrentFollowerFaction rank, NFF's follower faction (nwsFF_FollowerFac,
            // its topics' condition) and NFF alias
            std::string state = std::format("teammate {}", actor->IsPlayerTeammate() ? "yes" : "no");
            auto        dh = RE::TESDataHandler::GetSingleton();
            if (auto cff = RE::TESForm::LookupByID<RE::TESFaction>(0x0005C84E)) {
                state += actor->IsInFaction(cff) ? std::format(", CurrentFollowerFaction rank {}", actor->GetFactionRank(cff, false)) : ", not in CurrentFollowerFaction";
            }
            if (auto nffFac = dh ? dh->LookupForm<RE::TESFaction>(0x016EB3, kNffFile) : nullptr) {
                bool inAlias = false;
                if (auto extra = actor->extraList.GetByType<RE::ExtraAliasInstanceArray>()) {
                    RE::BSReadLockGuard lock(extra->lock);
                    for (auto inst : extra->aliases) {
                        auto file = inst && inst->quest ? inst->quest->GetFile(0) : nullptr;
                        inAlias = inAlias || (file && _stricmp(std::string(file->GetFilename()).c_str(), kNffFile.data()) == 0);
                    }
                }
                state += std::format(", NFF follower faction {}, NFF alias {}", actor->IsInFaction(nffFac) ? "yes" : "NO", inAlias ? "yes" : "no");
            }
            logger::info("Talk: {} {:08X} - race {}, voice {}{} | {}", DisplayName(actor), actor->GetFormID(), formName(actor->GetRace()), formName(voice),
                voice && Voice::IsModded(voice) ? " (modded voice: its mod's lines can show)" : "", state);
            return RE::BSEventNotifyControl::kContinue;
        }
    };
}

namespace LF
{
    void LoadForms();
    bool FormsFound();
    void RaceResetByShowRaceMenu();
    void ForEachFollowerPreset(const std::function<void(RE::FormID, const std::string&, const std::string&)>& a_fn);
    void InstallSinks();
    void RegisterCosave();
    void InitErin();
    void OnGameLoaded();
    void OnLeaveGame(bool a_safe);
    void OnNewGame(bool a_safe);
    void OnGameSaved();
    void SetPreSummon(int a_slot, bool a_on);
    void SetKeep(int a_slot, bool a_on);
    bool InGame();
    void RequestSnapshot(int a_selected);
    std::shared_ptr<const Snapshot> GetSnapshot();
    int SlotCount();
    void OnFollowersPageOpened();
    int TakeSelect(bool* a_moved);
    unsigned GameLoads();
    void AddFollower();
    bool Nickname(RE::FormID a_ref, std::string& a_from, std::string& a_to);
    void RebuildLists();
    unsigned NoticeSerial();
    std::string Notice(bool& a_error);
    void ClearNotice();
    void SetNotice(std::string a_text, bool a_error);
    int GetGlobal(Global a_g);
    void SetGlobal(Global a_g, int a_value, bool a_save);
    void SaveSettingsFile();
    int GlobalDefault(Global a_g);
    bool StylesEnabled();
    void SetStylesEnabled(bool a_on);
    bool ClassesEnabled();
    void SetClassesEnabled(bool a_on);
    bool SpellsEnabled();
    void SetSpellsEnabled(bool a_on);
    bool FullInventoryPlayer();
    void SetFullInventoryPlayer(bool a_on);
    bool FullInventoryNPC();
    void SetFullInventoryNPC(bool a_on);
    bool KeepClothes();
    void SetKeepClothes(bool a_on);
    bool HasShowRaceMenuNPC();
    bool SafeMode();
    bool SafeModeForced();
    std::vector<KeptFollower> KeptHeldBack();
    void ForgetKept(const KeptFollower& a_who);
    void SetSafeMode(bool a_on);
    float ScanRadius();
    void SetScanRadius(float a_meters);
    void ResetSettings();
    void LoadEarlySettings();
    KeyBinding OpenWindowKey();
    void SetOpenWindowKey(KeyBinding a_key);
    KeyBinding SummonKey();
    void SetSummonKey(KeyBinding a_key);
    KeyBinding SummonAllKey();
    void SetSummonAllKey(KeyBinding a_key);
    KeyBinding StoreKey();
    void SetStoreKey(KeyBinding a_key);
    KeyBinding SavePresetKey();
    void SetSavePresetKey(KeyBinding a_key);
    KeyBinding OpenInventoryKey();
    void SetOpenInventoryKey(KeyBinding a_key);
    KeyBinding EquipKey();
    void SetEquipKey(KeyBinding a_key);
    KeyBinding SafeKey();
    KeyBinding SafeKeyDefault();
    void SetSafeKey(KeyBinding a_key);
    KeyBinding NearbyWindowKey();
    void SetNearbyWindowKey(KeyBinding a_key);
    std::vector<float> NearbyWidths();
    void SetNearbyWidths(const std::vector<float>& a_widths);
    std::vector<float> PresetWidths();
    void SetPresetWidths(const std::vector<float>& a_widths);
    int PresetRows();
    void SetPresetRows(int a_rows);
    int NearbyRows();
    void SetNearbyRows(int a_rows);
    bool AutoEquip();
    void SetAutoEquip(bool a_on);
    bool IncludeEquipment();
    void SetIncludeEquipment(bool a_on);
    bool AllSpellsLoaded();
}

namespace LF::detail
{
    bool NextToPlayer(RE::Actor* a_actor);

    // NG 1.2 (user: "Ciel's gear, drop Sofia's - for all modded voices"): taking over, the real NPC drops its own
    // armor / weapons / ammo (quest items stay), then gets everything the slot follower carried and wears what
    // it wore. Its default outfit is off meanwhile (ApplyRealSkin), so the game does not dress it again;
    // Remove puts the outfit back on.
    // NG: returns what a_to dropped (form + count) and which of those it wore - a real NPC keeps them in its entry
    // (Slot::ownGear) and gets them back on give-back (user: Sofia naked after a give-back).
    struct DroppedGear
    {
        std::vector<std::pair<RE::FormID, std::int32_t>> items;
        std::vector<RE::FormID>                          worn;
    };
    DroppedGear TransferGear(RE::Actor* a_from, RE::Actor* a_to);
    void KeepOwnGear(int a_real, DroppedGear a_own);
    void CaptureText(RE::Actor* a_actor, Slot& a_slot);
    // NG 1.2: a real NPC entry's base NPC back to the name and sex it had when it was added (Remove, and
    // before another save is loaded - base NPC edits stay in memory between loads). a_ref: also its display name.
    // a_head: also its skin + head data when its head is not shown.
    void RestoreText(RE::Actor* a_actor, const Slot& a_slot);
    int ClaimReal(RE::Actor* a_actor);
    RE::Actor* FindVoiceOwner(RE::BGSVoiceType* a_voice);
    void StoreSlot(int a_slot);
    // Fix (user log, 2nd try): on a follower fresh from storage, Apply Settings' MoveTo did nothing - right
    // after it returned the follower was still in storage (11104 units away), and waiting did not help -
    // while Summon NPC pressed AFTER the preset was applied worked at once. So Apply Settings now does the
    // full apply first and summons afterwards (what worked by hand); a summon that leaves the follower
    // away is tried again (a_tries times, 0.25 s apart). Then the usual lite pass.
    void SummonUntilArrived(int a_slot, int a_tries);
}

namespace LF
{
    void Apply(int a_from, ApplyRequest a_req);
    void MoveOverride(int a_holder, int a_slot, ApplyRequest a_req);
    void SetStyle(int a_slot, int a_style);
    void SetClass(int a_slot, RE::FormID a_class);
    void Summon(int a_slot);
    void ResetPovHold();
    extern std::atomic<RE::FormID> g_invActor;
    std::string_view InventoryMenuFor(RE::FormID a_ref);
    RE::FormID InventoryOpenFor();
    void OpenInventory(RE::FormID a_ticked, int a_tries);
}

namespace LF::detail
{

// NG (user: "the Inventory doesn't show everything" - chose to patch the game's menu, outfit items too). The game's
// ContainerMenu lists only entries its item filter (ID 51171) accepts: that filter hides non-playable / nameless
// items (item test ID 51818) and, in NPC mode, subtracts the NPC's outfit items. RE (1.6.1170 dump, capstone):
// Docs/game-inventory-menu-re.md. Our hook on the filter's two calls (51156+0xA6 full build, 51157+0xA8 refresh):
// for the NPC's side of a ContainerMenu opened by Open Inventory, the filter runs with mode 0 (no outfit / steal
// part) and an entry the item test rejected is shown anyway. Other containers, trades, looting stay vanilla.
    // The context ContainerMenu 51144 / 51146 builds for the filter (read from the disassembly).
    struct ContainerFilter
    {
        RE::TESObjectREFR* target;         // 00 the container / NPC
        std::uint32_t      mode;           // 08 ContainerMode: 2 = steal, 3 = NPC mode (the outfit part)
        std::int32_t       unk0C;          // 0C
        bool               containerSide;  // 10 true = the target's list, false = the player's
        bool               ownedOnly;      // 11
    };
    static_assert(offsetof(ContainerFilter, containerSide) == 0x10);

    using FilterFn = bool (*)(ContainerFilter*, RE::InventoryEntryData*);
    using ItemTestFn = bool (*)(RE::InventoryEntryData*);
    extern FilterFn   g_filter;
    extern ItemTestFn g_itemTest;
    bool ShowAnyway(RE::InventoryEntryData* a_entry);
    bool ContainerFilterHook(ContainerFilter* a_ctx, RE::InventoryEntryData* a_entry);
    bool InventoryItemTestHook(RE::InventoryEntryData* a_entry);

    // NG 1.5.5 (user, from ShowRaceMenu NPC 0.5.7; idea from Follower Equip Control, GPLv3 - no code copied):
    // Inventory Equip Toggle + click (or Take / Give) in a living NPC's trade window: the NPC's side = the NPC puts the
    // weapon / armor / ammo / torch on or takes it off (no transfer); your side = given, then put on. Hooked at the
    // ContainerMenu transfer's (ID 51141) 3 calls: 51132+0xD4, 51133+0xCD, 51153+0xCF. a_mode 0 = yours -> NPC,
    // 1 = NPC -> yours. Just equips - the NPC's AI / outfit may put its own gear back later.
    using TransferFn = bool (*)(RE::ContainerMenu*, RE::TESBoundObject**, std::uint16_t, std::uint8_t);
    extern TransferFn g_transfer[3];
    bool Equippable(RE::TESBoundObject* a_obj);
    bool EquipKeyDown(RE::ContainerMenu* a_menu);
    RE::Actor* TradeActor(RE::ContainerMenu* a_menu);
    std::pair<std::int32_t, bool> Holding(RE::Actor* a_actor, RE::TESBoundObject* a_obj);
    void RefreshTradeLists(RE::FormID a_actor);

    // One transfer call, hooked (I = which of the 3 calls).
    template <std::size_t I>
    bool TransferHook(RE::ContainerMenu* a_menu, RE::TESBoundObject** a_item, std::uint16_t a_count, std::uint8_t a_mode)
    {
        auto obj = a_item ? *a_item : nullptr;
        auto actor = a_menu && a_count && a_mode <= 1 && Equippable(obj) && EquipKeyDown(a_menu) ? TradeActor(a_menu) : nullptr;
        if (!actor) {
            return g_transfer[I](a_menu, a_item, a_count, a_mode);
        }
        auto eq = RE::ActorEquipManager::GetSingleton();
        if (a_mode == 1) {  // the NPC's side: on / off, no transfer
            if (Holding(actor, obj).second) {
                eq->UnequipObject(actor, obj, nullptr, 1, nullptr, false, false, true, true);
                Out(std::format("{} {:08X} took off {} (Inventory Equip Toggle)", actor->GetName(), actor->GetFormID(), obj->GetName()));
            } else {
                eq->EquipObject(actor, obj, nullptr, 1, nullptr, false, false, true, true);
                Out(std::format("{} {:08X} put on {} (Inventory Equip Toggle)", actor->GetName(), actor->GetFormID(), obj->GetName()));
            }
            RefreshTradeLists(actor->GetFormID());
            return false;
        }
        const bool given = g_transfer[I](a_menu, a_item, a_count, a_mode);  // your side: give it, then put it on
        if (Holding(actor, obj).first > 0) {
            eq->EquipObject(actor, obj, nullptr, 1, nullptr, false, false, true, true);
            Out(std::format("{} {:08X} got and put on {} (Inventory Equip Toggle)", actor->GetName(), actor->GetFormID(), obj->GetName()));
            RefreshTradeLists(actor->GetFormID());
        }
        return given;
    }
    bool IsCallTo(std::uintptr_t a_at, std::uintptr_t a_target);

    // (193) The game's "raw form ID of a plugin -> form ID in this load order" (AE 14667, SE 14509), as its SEQ reader calls it.
    using SeqFormFn = void (*)(std::uint32_t*, RE::TESFile*);
    extern SeqFormFn g_seqForm;
    void SeqFormHook(std::uint32_t* a_id, RE::TESFile* a_file);

    // NG (150, user: a follower stored naked came back dressed; logs 2026-11-28 01:11-01:52 with equip stacks; RE in
    // Docs/nff-structure.md): when an NPC's outfit is set up again (3D load, cell attach, MoveTo - id 24725 calls at
    // +0x156) the game's NPC outfit update (id 418622) puts on the default outfit and then, for every body slot,
    // the best armor / clothes it carries. Our followers' clothes are yours to choose: with Keep Clothes on, that
    // call is skipped for an active follower. Args (from the call): TESNPC, the actor, 4 bool flags (2 on the stack).
    using OutfitUpdateFn = void (*)(void*, RE::TESObjectREFR*, std::uint64_t, std::uint64_t, std::uint64_t, std::uint64_t);
    extern OutfitUpdateFn g_outfitUpdate;
    void OutfitUpdateHook(void* a_npc, RE::TESObjectREFR* a_ref, std::uint64_t a3, std::uint64_t a4, std::uint64_t a5, std::uint64_t a6);
}

namespace LF
{
    void InstallOutfitHook();
    void InstallNffSeqFix();
    void LogNffSeqFix();
    void InstallInventoryHook();
    void SummonSelected();
    void Store(int a_slot);
    void StoreSelected();
    void TeleportTo(int a_slot);
    void Dismiss(int a_slot);
    void CopyKit(int a_slot);
    void RefreshAll();
    void SummonAll(bool a_notify);
    void SendTravel();
    void ToggleSpell(int a_slot, RE::FormID a_spell);
    void SetStat(int a_slot, const char* a_avName, float a_value);
    void ResetStat(int a_slot, const char* a_avName);
    void ResetAllStats(int a_slot);
    void LoadAllSpells();
    RE::TESCombatStyle* GetStyleForm(int a_index);
    std::array<float, kStyleValues> StyleDefaults(int a_index);
    std::array<float, kStyleValues> ReadStyle(const RE::TESCombatStyle* a_s);
    void WriteStyle(RE::TESCombatStyle* a_s, const std::array<float, kStyleValues>& v);
    void SetStyleName(int a_index, std::string a_name);
    void ResetStyle(int a_index);
    void SaveConfig();
    void LoadConfig();
    void SaveAllNPCs();
    void SaveEachNPC();
    void LoadAllNPCs();
    void LoadNPCPreset(int a_slot, std::string a_file);
    void ScanNearby();
    bool Scanning();
    std::vector<NearbyActor> Nearby();
    PickNow PickRefs();
    void AddNearby(RE::FormID a_ref);
    void SavePreset(RE::FormID a_ref, std::string a_name, bool a_notify);
}
