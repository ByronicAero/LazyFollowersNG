#pragma once

// Status - NG 1.5.5 (user: a Plugin Status section like ShowRaceMenu NPC's, below Behaviour on the Settings page): every
// warning / error the plugin logs is also kept in memory (one row per distinct text, with a count), and the mods this
// plugin has its own handling for are listed with "installed" or not.

namespace Status
{
    // One distinct warning / error text.
    struct Row
    {
        std::string text;
        std::string firstTime;  // "HH:MM:SS" of the first one
        bool        error = false;
        int         count = 0;
    };

    // The log sink to add next to the file sink (main.cpp SetupLog).
    std::shared_ptr<spdlog::sinks::sink> Sink();

    // Any thread: every row so far (oldest first).
    std::vector<Row> Rows();

    // kPostPostLoad: logs RaceMenu's version, and a warning (a Plugin Status row) when it is the 0.5 beta.
    void CheckRaceMenu();

    // (173) true when CheckRaceMenu found RaceMenu 0.5.x (any thread, after kPostPostLoad).
    bool RaceMenuBeta();

    // A mod this plugin has its own handling for, and whether it is installed.
    struct Mod
    {
        const char* name;
        const char* what;
        bool        found = false;
    };

    // Render thread, after the game data loaded: every such mod with "found" filled in.
    std::vector<Mod> Mods();
}
