// SPDX-License-Identifier: GPL-3.0-or-later
// A player's armour the client did not lay on its model, laid once it can (character/items/PendingSlots.hpp): the hook
// on CGPlayer_C::EquipVisibleItem and the frame's walk.

#include "character/items/PendingSlots.hpp"
#include "character/items/RetailItems.hpp"
#include "character/items/RetailItemsInternal.hpp"

#include "wxl/Hook.hpp"
#include "wxl/Log.hpp"
#include "wxl/game/World.hpp"
#include "wxl/offsets/CGPlayerData.hpp"
#include "wxl/offsets/CGPlayer_C.hpp"
#include "wxl/offsets/CGUnit_C.hpp"

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace wxl_modern_m2::character::items
{
    using namespace detail;

    namespace
    {
        namespace world = ::wxl::game::world;

        wxl::Hook<decltype(&CGPlayer_C_EquipVisibleItem)> g_equipVisibleItem;
        bool g_pendingOn = false;
        bool g_laying = false; ///< inside our RefreshComponentItem: EquipVisibleItem remembers nothing then
        pending::Tracker g_pending;

        /// CGUnit_C::CanEquipItemsInThisForm (0x007202C0, thiscall, its answer in al; through its hook, PlayerModel's)
        /// and CGUnit_C::RefreshComponentItem (0x00723730, thiscall item slot, `ret 4`).
        const auto CanEquip = reinterpret_cast<int32_t(__fastcall*)(uint8_t*, void*)>(off::CGUnit_C::CanEquipItemsInThisForm);
        const auto RefreshComponentItem = reinterpret_cast<void(__fastcall*)(uint8_t*, void*, int32_t)>(off::CGUnit_C::RefreshComponentItem);

        uint8_t* ComponentOf(uint8_t* player) { return *reinterpret_cast<uint8_t**>(player + off::CGUnit_C::fields::m_characterComponent); }
        const uint8_t* PlayerData(const uint8_t* player) { return *reinterpret_cast<const uint8_t* const*>(player + off::CGPlayer_C::fields::m_player); }

        /// The player's visible item of an inventory slot (CGPlayerData m_playerVisibleItems +0x21C, 8 bytes each:
        /// PLAYER_VISIBLE_ITEM_1_ENTRYID is UNIT_END + 0x87, two fields a slot).
        const int32_t* VisibleItem(const uint8_t* player, uint32_t invSlot)
        {
            const uint8_t* data = PlayerData(player);
            return data ? reinterpret_cast<const int32_t*>(data + off::CGPlayerData::fields::m_playerVisibleItems + invSlot * 8) : nullptr;
        }

        /// The helm or cloak hidden (PLAYER_FLAGS_HIDE_HELM 0x400, PLAYER_FLAGS_HIDE_CLOAK 0x800): EquipVisibleItem lays
        /// nothing there on purpose (0x006E0961 and 0x006E0973).
        bool HiddenByChoice(const uint8_t* player, uint32_t invSlot)
        {
            const uint8_t* data = PlayerData(player);
            const uint32_t flags = data ? *reinterpret_cast<const uint32_t*>(data + off::CGPlayerData::fields::m_playerFlags) : 0;
            return (invSlot == 0 && (flags & 0x400)) || (invSlot == 14 && (flags & 0x800));
        }

        std::string Hex64(uint64_t v)
        {
            char b[24];
            std::snprintf(b, sizeof b, "0x%016llX", static_cast<unsigned long long>(v));
            return b;
        }

        pending::Seen Look(uint64_t guid, uint32_t invSlot)
        {
            pending::Seen s;
            auto* player = static_cast<uint8_t*>(world::ResolveObject(guid, world::kTypeMaskPlayer));
            if (!player)
                return s;
            const int32_t* item = VisibleItem(player, invSlot);
            if (!item)
                return s;
            s.present = true;
            s.item = static_cast<uint32_t>(std::abs(item[0]));
            s.display = s.item ? static_cast<int32_t>(VisibleItem_C_GetDisplayID(item, nullptr)) : 0;
            uint8_t* component = ComponentOf(player);
            s.component = component != nullptr;
            s.canEquip = (CanEquip(player, nullptr) & 0xFF) != 0;
            s.laid = component ? Component{component}.Item(pending::ItemSlotOf(invSlot)) : 0;
            return s;
        }
    }

    // CGPlayer_C::EquipVisibleItem, Wow.exe 0x006E08C0 (thiscall: visible item, inventory slot; `ret 8`).
    void __fastcall CGPlayer_C_EquipVisibleItem(uint8_t* player, void* edx, const int32_t* item, int32_t slot)
    {
        g_equipVisibleItem(player, edx, item, slot);
        if (!g_pendingOn || g_laying || !player || !item || slot < 0 || !InWorld())
            return;
        const uint32_t invSlot = static_cast<uint32_t>(slot);
        const uint32_t itemSlot = pending::ItemSlotOf(invSlot);
        const uint32_t id = static_cast<uint32_t>(std::abs(item[0]));
        if (!id || itemSlot == pending::kNoItemSlot || HiddenByChoice(player, invSlot))
            return;
        uint8_t* component = ComponentOf(player);
        if (component && Component{component}.Item(itemSlot))
            return; // laid
        // Why the client laid nothing, in EquipVisibleItem's order; anything else (the X-ray vision's baked skin, a
        // display of no row) is not ours to lay.
        pending::Why why;
        uint32_t display = VisibleItem_C_GetDisplayID(item, nullptr);
        if (static_cast<int32_t>(display) <= 0)
            why = pending::Why::Display;
        else if (!component)
            why = pending::Why::Component;
        else if (!(CanEquip(player, nullptr) & 0xFF))
            why = pending::Why::Form;
        else
            return;
        const uint64_t guid = world::Guid(player);
        g_pending.Remember(guid, invSlot, id, why, GetTickCount64());
        Tell(false, "pending", (guid << 13) ^ (uint64_t{id} << 5) ^ invSlot ^ (static_cast<uint64_t>(why) << 61),
             "items: player " + Hex64(guid) + " inventory slot " + std::to_string(invSlot) + " item " + std::to_string(id) +
                 " not laid on its model by EquipVisibleItem, " + pending::NameOf(why) + ": laid once it can (RetailItemsPendingSlots)");
    }

    void PendingFrame()
    {
        if (!g_pendingOn || !g_pending.Size())
            return;
        if (!InWorld())
        {
            g_pending.Clear();
            return;
        }
        const uint64_t now = GetTickCount64();
        g_pending.Walk(Look, [now](const pending::Entry& e, uint32_t itemSlot) {
            auto* player = static_cast<uint8_t*>(world::ResolveObject(e.guid, world::kTypeMaskPlayer));
            if (!player)
                return;
            g_laying = true;
            RefreshComponentItem(player, nullptr, static_cast<int32_t>(itemSlot));
            g_laying = false;
            uint8_t* component = ComponentOf(player);
            const uint32_t laid = component ? Component{component}.Item(itemSlot) : 0;
            Tell(false, "pending-laid", (e.guid << 13) ^ (uint64_t{e.item} << 5) ^ e.invSlot,
                 "items: player " + Hex64(e.guid) + " inventory slot " + std::to_string(e.invSlot) + " item " + std::to_string(e.item) + " laid " +
                     std::to_string(now - e.since) + " ms after EquipVisibleItem left it (" + pending::NameOf(e.why) + "): display id " +
                     std::to_string(laid) + " in item slot " + std::to_string(itemSlot) + " (RetailItemsPendingSlots)");
        });
    }

    bool InstallPending()
    {
        g_pendingOn = g_equipVisibleItem.Attach("CGPlayer_C::EquipVisibleItem", off::CGPlayer_C::EquipVisibleItem, &CGPlayer_C_EquipVisibleItem);
        if (g_pendingOn)
            wxl::Log::Info("items: a player's armour EquipVisibleItem lays nothing of (its display unknown until the item cache answers, "
                           "no component yet, a form that wears no items) laid by RefreshComponentItem once it can (RetailItemsPendingSlots)");
        else
            wxl::Log::Warn("items: CGPlayer_C::EquipVisibleItem not hooked: armour whose data arrives after its player is drawn stays off "
                           "until the item changes (RetailItemsPendingSlots)");
        return g_pendingOn;
    }
}
