// SPDX-License-Identifier: GPL-3.0-or-later
// What RetailItemsPendingSlots (character/items/PendingSlots.hpp) calls and hooks, in Wow.exe's own image:
// CGPlayer_C::EquipVisibleItem (0x006E08C0, thiscall item and slot, `ret 8`) asks GetDisplayID first and lays the
// armour through AddItemBySlot; CGUnit_C::RefreshComponentItem (0x00723730, thiscall item slot, `ret 4`) asks
// CanEquipItemsInThisForm, takes the slot's visible item and calls EquipVisibleItem; UpdateInventoryComponent
// (0x006E1E10), the world's equip change, calls EquipVisibleItem too.

#include "StockImage.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace
{
    namespace stock = wxl::stock;
    using stock::Check;

    constexpr uint32_t kEquipVisibleItem = 0x006E08C0;
    constexpr uint32_t kRefreshComponentItem = 0x00723730;
    constexpr uint32_t kUpdateInventoryComponent = 0x006E1E10;
    constexpr uint32_t kGetDisplayID = 0x00758E50;
    constexpr uint32_t kAddItemBySlot = 0x004F2880;
    constexpr uint32_t kCanEquipItemsInThisForm = 0x007202C0;
    constexpr uint32_t kGetVisibleItem = 0x006DE330;
    constexpr uint32_t kRemoveItem = 0x004EE460;

    uint8_t Byte(uint32_t at) { return *reinterpret_cast<const uint8_t*>(static_cast<uintptr_t>(at)); }
    uint32_t U32(uint32_t at)
    {
        uint32_t v;
        std::memcpy(&v, reinterpret_cast<const void*>(static_cast<uintptr_t>(at)), 4);
        return v;
    }

    /// Where the first `call rel32` to `target` starts within `span` bytes from `from` (0: none).
    uint32_t CallWithin(uint32_t from, uint32_t span, uint32_t target)
    {
        for (uint32_t at = from; at < from + span; ++at)
            if (Byte(at) == 0xE8 && at + 5 + U32(at + 1) == target)
                return at;
        return 0;
    }

    /// Whether `ret n` (C2 n 00) is within `span` bytes from `from`.
    bool ReturnsPopping(uint32_t from, uint32_t span, uint8_t n)
    {
        for (uint32_t at = from; at + 2 < from + span; ++at)
            if (Byte(at) == 0xC2 && Byte(at + 1) == n && Byte(at + 2) == 0)
                return true;
        return false;
    }
}

int main(int argc, char** argv)
{
    const char* exe = stock::ExePath(argc, argv);
    std::string why;
    if (!exe || !stock::Map(exe, why))
    {
        std::printf("skipped: %s\n", exe ? why.c_str() : "no Wow.exe");
        return stock::kSkipped;
    }

    // EquipVisibleItem: 277 bytes; GetDisplayID asked before anything is laid, AddItemBySlot after; two stack arguments.
    const uint32_t display = CallWithin(kEquipVisibleItem, 0x40, kGetDisplayID);
    const uint32_t laid = CallWithin(kEquipVisibleItem, 0x115, kAddItemBySlot);
    Check(display != 0, "EquipVisibleItem asks GetDisplayID first");
    Check(laid != 0 && laid > display, "EquipVisibleItem lays the armour through AddItemBySlot after it");
    Check(CallWithin(kEquipVisibleItem, 0x115, kCanEquipItemsInThisForm) != 0, "EquipVisibleItem asks CanEquipItemsInThisForm");
    Check(ReturnsPopping(kEquipVisibleItem, 0x115, 8), "EquipVisibleItem is thiscall with two arguments (ret 8)");

    // RefreshComponentItem: 177 bytes; CanEquipItemsInThisForm, RemoveItem, GetVisibleItem, then EquipVisibleItem; one
    // stack argument.
    const uint32_t can = CallWithin(kRefreshComponentItem, 0x20, kCanEquipItemsInThisForm);
    const uint32_t equip = CallWithin(kRefreshComponentItem, 0xB1, kEquipVisibleItem);
    Check(can != 0, "RefreshComponentItem asks CanEquipItemsInThisForm first");
    Check(CallWithin(kRefreshComponentItem, 0xB1, kRemoveItem) != 0, "RefreshComponentItem empties the item slot (RemoveItem)");
    Check(CallWithin(kRefreshComponentItem, 0xB1, kGetVisibleItem) != 0, "RefreshComponentItem takes the slot's visible item");
    Check(equip != 0 && equip > can, "RefreshComponentItem lays it again through EquipVisibleItem");
    Check(ReturnsPopping(kRefreshComponentItem, 0xB1, 4), "RefreshComponentItem is thiscall with one argument (ret 4)");

    // The world's equip change goes through EquipVisibleItem, the hook's way in.
    Check(CallWithin(kUpdateInventoryComponent, 0x400, kEquipVisibleItem) != 0, "UpdateInventoryComponent calls EquipVisibleItem");

    // The head and the shoulders the watch leaves alone: the barber shop and the X-ray vision take them off through
    // RemoveItemBySlot while the item stays worn.
    constexpr uint32_t kRemoveItemBySlot = 0x004EE6D0;
    Check(CallWithin(0x0052F9B0, 0x200, kRemoveItemBySlot) != 0, "the barber shop's SMSG_ENABLE_BARBER_SHOP takes slots off (RemoveItemBySlot)");
    Check(CallWithin(0x006D73E0, 0x80, kRemoveItemBySlot) != 0, "XRayVisionEffectProc takes slots off (RemoveItemBySlot)");
    return stock::Result();
}
