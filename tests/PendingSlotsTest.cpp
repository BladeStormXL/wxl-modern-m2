// SPDX-License-Identifier: GPL-3.0-or-later
// A player's armour the client did not lay on its model, laid once it can (character/items/PendingSlots.hpp), without
// the client: the tracker's walk and VisibleItem_C::GetDisplayID's answer with RetailItems.

#include "Check.hpp"

#include "character/items/PendingSlots.hpp"

#include <cstdint>
#include <map>
#include <utility>
#include <vector>

namespace pending = wxl_modern_m2::character::items::pending;

namespace
{
    constexpr uint64_t kPlayer = 0x0000000000000004ull;
    constexpr uint32_t kChest = 4, kLegs = 6, kMainHand = 15, kTabard = 18;
    constexpr uint32_t kTagBase = 0x40000000u;

    /// A made-up world: each (player, inventory slot)'s state, and the refreshes asked.
    struct World
    {
        std::map<std::pair<uint64_t, uint32_t>, pending::Seen> slots;
        std::vector<std::pair<uint64_t, uint32_t>> laid; ///< (player, item slot) per RefreshComponentItem

        pending::Seen& At(uint64_t guid, uint32_t invSlot) { return slots[{guid, invSlot}]; }

        uint32_t Walk(pending::Tracker& t)
        {
            return t.Walk([this](uint64_t g, uint32_t s) { const auto it = slots.find({g, s}); return it == slots.end() ? pending::Seen{} : it->second; },
                          [this](const pending::Entry& e, uint32_t itemSlot) { laid.emplace_back(e.guid, itemSlot); });
        }
    };

    pending::Seen Worn(uint32_t item, int32_t display)
    {
        pending::Seen s;
        s.present = true, s.item = item, s.display = display, s.canEquip = true, s.component = true, s.laid = 0;
        return s;
    }

    void TrackerLaysOnceWhenTheDisplayArrives()
    {
        pending::Tracker t;
        World w;
        w.At(kPlayer, kChest) = Worn(2000123, 0);
        t.Remember(kPlayer, kChest, 2000123, pending::Why::Display, 0);
        CHECK(t.Size() == 1);
        // The item cache has not answered: nothing laid, the entry kept.
        CHECK(w.Walk(t) == 0 && w.laid.empty() && t.Size() == 1);
        // The answer: one RefreshComponentItem of the chest's item slot (3), then nothing more.
        w.At(kPlayer, kChest).display = 55001;
        CHECK(w.Walk(t) == 1);
        CHECK(w.laid.size() == 1 && w.laid[0].first == kPlayer && w.laid[0].second == 3);
        CHECK(t.Size() == 0 && w.Walk(t) == 0 && w.laid.size() == 1);
    }

    void TrackerDropsAGoneOrChangedOrLaidSlot()
    {
        pending::Tracker t;
        World w;
        // The player gone (out of range, the map left).
        t.Remember(kPlayer, kChest, 2000123, pending::Why::Display, 0);
        CHECK(w.Walk(t) == 0 && t.Size() == 0 && w.laid.empty());
        // The slot's item changed (the client lays the new one itself).
        w.At(kPlayer, kLegs) = Worn(2000124, 0);
        t.Remember(kPlayer, kLegs, 2000999, pending::Why::Display, 0);
        w.At(kPlayer, kLegs).display = 55002;
        CHECK(w.Walk(t) == 0 && t.Size() == 0 && w.laid.empty());
        // The client laid the slot itself meanwhile (an equip change, a form left).
        w.At(kPlayer, kChest) = Worn(2000123, 0);
        t.Remember(kPlayer, kChest, 2000123, pending::Why::Form, 0);
        w.At(kPlayer, kChest).display = 55001;
        w.At(kPlayer, kChest).laid = 55001;
        CHECK(w.Walk(t) == 0 && t.Size() == 0 && w.laid.empty());
    }

    void TrackerWaitsForTheFormAndTheComponent()
    {
        pending::Tracker t;
        World w;
        w.At(kPlayer, kChest) = Worn(2000123, 55001);
        w.At(kPlayer, kChest).canEquip = false;
        t.Remember(kPlayer, kChest, 2000123, pending::Why::Form, 0);
        CHECK(w.Walk(t) == 0 && t.Size() == 1);
        w.At(kPlayer, kChest).canEquip = true;
        w.At(kPlayer, kChest).component = false;
        CHECK(w.Walk(t) == 0 && t.Size() == 1);
        w.At(kPlayer, kChest).component = true;
        CHECK(w.Walk(t) == 1 && t.Size() == 0 && w.laid.size() == 1);
    }

    void TrackerKeepsBodySlotsAlone()
    {
        pending::Tracker t;
        t.Remember(kPlayer, kMainHand, 1, pending::Why::Display, 0);
        t.Remember(kPlayer, kTabard, 1, pending::Why::Display, 0);
        t.Remember(kPlayer, 1, 1, pending::Why::Display, 0); // neck
        t.Remember(0, kChest, 1, pending::Why::Display, 0);
        t.Remember(kPlayer, kChest, 0, pending::Why::Display, 0);
        CHECK(t.Size() == 0);
        // One entry per player and slot, the last item kept; bounded.
        t.Remember(kPlayer, kChest, 1, pending::Why::Display, 0);
        t.Remember(kPlayer, kChest, 2, pending::Why::Display, 0);
        CHECK(t.Size() == 1);
        for (uint64_t g = 1; g <= pending::Tracker::kCapacity + 10; ++g)
            t.Remember(g << 8, kLegs, 1, pending::Why::Display, 0);
        CHECK(t.Size() == pending::Tracker::kCapacity);
        // The item slots, CCharacterComponent::GetInvSlotForItemSlot's inverse.
        CHECK(pending::ItemSlotOf(0) == 0 && pending::ItemSlotOf(2) == 1 && pending::ItemSlotOf(3) == 2 && pending::ItemSlotOf(4) == 3);
        CHECK(pending::ItemSlotOf(5) == 4 && pending::ItemSlotOf(6) == 5 && pending::ItemSlotOf(7) == 6 && pending::ItemSlotOf(8) == 7);
        CHECK(pending::ItemSlotOf(9) == 8 && pending::ItemSlotOf(14) == 10 && pending::ItemSlotOf(18) == pending::kNoItemSlot);
    }

    void WatchLaysALostSlotAfterAWatch()
    {
        // A worn chest the component lacks (taken off by a path that never lays it again): remembered, laid once the
        // entry is a watch old, then nothing more; the client laying it first drops it.
        pending::Seen worn = Worn(19019, 55001);
        CHECK(pending::LostSlot(worn, false, false));
        CHECK(!pending::LostSlot(worn, true, false));   // the helm or cloak hidden by the player
        CHECK(!pending::LostSlot(worn, false, true));   // an NPC's baked skin
        pending::Seen laid = worn;
        laid.laid = 55001;
        CHECK(!pending::LostSlot(laid, false, false));
        pending::Seen form = worn;
        form.canEquip = false;
        CHECK(!pending::LostSlot(form, false, false));
        pending::Seen unknown = worn;
        unknown.display = 0;
        CHECK(!pending::LostSlot(unknown, false, false));
        for (uint32_t s : pending::kWatchedSlots)
            CHECK(s != 0 && s != 2 && pending::ItemSlotOf(s) != pending::kNoItemSlot);

        pending::Tracker t;
        World w;
        w.At(kPlayer, kChest) = worn;
        CHECK(t.Remember(kPlayer, kChest, 19019, pending::Why::Lost, 1000));
        // Found empty again by the next watch: the entry keeps its time.
        CHECK(!t.Remember(kPlayer, kChest, 19019, pending::Why::Lost, 1250));
        CHECK(t.Walk([&](uint64_t g, uint32_t s) { return w.slots[{g, s}]; }, [&](const pending::Entry& e, uint32_t i) { w.laid.emplace_back(e.guid, i); },
                     1100, 250) == 0);
        CHECK(t.Size() == 1 && w.laid.empty());
        CHECK(t.Walk([&](uint64_t g, uint32_t s) { return w.slots[{g, s}]; }, [&](const pending::Entry& e, uint32_t i) { w.laid.emplace_back(e.guid, i); },
                     1250, 250) == 1);
        CHECK(t.Size() == 0 && w.laid.size() == 1 && w.laid[0].second == 3);
        // The client lays it within the watch: dropped, no refresh.
        CHECK(t.Remember(kPlayer, kChest, 19019, pending::Why::Lost, 2000));
        w.At(kPlayer, kChest).laid = 55001;
        CHECK(t.Walk([&](uint64_t g, uint32_t s) { return w.slots[{g, s}]; }, [&](const pending::Entry& e, uint32_t i) { w.laid.emplace_back(e.guid, i); },
                     2300, 250) == 0);
        CHECK(t.Size() == 0 && w.laid.size() == 1);
    }

    void DisplayAnswerDrawsARetailItemAtOnce()
    {
        // Item 19019 has a retail appearance (its tag 0x40000007 whatever the display), item 2000123 none.
        auto tagOf = [](uint32_t item, uint32_t) { return item == 19019 ? kTagBase + 7 : 0u; };
        auto tagOfDisplay = [](uint32_t display) { return display == 141212 ? kTagBase + 9 : 0u; };
        // The item cache has not answered: before, 0 (EquipVisibleItem returned, the item never drawn); now its tag.
        CHECK(pending::DisplayAnswer(0, 19019, kTagBase, tagOf, tagOfDisplay) == kTagBase + 7);
        // No retail appearance: 0 stays 0 (the tracker lays it once the answer comes).
        CHECK(pending::DisplayAnswer(0, 2000123, kTagBase, tagOf, tagOfDisplay) == 0);
        CHECK(pending::DisplayAnswer(0, 0, kTagBase, tagOf, tagOfDisplay) == 0);
        // A known display: the item's tag, else its display's, else itself; a tag or a negative value as it is.
        CHECK(pending::DisplayAnswer(5000, 19019, kTagBase, tagOf, tagOfDisplay) == kTagBase + 7);
        CHECK(pending::DisplayAnswer(141212, 2000123, kTagBase, tagOf, tagOfDisplay) == kTagBase + 9);
        CHECK(pending::DisplayAnswer(5000, 2000123, kTagBase, tagOf, tagOfDisplay) == 5000);
        CHECK(pending::DisplayAnswer(kTagBase + 3, 19019, kTagBase, tagOf, tagOfDisplay) == kTagBase + 3);
        CHECK(pending::DisplayAnswer(0xFFFFFFFFu, 19019, kTagBase, tagOf, tagOfDisplay) == 0xFFFFFFFFu);
    }
}

int main()
{
    TrackerLaysOnceWhenTheDisplayArrives();
    TrackerDropsAGoneOrChangedOrLaidSlot();
    TrackerWaitsForTheFormAndTheComponent();
    TrackerKeepsBodySlotsAlone();
    WatchLaysALostSlotAfterAWatch();
    DisplayAnswerDrawsARetailItemAtOnce();
    if (g_failures)
        std::printf("%d failure(s)\n", g_failures);
    return g_failures ? 1 : 0;
}
