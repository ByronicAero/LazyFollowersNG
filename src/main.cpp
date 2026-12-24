// main - Lazy Followers NG's entry point and SKSE message handling.

#include "Hotkey.h"
#include "LF.h"
#include "LipLog.h"
#include "Menu.h"
#include "Status.h"
#include "Voice.h"

namespace
{
    // Opens Documents/My Games/Skyrim Special Edition/SKSE/LazyFollowersNG.log (new file each launch).
    void SetupLog()
    {
        auto dir = logger::log_directory();
        if (!dir) {
            return;
        }
        // CommonLib's game-name lookup returns "Skyrim.INI" on some runtimes (1.6.1170), so pin the folder.
        auto skseDir = dir->parent_path().parent_path() / "Skyrim Special Edition" / "SKSE";
        std::error_code ec;
        std::filesystem::create_directories(skseDir, ec);
        auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>((skseDir / "LazyFollowersNG.log").string(), true);
        auto log = std::make_shared<spdlog::logger>("global", spdlog::sinks_init_list{ std::move(sink), Status::Sink() });  // NG 1.5.5: + Plugin Status
        log->set_level(spdlog::level::info);
        log->flush_on(spdlog::level::info);
        log->set_pattern("[%H:%M:%S.%e] [%l] %v");
        spdlog::set_default_logger(std::move(log));
    }

    // NG 1.3.3: messages from ShowRaceMenu NPC - 'SRRR' {ref, race}: its Reset Lazy Follower set the follower's race
    // back; the slot takes it (else the next apply would put the race from its last RaceMenu Done back).
    // NG 1.3.4: 'SRLQ' = ShowRaceMenu NPC asks which actors are Lazy Followers (it read only the keep file before, so a
    // follower without Keep in New Game looked like a plain NPC to it). Same layout in ShowRaceMenu NPC's RealMenu.cpp.
    struct LfFollowersQuery
    {
        std::uint32_t version = 1;
        bool          answered = false;
        void*         ctx = nullptr;
        void (*add)(void* a_ctx, RE::FormID a_ref, const char* a_preset, const char* a_erinPreset) = nullptr;
        bool asksForLooks = false;  // version 2: this LF NG asks for edited looks ('LFLK', LF::EditedLook)
    };
    constexpr std::uint32_t kQueryV1Size = 0x18;  // up to add

    void OnShowRaceMenuMessage(SKSE::MessagingInterface::Message* a_message)
    {
        if (a_message && a_message->type == 'SRRR' && a_message->dataLen >= 2 * sizeof(RE::FormID) && a_message->data) {
            const auto ids = static_cast<const RE::FormID*>(a_message->data);
            logger::info("ShowRaceMenu NPC: race of {:08X} reset to {:08X}", ids[0], ids[1]);
            LF::RaceResetByShowRaceMenu();
        } else if (a_message && a_message->type == 'SRLQ' && a_message->dataLen >= kQueryV1Size && a_message->data) {
            auto query = static_cast<LfFollowersQuery*>(a_message->data);
            if (query->version >= 1 && query->add) {
                LF::ForEachFollowerPreset([query](RE::FormID a_ref, const std::string& a_preset, const std::string& a_erin) {
                    query->add(query->ctx, a_ref, a_preset.c_str(), a_erin.c_str());
                });
                query->answered = true;
                if (query->version >= 2 && a_message->dataLen >= sizeof(LfFollowersQuery)) {
                    query->asksForLooks = true;
                }
            }
        }
    }

    // kPostLoad = SMF pages + window and the hotkey reader (every plugin is loaded then), kPostPostLoad = the Erin race's
    // interface, kDataLoaded = LazyFollowers.esp's forms + events,
    // kPostLoadGame / kNewGame = in game (refresh the followers; a new game: Keep in New Games), kSaveGame = Keep in
    // New Games file, kPreLoadGame = leaving the current game.
    void OnMessage(SKSE::MessagingInterface::Message* a_message)
    {
        switch (a_message->type) {
        case SKSE::MessagingInterface::kPostLoad:
            LF::LoadEarlySettings();
            LF::InstallNffSeqFix();  // (193) before the game reads the plugins
            // NG 1.3.3: ShowRaceMenu NPC (optional) - its Reset Lazy Follower sends the race it set back
            if (LF::HasShowRaceMenuNPC()) {  // (199) not installed: SKSE would log an error for it
                SKSE::GetMessagingInterface()->RegisterListener("ShowRaceMenu NPC", OnShowRaceMenuMessage);
            }
            Menu::Register();
            Hotkey::Start();
            break;
        case SKSE::MessagingInterface::kPostPostLoad:
            Status::CheckRaceMenu();  // (172) RaceMenu 0.5 beta warning - before InitErin (173: Erin Preset off with it)
            LF::InitErin();  // NG (user): Erin Preset (the Erin race's extra preset)
            break;
        case SKSE::MessagingInterface::kDataLoaded:
            LF::LoadForms();
            LF::LogNffSeqFix();
            if (LF::FormsFound()) {
                LF::InstallSinks();
                Voice::Install();  // modded voices: follower lines in that voice
                LipLog::Install();  // (146b) diagnostics: voice line / lip sync log
                LF::InstallInventoryHook();  // NG (user): Open Inventory shows every item
                LF::InstallOutfitHook();     // NG (150, user): Keep Clothes
                Voice::StartOwnerScan();  // modded follower voices from the plugin files (Override box)
            }
            break;
        case SKSE::MessagingInterface::kPreLoadGame:
            LF::OnLeaveGame(Hotkey::SafeModeHeld());
            break;
        case SKSE::MessagingInterface::kPostLoadGame:
            // NG (SKSE source, Hooks_SaveLoad.cpp): the message's data is the load's result - a failed load is not
            // treated as a loaded game (no follower refresh on whatever is left in memory)
            if (reinterpret_cast<std::uintptr_t>(a_message->data) != 0) {
                LF::OnGameLoaded();
            } else {
                logger::warn("The save didn't load, so followers weren't updated");
            }
            break;
        case SKSE::MessagingInterface::kNewGame:
            LF::OnNewGame(Hotkey::SafeModeHeld());
            break;
        case SKSE::MessagingInterface::kSaveGame:
            LF::OnGameSaved();
            break;
        default:
            break;
        }
    }
}

// Entry point: SKSE calls this when LazyFollowersNG.dll loads; the rest waits for SKSE's messages.
SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
    SKSE::Init(a_skse);
    SetupLog();
    logger::info("Lazy Followers NG {} loading", SKSE::PluginDeclaration::GetSingleton()->GetVersion().string("."sv));

    LF::RegisterCosave();
    if (!SKSE::GetMessagingInterface()->RegisterListener(OnMessage)) {
        logger::error("Couldn't connect to SKSE - Lazy Followers NG won't work. Is SKSE up to date?");
        return false;
    }
    return true;
}
