// LFInventory - Open NPC Inventory (split from LF.cpp): opening an NPC's inventory, the ContainerMenu /
// InventoryMenu hooks that show every item, the Inventory Equip Toggle and the Keep Clothes outfit hook.
// RE: Docs/game-inventory-menu-re.md.

#include "LFInternal.h"

namespace LF
{

    std::atomic<RE::FormID> g_invActor{ 0 };  // NG: whose inventory Open Inventory opened last (0x14 = the player's)

    // The menu Open Inventory uses for a_ref: the player's own inventory, else the container (trade) menu.
    std::string_view InventoryMenuFor(RE::FormID a_ref) { return a_ref == 0x14 ? RE::InventoryMenu::MENU_NAME : RE::ContainerMenu::MENU_NAME; }

    RE::FormID InventoryOpenFor()
    {
        auto       ui = RE::UI::GetSingleton();
        const auto who = g_invActor.load();
        return ui && who && ui->IsMenuOpen(InventoryMenuFor(who)) ? who : 0;
    }

    void OpenInventory(RE::FormID a_ticked, int a_tries)
    {
        OnMain([a_ticked, a_tries]() {
            if (!InGame()) {
                return;
            }
            // NG (user video 08-19-05: another actor ticked in the Nearby window while the inventory was open did not
            // switch): the open inventory (an NPC's or yours) closes first, then the new one opens once it is gone (2 s max)
            auto ui = RE::UI::GetSingleton();
            const bool containerUp = ui && ui->IsMenuOpen(RE::ContainerMenu::MENU_NAME);
            const bool inventoryUp = ui && ui->IsMenuOpen(RE::InventoryMenu::MENU_NAME);
            if (containerUp || inventoryUp) {
                if (a_tries == 0) {
                    if (a_ticked == InventoryOpenFor()) {
                        // NG (user): the hotkey again on the same actor closes it (no reopen)
                        if (auto q = RE::UIMessageQueue::GetSingleton()) {
                            q->AddMessage(InventoryMenuFor(a_ticked), RE::UI_MESSAGE_TYPE::kHide, nullptr);
                        }
                        return;
                    }
                    if (auto q = RE::UIMessageQueue::GetSingleton()) {
                        q->AddMessage(containerUp ? RE::ContainerMenu::MENU_NAME : RE::InventoryMenu::MENU_NAME, RE::UI_MESSAGE_TYPE::kHide, nullptr);
                    }
                }
                if (a_tries < 20) {
                    After(0.1f, [a_ticked, a_tries]() { OpenInventory(a_ticked, a_tries + 1); });
                }
                return;
            }
            RE::Actor* actor = a_ticked ? RE::TESForm::LookupByID<RE::Actor>(a_ticked) : nullptr;
            if (actor && actor->IsPlayerRef()) {
                Out("Opening your inventory");
                g_invActor = 0x14;
                if (auto q = RE::UIMessageQueue::GetSingleton()) {
                    q->AddMessage(RE::InventoryMenu::MENU_NAME, RE::UI_MESSAGE_TYPE::kShow, nullptr);
                }
                return;
            }
            const char* why = nullptr;
            if (!actor) {
                why = "Lazy Followers: look at an NPC, select one in the console or tick one in Nearby Actors";
            } else if (actor->IsDead()) {
                why = "Lazy Followers: that NPC is dead - loot the body instead";
            } else if (!actor->Is3DLoaded()) {
                why = "Lazy Followers: the ticked NPC is not nearby";
            }
            if (why) {
                RE::SendHUDMessage::ShowHUDMessage(why);
                return;
            }
            Out(std::format("Opening {}'s inventory", DisplayName(actor)));
            g_invActor = actor->GetFormID();
            g_invShowAll = true;  // NG (user): every item, also non-playable and outfit items (ContainerFilterHook)
            Papyrus::CallMethod(actor, "Actor", "OpenInventory", nullptr, true);
            After(2.0f, []() { ClearShowAllIfNotOpen(); });
        });
    }
}

namespace LF::detail
{
    FilterFn   g_filter = nullptr;    // the game's filter (51171)
    ItemTestFn g_itemTest = nullptr;  // the game's item test (51818): false = hidden (non-playable, no name ...)

    // An entry the item test rejected that is still a real item (its form exists, not gold - the menus show gold apart).
    bool ShowAnyway(RE::InventoryEntryData* a_entry)
    {
        auto obj = a_entry ? a_entry->object : nullptr;
        return obj && obj->GetFormID() != 0xF && RE::TESForm::LookupByID(obj->GetFormID()) && !g_itemTest(a_entry);
    }

    // The filter call, hooked: both lists of a ContainerMenu opened by Open Inventory show every item - the NPC's
    // (outfit part skipped) and, NG (user: "onto the player too"), yours.
    bool ContainerFilterHook(ContainerFilter* a_ctx, RE::InventoryEntryData* a_entry)
    {
        if (!a_ctx || !a_ctx->target || !g_invShowAll.load() || a_ctx->target->GetFormID() != g_invActor.load()) {
            return g_filter(a_ctx, a_entry);
        }
        // 1.5.5 (user): a child's window keeps the game's normal lists (both sides)
        if (auto kid = a_ctx->target->As<RE::Actor>(); kid && kid->IsChild()) {
            return g_filter(a_ctx, a_entry);
        }
        // NG (user): Settings > Full Inventory NPC (the NPC's list) / Full Inventory Player (your list) - off = vanilla
        if (!(a_ctx->containerSide ? g_fullInvNpc.load() : g_fullInvPlayer.load())) {
            return g_filter(a_ctx, a_entry);
        }
        ContainerFilter ctx = *a_ctx;
        ctx.mode = 0;  // the filter only reads it: not 3 = no outfit subtraction, not 2 = no steal checks
        if (g_filter(&ctx, a_entry)) {
            return true;
        }
        return ShowAnyway(a_entry);  // hidden by the item test only -> shown
    }

    // NG (user: "onto the player too"; then screenshot: also the normal Skyrim inventory, Tab / I): the item test call
    // in your InventoryMenu's list builders (51866 build, 51868 refresh, 51867 / 51873 / 51874 single-item adds):
    // every item is shown, however the inventory was opened.
    bool InventoryItemTestHook(RE::InventoryEntryData* a_entry)
    {
        return g_itemTest(a_entry) || (g_fullInvPlayer.load() && ShowAnyway(a_entry));  // NG (user): Settings > Full Inventory Player
    }
    TransferFn g_transfer[3] = {};  // what each transfer call went to

    // Weapons, armor, ammo, torches.
    bool Equippable(RE::TESBoundObject* a_obj)
    {
        return a_obj && (a_obj->IsWeapon() || a_obj->IsArmor() || a_obj->IsAmmo() || a_obj->GetFormType() == RE::FormType::Light);
    }

    // The Inventory Equip Toggle (+ its Ctrl / Shift / Alt) held now; keyboard only (a gamepad menu: never).
    // (192) Never with ShowRaceMenu NPC installed: its own key does it then.
    bool EquipKeyDown(RE::ContainerMenu* a_menu)
    {
        if (HasShowRaceMenuNPC()) {
            return false;
        }
        auto&        root = a_menu->GetRuntimeData().root;
        RE::GFxValue v;
        if (root.IsObject() && root.GetMember("_platform", &v) && v.IsNumber() && v.GetNumber() != 0.0) {
            return false;
        }
        const auto b = EquipKey();
        const auto down = [](int a_vk) { return (GetAsyncKeyState(a_vk) & 0x8000) != 0; };
        return b.IsSet() && b.vk < 256 && down(static_cast<int>(b.vk)) && (!(b.mods & kModCtrl) || down(VK_CONTROL)) &&
               (!(b.mods & kModShift) || down(VK_SHIFT)) && (!(b.mods & kModAlt) || down(VK_MENU));
    }

    // The living NPC whose trade window a_menu is (NPC mode, or opened by Open Inventory), else null.
    RE::Actor* TradeActor(RE::ContainerMenu* a_menu)
    {
        auto ref = RE::TESObjectREFR::LookupByHandle(RE::ContainerMenu::GetTargetRefHandle());
        auto actor = ref ? ref->As<RE::Actor>() : nullptr;
        if (!actor || actor->IsPlayerRef() || actor->IsDead()) {
            return nullptr;
        }
        const bool ours = g_invShowAll.load() && actor->GetFormID() == g_invActor.load();
        return ours || a_menu->GetContainerMode() == RE::ContainerMenu::ContainerMode::kNPCMode ? actor : nullptr;
    }

    // a_actor's entry for a_obj: count and worn.
    std::pair<std::int32_t, bool> Holding(RE::Actor* a_actor, RE::TESBoundObject* a_obj)
    {
        const auto inv = a_actor->GetInventory([a_obj](RE::TESBoundObject& o) { return &o == a_obj; });
        const auto it = inv.find(a_obj);
        return it == inv.end() ? std::pair{ 0, false } : std::pair{ it->second.first, it->second.second && it->second.second->IsWorn() };
    }

    // Next frame: both lists of the open trade window rebuilt (worn marks; ItemList update ID 51031).
    void RefreshTradeLists(RE::FormID a_actor)
    {
        SKSE::GetTaskInterface()->AddTask([a_actor]() {
            auto ui = RE::UI::GetSingleton();
            auto menu = ui ? ui->GetMenu<RE::ContainerMenu>() : nullptr;
            auto list = menu ? menu->GetRuntimeData().itemList : nullptr;
            auto actor = RE::TESForm::LookupByID<RE::Actor>(a_actor);
            if (!list || !actor) {
                return;
            }
            using UpdateFn = std::uint64_t (*)(RE::ItemList*, RE::Actor*);
            static const auto update = reinterpret_cast<UpdateFn>(REL::ID(51031).address());
            update(list, actor);
            update(list, RE::PlayerCharacter::GetSingleton());
        });
    }

    // True when a_at holds "call a_target" (rel32) - nobody else patched it.
    bool IsCallTo(std::uintptr_t a_at, std::uintptr_t a_target)
    {
        const auto* b = reinterpret_cast<const std::uint8_t*>(a_at);
        if (b[0] != 0xE8) {
            return false;
        }
        std::int32_t rel;
        std::memcpy(&rel, b + 1, sizeof(rel));
        return a_at + 5 + static_cast<std::intptr_t>(rel) == a_target;
    }
    OutfitUpdateFn g_outfitUpdate = nullptr;

    void OutfitUpdateHook(void* a_npc, RE::TESObjectREFR* a_ref, std::uint64_t a3, std::uint64_t a4, std::uint64_t a5, std::uint64_t a6)
    {
        if (g_keepClothes.load() && a_ref && a_ref->GetFormType() == RE::FormType::ActorCharacter) {
            const auto id = a_ref->GetFormID();
            bool       keep = false;
            {
                std::shared_lock lock(g_keepMutex);
                keep = std::find(g_keepRefs.begin(), g_keepRefs.end(), id) != g_keepRefs.end();
            }
            if (keep) {
                Out(std::format("{} {:08X} - the game's outfit re-dress skipped (Settings > Keep Clothes)", a_ref->GetName(), id));
                return;
            }
        }
        g_outfitUpdate(a_npc, a_ref, a3, a4, a5, a6);
    }
}

namespace LF
{

    // (150) kDataLoaded: the outfit update call above (a call another mod changed is left alone).
    // (174, user: "Keep Clothes on 1.5 and 1.7 too") checked game versions only:
    // - 1.6.1170 / 1.7.104: AE IDs 24725 +0x156 -> 418622; on 1.7.104 both functions are instruction-for-instruction
    //   the same as 1.6.1170 (capstone, Address Library format 5).
    // - 1.5.97: SE IDs 24221 +0x151 -> 24234 (ShowRaceMenu NPC's AE -> SE map of the decrypted 1.5.97 dump: 24725 ->
    //   SE 0x363000, 418622 -> SE 0x364710). Same caller layout; the SE callee takes the same first four arguments
    //   (NPC, reference, two flags) and no fifth - the hook's extra arguments are passed on and not read there.
    void InstallOutfitHook()
    {
        const auto    runtime = REL::Module::get().version();
        std::uint64_t caller = 0, callee = 0, offset = 0;
        if (runtime == REL::Version(1, 6, 1170, 0) || runtime == REL::Version(1, 7, 104, 0)) {
            caller = 24725, offset = 0x156, callee = 418622;
        } else if (runtime == REL::Version(1, 5, 97, 0)) {
            caller = 24221, offset = 0x151, callee = 24234;
        } else {
            logger::info("Keep Clothes: game {} is not 1.5.97, 1.6.1170 or 1.7.104 - not available", runtime.string("."sv));
            return;
        }
        const auto at = REL::ID(caller).address() + offset;
        if (!IsCallTo(at, REL::ID(callee).address())) {
            logger::warn("Keep Clothes is off: another mod changed the game code it needs (at {:X})", at - REL::Module::get().base());
            return;
        }
        auto& tr = Hooks::NewTrampoline(14);
        g_outfitUpdate = reinterpret_cast<OutfitUpdateFn>(tr.write_call<5>(at, OutfitUpdateHook));
        logger::info("Keep Clothes: hooked the NPC outfit update ({}+0x{:X} -> {})", caller, offset, callee);
    }

    void InstallInventoryHook()
    {
        // NG (168, user: Open NPC Inventory on other game versions): RE of the 1.7.104 exe (Tools/addrlib.py format 5 + capstone)
        // - the same IDs hold the same functions, every hooked call is at the same offset, and the filter, its context
        // builders (51144 / 51146) and the transfer are instruction-for-instruction the same as 1.6.1170. Other AE versions
        // (not checked) are hooked only where each call still goes to the expected function; SE (1.5.97) has other IDs: off.
        const auto runtime = REL::Module::get().version();
        const bool checked = runtime == REL::Version(1, 6, 1170, 0) || runtime == REL::Version(1, 7, 104, 0);
        if (runtime < REL::Version(1, 6, 0, 0)) {
            logger::info("Open Inventory: game {} is not an Anniversary Edition version - the inventory shows the game's normal list", runtime.string("."sv));
            return;
        }
        // NG 1.5.5 (first, so a changed filter call below does not stop it): the Inventory Equip Toggle - the transfer's 3 calls (each must still be an E8 call;
        // another plugin's = chained). A version not checked: each must still call the transfer itself (no chaining - an E8 there could be another call).
        const std::uintptr_t trSites[] = { REL::ID(51132).address() + 0xD4, REL::ID(51133).address() + 0xCD, REL::ID(51153).address() + 0xCF };
        bool                 trOk = true;
        for (auto at : trSites) {
            trOk = trOk && (checked ? *reinterpret_cast<const std::uint8_t*>(at) == 0xE8 : IsCallTo(at, REL::ID(51141).address()));
        }
        if (trOk) {
            auto& trTr = Hooks::NewTrampoline(std::size(trSites) * 14);
            g_transfer[0] = reinterpret_cast<TransferFn>(trTr.write_call<5>(trSites[0], TransferHook<0>));
            g_transfer[1] = reinterpret_cast<TransferFn>(trTr.write_call<5>(trSites[1], TransferHook<1>));
            g_transfer[2] = reinterpret_cast<TransferFn>(trTr.write_call<5>(trSites[2], TransferHook<2>));
            logger::info("Inventory Equip Toggle: hooked the ContainerMenu transfer (3 calls{}) - key + click equips on the NPC in its trade window",
                IsCallTo(trSites[0], REL::ID(51141).address()) ? "" : ", another plugin's hook chained");
        } else {
            logger::warn("Inventory Equip Toggle is off: another mod changed the game code it needs");
        }

        const auto           filter = REL::ID(51171).address();
        const std::uintptr_t sites[] = { REL::ID(51156).address() + 0xA6, REL::ID(51157).address() + 0xA8 };
        for (auto at : sites) {
            if (!IsCallTo(at, filter)) {
                logger::warn("Open NPC Inventory shows the normal item list: another mod changed the game code it needs (at {:X})",
                    at - REL::Module::get().base());
                return;
            }
        }
        g_itemTest = reinterpret_cast<ItemTestFn>(REL::ID(51818).address());
        auto& filterTr = Hooks::NewTrampoline(std::size(sites) * 14);
        for (auto at : sites) {
            g_filter = reinterpret_cast<FilterFn>(filterTr.write_call<5>(at, ContainerFilterHook));
        }
        logger::info("Open Inventory: hooked the ContainerMenu item filter (2 calls) - every item of the NPC and yours is shown");

        // NG (user): your own InventoryMenu - its 5 calls of the item test (RE: 51866+0xD6 list build, 51867+0xB3,
        // 51868+0x125 refresh, 51873+0xA3, 51874+0xA5); all must still be plain calls of it, else none is hooked
        const std::uintptr_t invSites[] = { REL::ID(51866).address() + 0xD6, REL::ID(51867).address() + 0xB3, REL::ID(51868).address() + 0x125,
            REL::ID(51873).address() + 0xA3, REL::ID(51874).address() + 0xA5 };
        for (auto at : invSites) {
            if (!IsCallTo(at, reinterpret_cast<std::uintptr_t>(g_itemTest))) {
                logger::warn("Your own inventory shows the normal item list: another mod changed the game code it needs (at {:X})",
                    at - REL::Module::get().base());
                return;
            }
        }
        auto& invTr = Hooks::NewTrampoline(std::size(invSites) * 14);
        for (auto at : invSites) {
            invTr.write_call<5>(at, InventoryItemTestHook);
        }
        logger::info("Open Inventory: hooked the InventoryMenu item test (5 calls) - your own inventory shows every item");
    }
}
