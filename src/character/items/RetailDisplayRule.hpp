// SPDX-License-Identifier: GPL-3.0-or-later
// Whether a display id the client knows by its display alone is drawn with the retail ItemDisplayInfo of that id
// (character/items/RetailItems.hpp, TagOfRetailDisplay), without the client.
//
// Who asks such a display (from Wow.exe 3.3.5a):
//  - an item the client's Item.dbc lacks (the server's own entries: a generated item, entry 1 000 000 and up, or an
//    imported retail one) has no ItemModifiedAppearance (the deployed table's largest ItemID: 272 336), so its ItemID names
//    no retail appearance and its display, the server's (the item cache), passes raw: VisibleItem_C::GetDisplayID
//    (0x00758E50) to CGPlayer_C::EquipVisibleItem (0x006E08C0) -> AddItemBySlot (0x004F2880) -> AddItem(slot, display
//    id) (0x004F2830, 11 calls), and to CGPlayer_C::GetVirtualItemDisplayID (0x006E05D0, its one call 0x006E062A) ->
//    GetVirtualItemDisplayRec (0x006DC7E0, its vtable slot 0x134) -> GetRecord -> AddHandItem (0x004EACD0); the
//    dressing room (CGDressUpModelFrame::TryOnWithVisual 0x005980D0: AddItem(slot, display id) 11 calls, AddHandItem
//    once at 0x0059874D);
//  - the server gives such an item a retail display R. The deployed ItemDisplayInfo.dbc has a row at R
//    (ids 1:1) for each R the client lacked, with the icon, geoset groups, flags, sound group and item visual, and
//    neither model nor texture: the client's icon reads that row, the drawing stays the retail files'.
// The rule:
//  - no 3.3.5 row: the retail one (the imported items);
//  - a 3.3.5 row that draws nothing (its two model names, two model textures and eight body textures empty) and that no
//    item of Item.dbc names: the retail one too (RetailItemsIconOnlyRows). From a script over the deployed
//    patch-data tables and patch-db's itemdisplayinfo.db2 (18 697 rows): of the 57 997 rows before those added, 7 594
//    draw nothing, none of them at an id the deployed retail table has, and 5 321 of them are named by an item of Item.dbc
//    (rings, trinkets...): a later export that adds such an id leaves those alone. The 6 797 added rows all draw
//    nothing, no item of Item.dbc names them, and 1 067 of them are at an id the deployed retail table has;
//  - a 3.3.5 row that draws: its own, unless RetailItemsPreferRetail (below).
// RetailItemsPreferRetail (off by default): a 3.3.5 row that draws gives way to the retail row of its id when that row
// draws too (a model, or a body texture: ItemDisplayInfoMaterialRes), except the ids of RetailItemsPreferRetailKeep.
// The display ids of both tables name the same item almost always: from a script over the client's deployed
// ItemDisplayInfo.dbc and the complete 12.1.7 tables (5.tools/retail-port/prefer_retail_keep.py), of the 31 597
// rows that draw and have a retail row of their id, 87 name other files (73 retail rows of nothing, 11 of geosets
// alone, 3 other textures: 302, 3153, 53807): the keep list. A retail row that draws nothing (an icon, geosets alone)
// never takes a row that draws: the icon and the drawing stay the client's. Who asks: the same callers as above (a
// display known alone: mirror images and dressed NPCs through AddItem(slot, display id), an NPC's weapon of no retail
// appearance by its ItemID, a player's item of none, the glue screens' displays no item of Item.dbc names).

#pragma once

#include <cstdint>
#include <vector>

namespace wxl_modern_m2::character::items::retail_display
{
    /// Whether a 3.3.5 row (ItemDisplayInfoRec, wxl/offsets/ItemDisplayInfoRec.hpp) draws nothing: its model names,
    /// model textures and body textures all empty (a null string counts as empty).
    bool DrawsNothing(const uint8_t* record);

    enum class Verdict : uint32_t
    {
        NoRetail,      ///< the retail table has no row of that id: the client's
        Absent,        ///< no 3.3.5 row: the retail one
        IconOnly,      ///< a 3.3.5 row that draws nothing, named by no item: the retail one
        Drawn,         ///< a 3.3.5 row that draws: its own
        NamedByItem,   ///< a 3.3.5 row that draws nothing but an item of Item.dbc names: its own
        IconOnlyOff,   ///< a 3.3.5 row that draws nothing, RetailItemsIconOnlyRows off: its own
        Preferred,     ///< a 3.3.5 row that draws, the retail row drawing too, RetailItemsPreferRetail: the retail one
        Kept,          ///< as Preferred, but its id in RetailItemsPreferRetailKeep: its own
        RetailEmpty,   ///< a 3.3.5 row that draws, RetailItemsPreferRetail, the retail row drawing nothing: its own
    };

    /// RetailItemsPreferRetail for one display: `on` the setting, `retailDraws` whether the retail row of its id names
    /// a model or a body texture, `kept` whether its id is in RetailItemsPreferRetailKeep.
    struct Prefer
    {
        bool on = false, retailDraws = false, kept = false;
    };

    /// The verdict on a display: `record` its 3.3.5 row (null: none), `namedByItem` whether an item of Item.dbc names
    /// it, `retail` whether the retail table has a row of its id, `iconOnlyRows` RetailItemsIconOnlyRows, `prefer`
    /// RetailItemsPreferRetail (read only for a 3.3.5 row that draws; off: Drawn, as before the setting).
    Verdict Judge(const uint8_t* record, bool namedByItem, bool retail, bool iconOnlyRows, const Prefer& prefer = {});

    /// Whether a verdict draws the retail row.
    inline bool Retail(Verdict v) { return v == Verdict::Absent || v == Verdict::IconOnly || v == Verdict::Preferred; }

    /// RetailItemsPreferRetailKeep's ids: decimal numbers separated by anything else (spaces, commas, new lines),
    /// sorted, each once; 0 and numbers past 32 bits left out.
    std::vector<uint32_t> ParseIds(const char* text);

    const char* Name(Verdict v);

    // ---- the effects of the retail row ----
    // The row a tag's GetRecord gives is the client's 3.3.5 row of that id (its icon), with the added columns
    // 23 (ItemVisual, +0x5C) and 24 (ParticleColorID, +0x60) as the export left them: ItemVisual only when it was
    // deployed then, the particle colour never. The client reads both from that row (from the bytes of Wow.exe 3.3.5a):
    //  - CCharacterComponent::AddLink (0x004EAA70): ComponentUtilAddItemVisual (0x004EA8F0) of its itemVisual argument,
    //    which AddHandItem (0x004EACD0) gives as `visual ? visual : row's +0x5C`; then, at 0x004EAB2F, `mov eax, [ebp+1Ch];
    //    mov eax, [eax+60h]; call ReplaceParticleColor` (0x004EA9E0): the row's +0x60 recolours the model's emitters 11 to
    //    13, and an id ParticleColor lacks paints them all green (0xFF00FF00; its min 0x00AD4368, max 0x00AD4364 and rows
    //    0x00AD4378 are g_particleColorDB's (0x00AD4358) +0x10, +0x0C, +0x20). Every AddLink of a worn item (helm,
    //    shoulders, quiver, hands) is given a row read through GetRecord;
    //  - VisibleItem_C::GetItemEnchantmentVisualID (0x00759050): GetDisplayID, GetRecord (0x004CFD90) of it, and -1 when
    //    g_itemVisualsDB (0x00AD3F8C) has the row's +0x5C: the enchantment's visual (WeaponGlow) is not laid then
    //    (CGPlayer_C::UpdateObjComponentVisuals 0x006D6BA0 returns on -1).
    // So a tag of a retail display (no ItemID) gives the retail row's ItemVisual and ParticleColorID instead,
    // each only when the client's table has its row (RetailItemsVisualsFromRetail), else 0.

    struct Effects
    {
        uint32_t visual = 0, particleColor = 0;
        bool visualDropped = false, colorDropped = false; ///< a retail id the client's table lacks, left at 0
    };

    /// The ItemVisual and ParticleColorID a retail display's row takes: the retail ones, each 0 when the client's
    /// table (ItemVisuals, ParticleColor) has no row of it.
    Effects EffectsOf(uint32_t visual, uint32_t particleColor, bool visualKnown, bool colorKnown);

    /// Writes them into a 3.3.5 row (ItemDisplayInfoRec m_itemVisual and m_particleColorID).
    void WriteEffects(uint8_t* record, const Effects& effects);

    /// An item's tag (its ItemID's retail appearance): the retail ones where it has one the client holds,
    /// else the 3.3.5 row's own (`rowVisual`, `rowColor`: the row its display names, read as the client gives it).
    /// From the deployed tables: of the 25 204 items of Item.dbc with a retail appearance, 7 keep a stock glow
    /// the retail row has not (12757's 32, 13314's 42...), 37 a stock colour; a strict retail row would take them away.
    /// The imported items' rows (the icon-only rows at their retail display: 115584's 139974) are 0 and 0: they
    /// take the retail ones (139974: ParticleColorID 1366). The stock value is kept where retail has none (chosen, not
    /// confirmed).
    Effects MergeEffects(const Effects& retail, uint32_t rowVisual, uint32_t rowColor);
}
