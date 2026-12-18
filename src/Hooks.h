#pragma once

// Hooks - 1.5.6 fix (user 2026-12-16: "SKSE/Trampoline.cpp(164): Failed to handle allocation request" at game start on
// 1.6.1170). alandtse CommonLibSSE-NG 20.x sizes the shared trampoline only on the FIRST SKSE::AllocTrampoline call
// (std::call_once in API::InitTrampoline); every later call is ignored, so the 2nd hook group overflowed it.
// CommonLibSSE-NG 3.7 made a new one per call. Now each hook group gets its own trampoline near the game's code.

#include <list>

namespace Hooks
{
    // A new trampoline of a_size bytes for one hook group (14 bytes per write_call<5> / write_branch<5>); kept for the
    // whole game run (never freed: hooks jump through it until the process ends).
    inline SKSE::Trampoline& NewTrampoline(std::size_t a_size)
    {
        static auto* pool = new std::list<SKSE::Trampoline>();
        auto&        tr = pool->emplace_back("LazyFollowersNG"sv);
        tr.create(a_size ? a_size : 14);
        return tr;
    }
}
