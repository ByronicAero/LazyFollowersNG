#pragma once

// Hotkey - the Settings page's hotkeys (open / close the Lazy Followers window, summon the selected
// follower, summon all followers, send a follower to storage (settings kept), save the player's preset, open the ticked actor's inventory,
// open / close the Nearby Actors window), read from Windows on its own thread like Actor Control's hotkeys.

#include "LF.h"

namespace Hotkey
{
    enum class Key
    {
        kOpenWindow,
        kSummon,
        kSummonAll,
        kStore,          // NG (user): sends a follower to storage, its settings kept
        kSavePreset,
        kOpenInventory,  // NG (user): the inventory of the actor ticked in Settings > Nearby Actors
        kNearbyWindow,   // NG (user): opens / closes the Nearby Actors window
        kEquipKey,       // NG 1.5.5 (user): held while clicking in an NPC's trade window (never fires on its own)
        kSafeMode        // (203, user): held while a save starts to load / a new game starts = Safe Mode for it (never fires on its own)
    };

    void        Start();                               // kPostLoad: starts the key reader thread
    void        BeginCapture(Key a_key);               // a Settings key button: wait for a key for a_key
    void        CancelCapture();
    bool        Capturing();                           // waiting for a key (any of them)
    bool        Capturing(Key a_key);                  // waiting for a key for a_key
    std::string Name(const LF::KeyBinding& a_binding); // "Ctrl + F7", "(none)"
    bool        SafeModeHeld();                        // the Safe Mode key is held (or was, less than 1.5 s ago)
    void        FixShared();                           // in game: a key on several hotkeys stays only on the first row
}
