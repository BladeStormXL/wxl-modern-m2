// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// A player's armour the client did not lay on its model, laid once it can (RetailItemsPendingSlots).
//
// CGPlayer_C::EquipVisibleItem (Wow.exe 0x006E08C0) lays a visible item on the character's component when the item's
// display is known (VisibleItem_C::GetDisplayID 0x00758E50: the item cache's, else Item.dbc's), the component is there
// and the unit wears items in its form (CGUnit_C::CanEquipItemsInThisForm 0x007202C0); otherwise it returns and
// nothing calls it again: the item cache's callback for a visible item is empty (VisibleItemCacheCallback 0x005EEB70),
// so an item whose stats arrive after the player is drawn stays off its body until the item changes. Retail draws it
// as soon as its data arrives. The tracker keeps each such (player, inventory slot, item); each frame, once the slot's
// item has a display, the unit wears items and its component still lacks the slot, CGUnit_C::RefreshComponentItem
// (0x00723730: RemoveItem, then EquipVisibleItem of the slot's visible item) lays it, once. An entry whose player is
// gone, whose slot's item changed or whose slot the client filled itself is dropped. A watch every 250 ms remembers
// the same way a worn body slot its component lacks while everything lays it (armour taken off by a path that never
// lays it again), laid if still empty a watch later. No client code here: the client's side is RetailItemsPending.cpp.

#include <cstddef>
#include <cstdint>
#include <vector>

namespace wxl_modern_m2::character::items::pending
{
    inline constexpr uint32_t kNoItemSlot = 0xFFFFFFFFu;

    /// The component's item slot (ITEM_SLOT) of an inventory slot whose item EquipVisibleItem lays through
    /// AddItemBySlot (CCharacterComponent::GetItemSlotForInvSlot, inlined in RemoveItemBySlot 0x004EE6D0); kNoItemSlot
    /// for the others: the weapons (AddHandItem), the tabard (LoadGuildTextures), neck, rings and trinkets.
    constexpr uint32_t ItemSlotOf(uint32_t invSlot)
    {
        switch (invSlot)
        {
            case 0: return 0;   // head
            case 2: return 1;   // shoulder
            case 3: return 2;   // shirt
            case 4: return 3;   // chest
            case 5: return 4;   // waist
            case 6: return 5;   // legs
            case 7: return 6;   // feet
            case 8: return 7;   // wrist
            case 9: return 8;   // hands
            case 14: return 10; // back
            default: return kNoItemSlot;
        }
    }

    /// VisibleItem_C::GetDisplayID's answer with RetailItems (character/items/RetailItemsHooks.cpp): `display` the
    /// client's (the item cache's, else Item.dbc's; 0 while neither knows the item), `item` the ItemID, `tagOf(item,
    /// display)` the tag of the item's retail appearance (0: none), `tagOfDisplay(display)` the tag of a display known
    /// alone (0: none), `tagBase` the first tag. A tag is answered as it is; a display still 0 takes the item's retail
    /// appearance when it has one, so that the item is drawn at once rather than left off (EquipVisibleItem returns on
    /// a display of 0); a known display takes the item's tag, else its own display's, else stays.
    template <class TagOf, class TagOfDisplay>
    uint32_t DisplayAnswer(uint32_t display, uint32_t item, uint32_t tagBase, TagOf&& tagOf, TagOfDisplay&& tagOfDisplay)
    {
        if (static_cast<int32_t>(display) < 0 || display >= tagBase)
            return display;
        if (!display)
        {
            const uint32_t tag = item ? tagOf(item, 0u) : 0;
            return tag ? tag : display;
        }
        uint32_t tag = item ? tagOf(item, display) : 0;
        if (!tag)
            tag = tagOfDisplay(display);
        return tag ? tag : display;
    }

    /// Why EquipVisibleItem laid nothing.
    enum class Why : uint8_t
    {
        Display,   ///< the item's display unknown yet (GetDisplayID 0)
        Form,      ///< the unit wears no items in its form (CanEquipItemsInThisForm false)
        Component, ///< no character component yet
        Lost,      ///< found empty by the frame's watch while everything lays it (taken off by another path)
    };

    inline const char* NameOf(Why why)
    {
        return why == Why::Display ? "its display unknown yet (no item cache answer, not in Item.dbc)"
             : why == Why::Form    ? "the unit wearing no items in its form"
             : why == Why::Lost    ? "its slot found empty on the component while it can be worn"
                                   : "no character component yet";
    }

    /// The inventory slots the frame's watch looks at (WatchedSlots): the body's, item slots 2 to 8 and the cloak's
    /// (shirt, chest, waist, legs, feet, wrists, hands, back). Not the head and the shoulders: the barber shop
    /// (CGBarberShop::Packet_SMSG_ENABLE_BARBER_SHOP 0x0052F9B0) and the X-ray vision (CGPlayer_C::XRayVisionEffectProc
    /// 0x006D73E0) take them off on purpose while the item stays worn.
    inline constexpr uint32_t kWatchedSlots[] = {3, 4, 5, 6, 7, 8, 9, 14};

    struct Entry
    {
        uint64_t guid = 0;
        uint32_t invSlot = 0;
        uint32_t item = 0;
        Why why = Why::Display;
        uint64_t since = 0; ///< milliseconds, the caller's clock
    };

    /// What the frame reads of a player's slot.
    struct Seen
    {
        bool present = false;      ///< the player is still there
        uint32_t item = 0;         ///< the slot's visible item now (its ItemID, sign dropped)
        int32_t display = 0;       ///< its display now (GetDisplayID)
        bool canEquip = false;     ///< CanEquipItemsInThisForm
        bool component = false;    ///< it has a character component
        uint32_t laid = 0;         ///< the component's display in the slot's item slot (0: empty)
    };

    /// Whether the frame's watch remembers a slot: worn (an item with a display), wearable (the form, a component,
    /// not an NPC's baked skin, not hidden by the player's choice) and empty on the component.
    constexpr bool LostSlot(const Seen& s, bool hidden, bool bakedSkin)
    {
        return s.present && s.item && s.display > 0 && s.canEquip && s.component && !hidden && !bakedSkin && s.laid == 0;
    }

    class Tracker
    {
    public:
        static constexpr size_t kCapacity = 256;

        /// Keeps (player, slot, item), replacing that player and slot's earlier entry (its time kept when the item and
        /// the reason are the same: a slot the watch finds empty again ages); the oldest goes when full. False when
        /// nothing new was kept (an entry already there, or refused).
        bool Remember(uint64_t guid, uint32_t invSlot, uint32_t item, Why why, uint64_t now)
        {
            if (!guid || !item || ItemSlotOf(invSlot) == kNoItemSlot)
                return false;
            for (Entry& e : m_entries)
                if (e.guid == guid && e.invSlot == invSlot)
                {
                    if (e.item == item && e.why == why)
                        return false;
                    e.item = item, e.why = why, e.since = now;
                    return true;
                }
            if (m_entries.size() >= kCapacity)
                m_entries.erase(m_entries.begin());
            m_entries.push_back({guid, invSlot, item, why, now});
            return true;
        }

        /// Each entry: `look(guid, invSlot)` gives a Seen; an entry ready and at least `minAge` old (the caller's clock
        /// `now`) calls `lay(entry, itemSlot)` once and goes; one whose player is gone, whose item changed or whose
        /// slot is laid goes without a call; any other stays. Returns how many were laid.
        template <class Look, class Lay>
        uint32_t Walk(Look&& look, Lay&& lay, uint64_t now = 0, uint64_t minAge = 0)
        {
            uint32_t laid = 0;
            // The ready ones out first: `lay` re-enters EquipVisibleItem, which may remember again.
            std::vector<Entry> ready;
            for (size_t i = 0; i < m_entries.size();)
            {
                const Entry e = m_entries[i];
                const Seen s = look(e.guid, e.invSlot);
                const bool gone = !s.present || s.item != e.item || s.laid != 0;
                const bool can = !gone && s.display > 0 && s.canEquip && s.component && now - e.since >= minAge;
                if (gone || can)
                {
                    m_entries.erase(m_entries.begin() + static_cast<std::ptrdiff_t>(i));
                    if (can)
                        ready.push_back(e);
                    continue;
                }
                ++i;
            }
            for (const Entry& e : ready)
            {
                lay(e, ItemSlotOf(e.invSlot));
                ++laid;
            }
            return laid;
        }

        size_t Size() const { return m_entries.size(); }
        void Clear() { m_entries.clear(); }

    private:
        std::vector<Entry> m_entries;
    };
}
