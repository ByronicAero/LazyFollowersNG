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

    std::vector<Mod> Mods()
    {
        std::vector<Mod> mods{
            { "RaceMenu (skee64)", "Presets, face tints, Save Player Preset, Copy Kit (needed for the looks).", Dll(L"skee64.dll") },
            { "ErinRace", "Erin Preset (Skin Texture) per follower; reset on Remove.", Dll(L"MuErinRace.dll") },
            { "Nether's Follower Framework", "Storage / Remove dismiss a taken-over NPC there and Summon recruits it again.", Plugin("nwsFollowerFramework.esp") },
        };
        // Mu Dynamic NPC Replacer only matters when it is there (it only adds a warning): no "(not installed)" row (user).
        if (Plugin("MuDynamicNPCReplacer.esp")) {
            mods.push_back({ "Mu Dynamic NPC Replacer", "An NPC it changes gets a warning before a preset goes on (two mods changing one look crash).", true });
        }
        mods.push_back({ "ShowRaceMenu NPC", "Its RaceMenu edits are saved into the follower's preset; its Full Inventory boxes decide.", Dll(L"ShowRaceMenuNPC.dll") });
        return mods;
    }
}
