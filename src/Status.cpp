// Status - NG 1.5.5 (user: "a Plugin Status section for Lazy Followers NG, below Behaviour", like ShowRaceMenu NPC's):
// an spdlog sink next to the log file keeps every warning / error the plugin logs in memory, one row per distinct text
// (with a count and the time of the first one); the Settings page shows them under "Plugin Status". Nothing is written
// anywhere. Mods(): the mods this plugin has its own handling for and whether each is installed (same section).

#include "Status.h"

#include <spdlog/sinks/base_sink.h>

namespace Status
{
    namespace
    {
        constexpr std::size_t kMaxRows = 200;  // a runaway warning can't grow the list without end

        std::mutex       g_lock;
        std::vector<Row> g_rows;
        bool             g_raceMenuBeta = false;  // (173) set by CheckRaceMenu: skee64.dll is 0.5.x

        // The sink: warnings and errors only.
        class WarningSink : public spdlog::sinks::base_sink<std::mutex>
        {
        protected:
            void sink_it_(const spdlog::details::log_msg& a_msg) override
            {
                if (a_msg.level < spdlog::level::warn) {
                    return;
                }
                std::string text(a_msg.payload.data(), a_msg.payload.size());
                const auto  tt = std::chrono::system_clock::to_time_t(a_msg.time);
                std::tm     tm{};
                localtime_s(&tm, &tt);
                const auto      when = std::format("{:02}:{:02}:{:02}", tm.tm_hour, tm.tm_min, tm.tm_sec);
                std::lock_guard lock(g_lock);
                for (auto& row : g_rows) {
                    if (row.text == text) {
                        ++row.count;
                        return;
                    }
                }
                if (g_rows.size() < kMaxRows) {
                    g_rows.push_back({ std::move(text), when, a_msg.level >= spdlog::level::err, 1 });
                }
            }
            void flush_() override {}
        };

        // A loaded SKSE plugin DLL.
        bool Dll(const wchar_t* a_name) { return GetModuleHandleW(a_name) != nullptr; }

        // A loaded game plugin (esp / esm / esl).
        bool Plugin(std::string_view a_name)
        {
            auto data = RE::TESDataHandler::GetSingleton();
            return data && data->LookupModByName(a_name) != nullptr;
        }
    }

    std::shared_ptr<spdlog::sinks::sink> Sink()
    {
        static auto sink = std::make_shared<WarningSink>();
        return sink;
    }

    std::vector<Row> Rows()
    {
        std::lock_guard lock(g_lock);
        return g_rows;
    }

    // (172, user 2026-12-17: "RaceMenu 0.5.0 Beta is not applying any paints at all, .dds and .nif are bugged out as
    // well", tested on the player): a warning row when the loaded skee64.dll is 0.5.x. Also seen here: it writes no tint
    // .dds with a preset (change 166 writes it instead). Reads the DLL's version resource; logs nothing if it can't.
    void CheckRaceMenu()
    {
        auto mod = GetModuleHandleW(L"skee64.dll");
        if (!mod) {
            return;
        }
        std::wstring path(MAX_PATH, L'\0');
        path.resize(GetModuleFileNameW(mod, path.data(), static_cast<DWORD>(path.size())));
        DWORD      handle = 0;
        const auto size = GetFileVersionInfoSizeW(path.c_str(), &handle);
        if (path.empty() || size == 0) {
            return;
        }
        std::vector<std::byte> data(size);
        VS_FIXEDFILEINFO*      info = nullptr;
        UINT                   len = 0;
        if (!GetFileVersionInfoW(path.c_str(), 0, size, data.data()) ||
            !VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &len) || !info) {
            return;
        }
        const auto major = HIWORD(info->dwFileVersionMS);
        const auto minor = LOWORD(info->dwFileVersionMS);
        const auto patch = HIWORD(info->dwFileVersionLS);
        logger::info("RaceMenu (skee64.dll) version {}.{}.{}", major, minor, patch);
        if (major == 0 && minor == 5) {
            g_raceMenuBeta = true;
            logger::warn("You have RaceMenu {}.{}.{} (beta). It doesn't put paints on anyone (face, body, hand and feet "
                         "paints), and its .dds / .nif exports are broken - follower presets lose their paints too. "
                         "Lazy Followers NG writes the face tint .dds itself.",
                major, minor, patch);
        }
    }

    bool RaceMenuBeta() { return g_raceMenuBeta; }

    std::vector<Mod> Mods()
    {
        std::vector<Mod> mods{
            { "RaceMenu (skee64)", "Needed for presets and follower looks.", Dll(L"skee64.dll") },
            { "ErinRace", "Lets each follower use an Erin preset.", Dll(L"MuErinRace.dll") },
            { "Nether's Follower Framework", "Summon recruits followers in NFF, Storage dismisses them.", Plugin("nwsFollowerFramework.esp") },
        };
        // Mu Dynamic NPC Replacer only matters when it is there (it only adds a warning): no "(not installed)" row (user).
        if (Plugin("MuDynamicNPCReplacer.esp")) {
            mods.push_back({ "Mu Dynamic NPC Replacer", "Warns you before a preset goes on an NPC it already changes.", true });
        }
        mods.push_back({ "ShowRaceMenu NPC", "Edits you make with it are saved into the follower's preset.", Dll(L"ShowRaceMenuNPC.dll") });
        return mods;
    }
}
