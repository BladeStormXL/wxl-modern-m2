// SPDX-License-Identifier: GPL-3.0-or-later
// Worn items drawn with their retail appearance (character/items/RetailItems.hpp): the hooks on the client's item rows,
// display ids, layers and AddItem.

#include "character/items/RetailItems.hpp"

#include "bind/FileNames.hpp"
#include "character/items/BeltBuckles.hpp"
#include "character/items/HandRowCallers.hpp"
#include "character/items/ItemAppearance.hpp"
#include "character/items/ItemCollections.hpp"
#include "character/items/ItemTables.hpp"
#include "character/items/PendingSlots.hpp"
#include "character/items/RetailDisplayRule.hpp"
#include "character/items/RetailItemsInternal.hpp"
#include "character/looks/CharacterGeosets.hpp"
#include "character/sheet/SkinSheet.hpp"

#include "wxl/offsets/CGUnitData.hpp"
#include "wxl/offsets/CGUnit_C.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <intrin.h>
#include <string>

namespace wxl_modern_m2::character::items
{
    using namespace wxl_modern_m2::client;
    using namespace detail;

    namespace
    {
        /// Strings a made row points at: nothing, and each tag's marker of a section its retail display paints and of
        /// a model it names (non-empty, so the client lays the layer out and asks for the model's path). One string a
        /// tag: CCharacterComponent::UpdateTextureSlot (0x004EE380) keeps a layer when the new row's texture string is
        /// the old row's by address, so two items may not share one.
        const char kEmpty[1] = "";

        // ---- the trace of a retail item's layers (worn in the world, no layer of it painted) ----

        /// CCharacterComponent's fields the layers go through (ItemsLoaded 0x004ED6D0: m_dirtySections +0x0C,
        /// 10 CharacterSections from +0x1D0 of 0x3C bytes: m_layerTex[7] +0x00, m_layerItemDisplayId[7] +0x1C,
        /// m_layerMask +0x38; m_flags +0x08; ComponentData m_flags +0x3C, its bit 0 an NPC's baked skin: AddItem and
        /// UpdateTextureSlot lay no layer out then).
        uint32_t U32At(const uint8_t* p, size_t at) { return *reinterpret_cast<const uint32_t*>(p + at); }
        uint32_t LayerDisplay(const uint8_t* p, uint32_t section, uint32_t layer) { return U32At(p, 0x1D0 + section * 0x3C + 0x1C + layer * 4); }
        const void* LayerTexture(const uint8_t* p, uint32_t section, uint32_t layer)
        {
            return *reinterpret_cast<const void* const*>(p + 0x1D0 + section * 0x3C + layer * 4);
        }

        std::string Hex(uint32_t v)
        {
            char b[16];
            std::snprintf(b, sizeof b, "0x%X", v);
            return b;
        }

        /// The layers holding a display: "section/layer(texture made or not)" each.
        std::string LayersOf(const uint8_t* p, uint32_t display)
        {
            std::string out;
            for (uint32_t s = 0; s < 10; ++s)
                for (uint32_t l = 0; l < 7; ++l)
                    if (LayerDisplay(p, s, l) == display)
                        out += (out.empty() ? "" : " ") + std::to_string(s) + "/" + std::to_string(l) + (LayerTexture(p, s, l) ? "(texture)" : "(none yet)") +
                               (((U32At(p, 0x1D0 + s * 0x3C + 0x38) >> l) & 1) ? "(shown)" : "");
            return out.empty() ? "none" : out;
        }

        std::string StateOf(const uint8_t* p)
        {
            namespace cc = off::CCharacterComponent::fields;
            return "component " + Hex(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p))) + " flags " + Hex(U32At(p, cc::m_flags)) + " dirty " +
                   Hex(U32At(p, cc::m_dirtySections)) + " data flags " + Hex(U32At(p, 0x3C)) + (RetailBody(p) ? ", a retail body" : ", not a retail body") +
                   (skin::Composes(p) ? ", its sheet ours" : ", its sheet the client's") + (InWorld() ? ", in the world" : ", on a glue screen");
        }

        /// After the client's AddItem of a tag: where its layers went (once per tag, component and screen).
        void TraceAdd(uint8_t* self, int32_t slot, const uint8_t* record)
        {
            const uint32_t id = record ? rec::U32(record, rec::kId) : 0;
            Entry e;
            if (!g_config.trace || !self || !EntryOf(id, e))
                return;
            uint32_t painted = 0;
            for (uint32_t s = 0; s < 8; ++s)
                if (rec::Str(record, rec::m_texture + 4 * s) == e.marker)
                    painted |= 1u << s;
            Tell(false, "trace-add", (uint64_t{id} << 33) ^ (uint64_t{static_cast<uint32_t>(reinterpret_cast<uintptr_t>(self))} << 1) ^ (InWorld() ? 1u : 0u),
                 "trace: AddItem slot " + std::to_string(slot) + " of item " + std::to_string(e.item) + " (display id " + std::to_string(id) +
                     ", ItemDisplayInfo " + std::to_string(e.display.id) + "): its row's marked sections " + Hex(painted) + " (of " +
                     Hex(e.sections) + "); its layers (section/layer) " + LayersOf(self, id) + "; " + StateOf(self) + " (RetailItemsTrace)");
        }
    }

    // WowClientDB_RLE<ItemDisplayInfoRec>::GetRecord, Wow.exe 0x004CFD90 (thiscall: id, record out).
    int32_t __fastcall ItemDisplayInfo_GetRecord(void* db, void* edx, int32_t id, uint8_t* out)
    {
        if (static_cast<uint32_t>(id) < kTagBase || !out)
        {
            const int32_t found = g_getRecord(db, edx, id, out);
            if (found || !out || id <= 0 || !g_config.on || !g_config.handRows)
                return found;
            // A weapon's display the client has no row of (a retail item the server knows and the client does not:
            // 237739's 709255): the selection screen, the creation screen and the DressUpModels read its row
            // before AddHandItem and draw nothing without one, where the world asks its tag (VisibleItem_C::GetDisplayID).
            // Those calls alone get the row of its retail display's tag, which AddHandItem draws with the retail files.
            const auto from = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(_ReturnAddress()));
            const char* who = hand_rows::CallerName(from);
            const uint32_t tag = who ? TagOfRetailDisplay(static_cast<uint32_t>(id)) : 0;
            if (!tag || !ItemDisplayInfo_GetRecord(db, edx, static_cast<int32_t>(tag), out))
                return found;
            Tell(false, "hand-row", (uint64_t{static_cast<uint32_t>(id)} << 32) | from,
                 "display " + std::to_string(id) + " (no row of ItemDisplayInfo.dbc) asked by " + who +
                     " before AddHandItem: the row of display id " + std::to_string(tag) + " given, its weapon drawn (RetailItemsHandRows)");
            return 1;
        }
        Entry e;
        if (!EntryOf(static_cast<uint32_t>(id), e))
            return g_getRecord(db, edx, id, out);
        if (!e.display3 || !g_getRecord(db, edx, static_cast<int32_t>(e.display3), out))
        {
            // An item of no 3.3.5 row (the creation screen's retail outfit): a row of nothing but the retail one.
            std::memset(out, 0, rec::kSize);
            for (size_t at : {rec::m_modelName_0, rec::m_modelName_1, rec::m_modelTexture_0, rec::m_modelTexture_1, rec::m_inventoryIcon_0, rec::m_inventoryIcon_1})
                rec::Str(out, at) = kEmpty;
            for (uint32_t s = 0; s < 8; ++s)
                rec::Str(out, rec::m_texture + 4 * s) = kEmpty;
        }
        rec::U32(out, rec::kId) = static_cast<uint32_t>(id);
        // The client's three geoset groups (sleeves or gloves, the legs and the robe: GeosRenderPrep, UpdateItem's
        // layers) are the retail display's first three.
        for (uint32_t g = 0; g < 3; ++g)
            rec::U32(out, rec::m_geosetGroup + 4 * g) = e.display.geoset[g];
        // Its body textures: a section the retail display paints, the marker; any other, none.
        for (uint32_t s = 0; s < 8; ++s)
            rec::Str(out, rec::m_texture + 4 * s) = (e.sections >> s) & 1 ? e.marker : kEmpty;
        // Its attached models: named (the client asks for a name before it composes a helm's path), the retail files
        // given where the path is made.
        for (uint32_t m = 0; m < 2; ++m)
            if (e.display.modelRes[m] && e.display.modelType[m] == 0 && !*rec::Str(out, rec::m_modelName_0 + 4 * m))
                rec::Str(out, rec::m_modelName_0 + 4 * m) = e.marker;
        // Its glow and particle colour, the retail row's: every reader of them reads this row
        // (AddLink's ItemVisual and ParticleColorID, GetItemEnchantmentVisualID).
        if (e.ownEffects)
            retail_display::WriteEffects(out, e.item ? retail_display::MergeEffects(e.effects, rec::U32(out, rec::m_itemVisual),
                                                                                    rec::U32(out, rec::m_particleColorID))
                                                     : e.effects);
        return 1;
    }

    // VisibleItem_C::GetDisplayID, Wow.exe 0x00758E50 (thiscall): a player's visible item's display, from its ItemID.
    uint32_t __fastcall VisibleItem_C_GetDisplayID(const int32_t* item, void* edx)
    {
        const uint32_t display = g_getDisplayId(item, edx);
        if (!g_config.on || !item || static_cast<int32_t>(display) < 0 || display >= kTagBase)
            return display;
        // An item of no retail appearance by its ItemID (the server's own entries, which the client's Item.dbc lacks):
        // its display, when that is a retail one the client has no drawing of (TagOfRetailDisplay). Its
        // weapons too: CGPlayer_C::GetVirtualItemDisplayID (0x006E05D0) asks here (0x006E062A), and
        // GetVirtualItemDisplayRec (0x006DC7E0) reads the tag's row, which AddHandItem draws. A display still 0 (the
        // item cache has not answered and Item.dbc lacks the item) takes the item's retail appearance when it has one:
        // EquipVisibleItem returns on 0 and nothing calls it again when the answer comes (PendingSlots.hpp).
        const uint32_t tag = pending::DisplayAnswer(
            display, static_cast<uint32_t>(std::abs(item[0])), kTagBase, [](uint32_t i, uint32_t d) { return Tag(i, d); },
            [](uint32_t d) { return TagOfRetailDisplay(d); });
        if (tag == display)
            return display;
        // Who asked (once per item and caller: EquipVisibleItem 0x006E08C0 lays it on the world's model).
        if (g_config.trace)
        {
            const auto from = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(_ReturnAddress()));
            Tell(false, "trace-display", (uint64_t{static_cast<uint32_t>(std::abs(item[0]))} << 32) | from,
                 "trace: VisibleItem_C::GetDisplayID of item " + std::to_string(std::abs(item[0])) + " (display " + std::to_string(display) +
                     ") -> display id " + std::to_string(tag) +
                     ", asked from " + Hex(from) + (InWorld() ? " in the world" : " on a glue screen") + " (RetailItemsTrace)");
        }
        return tag;
    }

    // CGUnit_C::GetVirtualItemDisplayRec, Wow.exe 0x0071F540 (thiscall: slot, record out): a unit's (not a player's:
    // CGPlayer_C has its own, 0x006DC7E0) weapon of its virtual item slot. 7 613 retail models of the deployment take
    // a 3.3.5 model's path, 356 of them with no texture to replace: their ItemID's retail display names
    // the model of the right colour.
    int32_t __fastcall CGUnit_C_GetVirtualItemDisplayRec(uint8_t* unit, void* edx, uint32_t slot, uint8_t* record)
    {
        const int32_t found = g_virtualItemRec(unit, edx, slot, record);
        if (!found || !g_config.on || !g_config.npcWeapons || slot > 2 || !unit || !record)
            return found;
        const auto* data = *reinterpret_cast<const uint8_t* const*>(unit + off::CGUnit_C::fields::m_unit);
        const uint32_t item = data ? reinterpret_cast<const uint32_t*>(data + off::CGUnitData::fields::m_unitVirtualItemSlotId)[slot] : 0;
        if (const uint32_t tag = Tag(item, rec::U32(record, rec::kId)))
            ItemDisplayInfo_GetRecord(kItemDisplayInfoDb, nullptr, static_cast<int32_t>(tag), record);
        return found;
    }

    // CCharacterComponent::ItemsLoaded, Wow.exe 0x004ED6D0 (thiscall: wait; its result in al): the dirty sections'
    // layers loaded. Traced only: a tag's layer still to load (once per tag, section and component).
    uint32_t __fastcall CCharacterComponent_ItemsLoaded(uint8_t* self, void* edx, int32_t wait)
    {
        if (g_config.trace && self)
        {
            const uint32_t dirty = U32At(self, off::CCharacterComponent::fields::m_dirtySections);
            for (uint32_t s = 0; s < 10; ++s)
                if ((dirty >> s) & 1)
                    for (uint32_t l = 0; l < 7; ++l)
                        if (const uint32_t d = LayerDisplay(self, s, l); d >= kTagBase && !LayerTexture(self, s, l))
                            Tell(false, "trace-load", (uint64_t{d} << 36) ^ (uint64_t{s} << 32) ^ static_cast<uint32_t>(reinterpret_cast<uintptr_t>(self)),
                                 "trace: ItemsLoaded(" + std::to_string(wait) + ") to load section " + std::to_string(s) + " layer " + std::to_string(l) +
                                     " of display id " + std::to_string(d) + "; " + StateOf(self) + " (RetailItemsTrace)");
        }
        return g_itemsLoaded(self, edx, wait);
    }

    // CCharacterComponent::AddItem, Wow.exe 0x004F2640 (thiscall: item slot, record, item visual).
    void __fastcall CCharacterComponent_AddItem(uint8_t* self, void* edx, int32_t slot, const uint8_t* record, int32_t visual)
    {
        // The glue screens give displays alone: a display all of whose items have the same retail appearance takes it.
        if (g_config.on && record && !InWorld() && !NpcComponent(self))
        {
            const uint32_t id = rec::U32(record, rec::kId);
            if (id && id < kTagBase)
                if (const uint32_t tag = TagByDisplay(id))
                {
                    uint8_t tagged[rec::kSize];
                    if (ItemDisplayInfo_GetRecord(kItemDisplayInfoDb, nullptr, static_cast<int32_t>(tag), tagged))
                    {
                        g_addItem(self, edx, slot, tagged, visual);
                        TraceAdd(self, slot, tagged);
                        buckles::AfterAddItem(self, slot, visual);
                        return collections::AfterAddItem(self, slot);
                    }
                }
        }
        g_addItem(self, edx, slot, record, visual);
        TraceAdd(self, slot, record);
        // A belt's buckle: a model the client attaches to no belt (character/items/BeltBuckles.hpp); an item's collection
        // model, which follows the character's bones (character/items/ItemCollections.hpp).
        buckles::AfterAddItem(self, slot, visual);
        collections::AfterAddItem(self, slot);
    }

    // CCharacterComponent::AddItem(slot, display id, visual), Wow.exe 0x004F2830 (thiscall, ret 0xC): the record of the
    // display read (GetRecord), then AddItem(record) (0x004F2640); nothing when the client's table has no row of it
    // (its code: CopyRowData then a jump past the call). AddItemBySlot (0x004F2880), the selection screen's
    // dressing, takes this way: a retail item the client does not know (its display the retail one) was
    // never drawn there. So do the dressing room (CGDressUpModelFrame::TryOnWithVisual, 11 calls) and the
    // mirror images. Such a display takes the retail ItemDisplayInfo of its id (TagOfRetailDisplay): one the client has
    // no row of, or one whose row draws nothing and no item names (the added rows for the generated items); with
    // RetailItemsPreferRetail, one whose row draws when the retail row of its id draws too. Then, on the glue screens,
    // a display of Item.dbc's items takes their retail appearance first (TagByDisplay), as the AddItem below would
    // have given it had the retail row of its id not been taken here.
    void __fastcall CCharacterComponent_AddItemById(uint8_t* self, void* edx, int32_t slot, int32_t display, int32_t visual)
    {
        if (g_config.on && display > 0 && static_cast<uint32_t>(display) < kTagBase)
        {
            uint32_t tag = g_config.preferRetail && !InWorld() && self && !NpcComponent(self) ? TagByDisplay(static_cast<uint32_t>(display)) : 0;
            if (!tag)
                tag = TagOfRetailDisplay(static_cast<uint32_t>(display));
            if (tag)
                display = static_cast<int32_t>(tag);
        }
        g_addItemById(self, edx, slot, display, visual);
    }

    // CCharacterComponent::LoadItemComponentTexture, Wow.exe 0x004E6FB0 (thiscall: record, section): a layer's texture.
    void* __fastcall CCharacterComponent_LoadItemComponentTexture(uint8_t* self, void* edx, const uint8_t* record, uint32_t section)
    {
        Entry e;
        if (!record || section >= 8 || !EntryOf(rec::U32(record, rec::kId), e) || rec::Str(record, rec::m_texture + 4 * section) != e.marker)
        {
            if (g_config.trace && record && rec::U32(record, rec::kId) >= kTagBase)
                Tell(true, "trace-skip", (uint64_t{rec::U32(record, rec::kId)} << 8) | section,
                     "trace: LoadItemComponentTexture section " + std::to_string(section) + " of display id " + std::to_string(rec::U32(record, rec::kId)) +
                         ": " + (EntryOf(rec::U32(record, rec::kId), e) ? "its texture string not the tag's marker" : "no entry of that tag") +
                         ": the client's path (RetailItemsTrace)");
            return g_loadTexture(self, edx, record, section);
        }
        if (g_config.trace && self)
            Tell(false, "trace-tex", (uint64_t{rec::U32(record, rec::kId)} << 36) ^ (uint64_t{section} << 32) ^ static_cast<uint32_t>(reinterpret_cast<uintptr_t>(self)),
                 "trace: LoadItemComponentTexture section " + std::to_string(section) + " of item " + std::to_string(e.item) + " (display id " +
                     std::to_string(rec::U32(record, rec::kId)) + "); " + StateOf(self) + " (RetailItemsTrace)");
        const Component c{self};
        const Wearer w = WearerOf(c);
        uint32_t extra = 0;
        const uint32_t fdid = SectionTexture(Tables(), e.display.id, section, w, &extra);
        char path[bind::kNameSize];
        if (FileOf(fdid, "blp", path))
        {
            Tell(false, "texture", (uint64_t{e.item} << 40) | (uint64_t{section} << 32) | (w.race << 8) | (w.sex << 4) | (w.cls & 0xF),
                 "item " + std::to_string(e.item) + " section " + std::to_string(section) + " (race " + std::to_string(w.race) + " sex " +
                     std::to_string(w.sex) + " class " + std::to_string(w.cls) + "): " + path);
            if (extra)
                Tell(true, "extra-section", (uint64_t{e.display.id} << 8) | section,
                     "ItemDisplayInfo " + std::to_string(e.display.id) + " section " + std::to_string(section) + ": " + std::to_string(extra) +
                         " more material(s), the first painted");
            return stock::TextureCacheCreateTexture(path);
        }
        // The file missing (or no file for this wearer): the section's 3.3.5 texture, when the item has one.
        uint8_t row3[rec::kSize];
        const bool have3 = Row3(static_cast<int32_t>(e.display3), row3) && *rec::Str(row3, rec::m_texture + 4 * section);
        Tell(true, "texture-file", (uint64_t{e.item} << 40) | (uint64_t{section} << 32) | (w.race << 8) | (w.sex << 4),
             "item " + std::to_string(e.item) + " section " + std::to_string(section) + " (race " + std::to_string(w.race) + " sex " +
                 std::to_string(w.sex) + " class " + std::to_string(w.cls) + "): " +
                 (fdid ? "file " + std::to_string(fdid) + " not in the client's files" : std::string("no file of TextureFileData for it")) +
                 (have3 ? ": its 3.3.5 texture" : ": none (no 3.3.5 texture there)"));
        if (have3)
            return g_loadTexture(self, edx, row3, section);
        // A texture the client cannot read: its layer is left out, as a 3.3.5 file missing is (TextureCacheHasMips 0).
        return stock::TextureCacheCreateTexture(fdid ? path : "Item\\TextureComponents\\wxl-retail-item-none.blp");
    }
}
