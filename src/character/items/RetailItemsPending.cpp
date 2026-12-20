// SPDX-License-Identifier: GPL-3.0-or-later
// A player's armour the client did not lay on its model, laid once it can (character/items/PendingSlots.hpp): the hook
// on CGPlayer_C::EquipVisibleItem and the frame's walk.

#include "character/items/PendingSlots.hpp"
#include "character/items/RetailItems.hpp"
#include "character/items/RetailItemsInternal.hpp"
#include "character/looks/CharacterGeosets.hpp"

#include "wxl/Hook.hpp"
#include "wxl/Log.hpp"
#include "wxl/game/World.hpp"
#include "wxl/offsets/CGPlayerData.hpp"
#include "wxl/offsets/CGUnitData.hpp"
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
        bool g_inWorld = false; ///< between OnWorldEnter and OnWorldLeave (the object manager walked only then)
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

        /// A player's slot as the tracker reads it; `canEquip` CanEquipItemsInThisForm's answer, asked once a player.
        pending::Seen SlotOf(uint8_t* player, uint32_t invSlot, bool canEquip)
        {
            pending::Seen s;
            const int32_t* item = VisibleItem(player, invSlot);
            if (!item)
                return s;
            s.present = true;
            s.item = static_cast<uint32_t>(std::abs(item[0]));
            s.display = s.item ? static_cast<int32_t>(VisibleItem_C_GetDisplayID(item, nullptr)) : 0;
            uint8_t* component = ComponentOf(player);
            s.component = component != nullptr;
            s.canEquip = canEquip;
            s.laid = component ? Component{component}.Item(pending::ItemSlotOf(invSlot)) : 0;
            return s;
        }

        pending::Seen Look(uint64_t guid, uint32_t invSlot)
        {
            auto* player = static_cast<uint8_t*>(world::ResolveObject(guid, world::kTypeMaskPlayer));
            return player ? SlotOf(player, invSlot, (CanEquip(player, nullptr) & 0xFF) != 0) : pending::Seen{};
        }

        /// Every 250 ms, each player in view: a worn body slot its component lacks while everything lays it (the watch:
        /// a path that takes armour off and never calls EquipVisibleItem again) is remembered, laid at the next walk
        /// still empty.
        constexpr uint64_t kWatchMs = 250;
        uint64_t g_watchedAt = 0;

        void Watch(uint64_t now)
        {
            if (now - g_watchedAt < kWatchMs)
                return;
            g_watchedAt = now;
            world::ForEachObject(world::kTypeMaskPlayer, [now](unsigned long long guid, void* object) {
                auto* player = static_cast<uint8_t*>(object);
                uint8_t* component = ComponentOf(player);
                if (!component || NpcComponent(component))
                    return true;
                const bool canEquip = (CanEquip(player, nullptr) & 0xFF) != 0;
                if (!canEquip)
                    return true;
                for (uint32_t invSlot : pending::kWatchedSlots)
                {
                    const pending::Seen s = SlotOf(player, invSlot, canEquip);
                    if (!pending::LostSlot(s, HiddenByChoice(player, invSlot), false))
                        continue;
                    if (g_pending.Remember(guid, invSlot, s.item, pending::Why::Lost, now))
                        Tell(false, "pending-lost", (guid << 13) ^ (uint64_t{s.item} << 5) ^ invSlot ^ (now << 40),
                             "items: player " + Hex64(guid) + " inventory slot " + std::to_string(invSlot) + " item " + std::to_string(s.item) +
                                 " (display " + std::to_string(s.display) + ") worn but its item slot " + std::to_string(pending::ItemSlotOf(invSlot)) +
                                 " empty on the component: laid again unless the client lays it first (RetailItemsPendingSlots)");
                }
                return true;
            });
        }

        /// The world player whose component it is (0 and null: none, an interface model's).
        uint8_t* OwnerOf(const uint8_t* component, uint64_t& guid)
        {
            guid = 0;
            uint8_t* owner = nullptr;
            const uint64_t active = world::ActivePlayerGuid();
            if (auto* p = static_cast<uint8_t*>(world::ResolveObject(active, world::kTypeMaskPlayer)); p && ComponentOf(p) == component)
            {
                guid = active;
                return p;
            }
            world::ForEachObject(world::kTypeMaskUnit, [&](unsigned long long g, void* object) {
                auto* u = static_cast<uint8_t*>(object);
                if (ComponentOf(u) != component)
                    return true;
                guid = g, owner = u;
                return false;
            });
            return owner;
        }
    }

    void TellRemoval(const uint8_t* component, const char* what, uint32_t arg, uint32_t emptied, uintptr_t from)
    {
        if (!g_pendingOn || !component || !emptied || !InWorld())
            return;
        static uint32_t n = 0;
        uint64_t guid = 0;
        uint8_t* unit = OwnerOf(component, guid);
        std::string who = "no unit in the world (an interface model's)";
        if (unit)
        {
            const uint8_t* fields = *reinterpret_cast<const uint8_t* const*>(unit + off::CGUnit_C::fields::m_unit);
            const int32_t display = fields ? *reinterpret_cast<const int32_t*>(fields + off::CGUnitData::fields::m_unitFieldDisplayid) : 0;
            const int32_t native = fields ? *reinterpret_cast<const int32_t*>(fields + off::CGUnitData::fields::m_unitFieldNativedisplayid) : 0;
            const bool player = (world::TypeMask(unit) & world::kTypeMaskPlayer) != 0;
            who = std::string(guid == world::ActivePlayerGuid() ? "the active player " : player ? "player " : "unit ") + Hex64(guid) +
                  " (display " + std::to_string(display) + ", native " + std::to_string(native) + ", CanEquipItemsInThisForm " +
                  ((CanEquip(unit, nullptr) & 0xFF) ? "yes" : "no") + ")";
            // The visible item of each slot emptied (0: the server's field says nothing is worn there).
            if (player)
            {
                std::string items;
                for (uint32_t invSlot = 0; invSlot < 19; ++invSlot)
                {
                    const uint32_t s = pending::ItemSlotOf(invSlot);
                    if (s == pending::kNoItemSlot || !((emptied >> s) & 1))
                        continue;
                    const int32_t* item = VisibleItem(unit, invSlot);
                    items += (items.empty() ? "" : " ") + std::to_string(invSlot) + ":" + std::to_string(item ? item[0] : 0);
                }
                if (!items.empty())
                    who += ", visible items now (inventory slot:ItemID) " + items;
            }
        }
        char from_[16];
        std::snprintf(from_, sizeof from_, "0x%08X", static_cast<uint32_t>(from));
        char mask[16];
        std::snprintf(mask, sizeof mask, "0x%03X", emptied);
        Tell(false, "removal", ++n,
             "items: " + std::string(what) + "(" + std::to_string(arg) + ") called from " + from_ + " emptied item slot(s) " + mask + " of " + who +
                 " (RetailItemsPendingSlots)");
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
        {
            // Not ours to lay (the X-ray vision's baked skin, a display AddItemBySlot draws nothing of): said once.
            Tell(false, "pending-other", (uint64_t{id} << 8) ^ invSlot,
                 "items: inventory slot " + std::to_string(invSlot) + " item " + std::to_string(id) + " display " + std::to_string(display) +
                     ": EquipVisibleItem laid nothing though the display, the form and the component allow it (RetailItemsPendingSlots)");
            return;
        }
        const uint64_t guid = world::Guid(player);
        g_pending.Remember(guid, invSlot, id, why, GetTickCount64());
        Tell(false, "pending", (guid << 13) ^ (uint64_t{id} << 5) ^ invSlot ^ (static_cast<uint64_t>(why) << 61),
             "items: player " + Hex64(guid) + " inventory slot " + std::to_string(invSlot) + " item " + std::to_string(id) +
                 " not laid on its model by EquipVisibleItem, " + pending::NameOf(why) + ": laid once it can (RetailItemsPendingSlots)");
    }

    void PendingWorld(bool in)
    {
        g_inWorld = in;
        g_pending.Clear();
    }

    void PendingFrame()
    {
        if (!g_pendingOn || !g_inWorld)
            return;
        if (!InWorld())
        {
            g_pending.Clear();
            return;
        }
        const uint64_t now = GetTickCount64();
        Watch(now);
        if (!g_pending.Size())
            return;
        // A slot the watch found empty waits one watch more (the client may be laying it in steps); one
        // EquipVisibleItem left waits as long.
        g_pending.Walk(Look, [now](const pending::Entry& e, uint32_t itemSlot) {
            auto* player = static_cast<uint8_t*>(world::ResolveObject(e.guid, world::kTypeMaskPlayer));
            if (!player)
                return;
            g_laying = true;
            RefreshComponentItem(player, nullptr, static_cast<int32_t>(itemSlot));
            g_laying = false;
            uint8_t* component = ComponentOf(player);
            const uint32_t laid = component ? Component{component}.Item(itemSlot) : 0;
            Tell(false, "pending-laid", (e.guid << 13) ^ (uint64_t{e.item} << 5) ^ e.invSlot ^ (now << 40),
                 "items: player " + Hex64(e.guid) + " inventory slot " + std::to_string(e.invSlot) + " item " + std::to_string(e.item) + " laid " +
                     std::to_string(now - e.since) + " ms after it was found unlaid (" + pending::NameOf(e.why) + "): display id " +
                     std::to_string(laid) + " in item slot " + std::to_string(itemSlot) + " (RetailItemsPendingSlots)");
        }, now, kWatchMs);
    }

    bool InstallPending()
    {
        g_pendingOn = g_equipVisibleItem.Attach("CGPlayer_C::EquipVisibleItem", off::CGPlayer_C::EquipVisibleItem, &CGPlayer_C_EquipVisibleItem);
        if (g_pendingOn)
            wxl::Log::Info("items: a player's armour EquipVisibleItem lays nothing of (its display unknown until the item cache answers, "
                           "no component yet, a form that wears no items), or a worn body slot found empty on its component every "
                           "250 ms, laid by RefreshComponentItem once it can; each removal of a slot logged with its caller "
                           "(RetailItemsPendingSlots)");
        else
            wxl::Log::Warn("items: CGPlayer_C::EquipVisibleItem not hooked: armour whose data arrives after its player is drawn stays off "
                           "until the item changes (RetailItemsPendingSlots)");
        return g_pendingOn;
    }
}
