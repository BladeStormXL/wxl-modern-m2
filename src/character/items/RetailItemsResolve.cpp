// SPDX-License-Identifier: GPL-3.0-or-later
// Worn items drawn with their retail appearance (character/items/RetailItems.hpp): the tag of an item or of a display,
// made the first time it is asked.

#include "character/items/RetailItems.hpp"

#include "character/items/ItemAppearance.hpp"
#include "character/items/ItemTables.hpp"
#include "character/items/RetailDisplayRule.hpp"
#include "character/items/RetailItemsInternal.hpp"
#include "wxl/Log.hpp"
#include "wxl/offsets/ItemRec.hpp"
#include "wxl/offsets/WowClientDB.hpp"
#include "wxl/offsets/free/G.hpp"

#include <algorithm>
#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace wxl_modern_m2::character::items
{
    using namespace wxl_modern_m2::client;
    using namespace detail;

    namespace
    {
        std::recursive_mutex g_lock;
        std::vector<Entry> g_entries;                                  // by tag - kTagBase
        std::deque<std::string> g_markers;                             // the tags' markers, never moved
        std::map<std::pair<uint32_t, uint32_t>, uint32_t> g_tagOf;     // (item, display3) -> tag
        std::unordered_map<uint32_t, uint32_t> g_displayOfItem;        // item -> retail display (0 none)
        bool g_byDisplayBuilt = false;
        bool g_namedBuilt = false;
        std::unordered_set<uint32_t> g_namedDisplays;                  // the displays some item of Item.dbc names
        std::unordered_map<uint32_t, std::pair<uint32_t, bool>> g_itemOfDisplay; // 3.3.5 display -> (an item, ambiguous)

        /// A tag's effects (character/items/RetailDisplayRule.hpp): the retail row's ItemVisual and
        /// ParticleColorID, each the client's table holds (wxl-db2 fills ItemVisuals and ParticleColor before the
        /// world; read as the client reads them), and what its row will give: a retail display's tag (no ItemID) as
        /// they are, an item's tag over its 3.3.5 row's own. One line a tag.
        void SetEffects(Entry& e, uint32_t retailDisplay)
        {
            uint8_t row3[rec::kSize];
            const bool have3 = Row3(static_cast<int32_t>(e.display3), row3);
            const uint32_t visual3 = have3 ? rec::U32(row3, rec::m_itemVisual) : 0, color3 = have3 ? rec::U32(row3, rec::m_particleColorID) : 0;
            e.ownEffects = g_config.visualsFromRetail;
            e.effects = retail_display::EffectsOf(e.display.itemVisual, e.display.particleColor, InClientTable(off::g_itemVisualsDB, e.display.itemVisual),
                                                  InClientTable(off::g_particleColorDB, e.display.particleColor));
            const retail_display::Effects given = e.item ? retail_display::MergeEffects(e.effects, visual3, color3) : e.effects;
            const std::string who = e.item ? "item " + std::to_string(e.item) + " (display " + std::to_string(e.display3) + ", retail " +
                                                 std::to_string(retailDisplay) + ")"
                                           : "display " + std::to_string(e.display3);
            const uint64_t key = (uint64_t{e.item} << 32) | e.display3;
            if (e.ownEffects && (e.display.itemVisual || e.display.particleColor || visual3 || color3))
                Tell(e.effects.visualDropped || e.effects.colorDropped, e.item ? "effects-item" : "effects", key,
                     who + ": the retail row's ItemVisual " + std::to_string(e.display.itemVisual) +
                         (e.effects.visualDropped ? " (not in the client's ItemVisuals: 0)" : "") + " and ParticleColorID " +
                         std::to_string(e.display.particleColor) +
                         (e.effects.colorDropped ? " (not in the client's ParticleColor: 0, else every emitter green)" : "") + ", the 3.3.5 row's " +
                         std::to_string(visual3) + " and " + std::to_string(color3) + ": its row gives " + std::to_string(given.visual) + " and " +
                         std::to_string(given.particleColor) + (e.item ? ", the 3.3.5 row's where retail has none" : "") + " (RetailItemsVisualsFromRetail)");
            else if (!e.ownEffects && (e.display.itemVisual || e.display.particleColor))
                Tell(false, e.item ? "effects-item-off" : "effects-off", key,
                     who + ": the retail row's ItemVisual " + std::to_string(e.display.itemVisual) + " and ParticleColorID " +
                         std::to_string(e.display.particleColor) + " left, the 3.3.5 row's " + std::to_string(visual3) + " and " + std::to_string(color3) +
                         " kept (RetailItemsVisualsFromRetail off)");
        }

        /// Item.dbc's rows as its file gave them: WowClientDB<ItemRec>'s records (+0x1C, 0x20 bytes each) over
        /// numRecords (+0x08), each with its id (+0x00). From the bytes of Wow.exe 3.3.5a: g_itemDB's vtable 0x00A27EF0 (set
        /// at 0x009D82C7), its LoadRecords 0x0065C760 allocates numRecords << 5 bytes into +0x1C, reads each row at
        /// +0x1C + i * 0x20 while i < [+0x08] and only then makes the index by id (+0x20); GetRecordByIndex 0x0065F690
        /// reads +0x1C + index * 0x20 for index < [+0x08]. No code of Wow.exe names them by address (only +0x0C, +0x10,
        /// +0x20: 39 inlined reads). The index is not the file: an extension may give it rows of items Item.dbc lacks
        /// (wxl-procedural-items: its generated items, and with MissingItemRecords every item of the item cache, from
        /// itemcache.wdb at start), kept in its own storage, never in `records`. Whether an item of Item.dbc names a
        /// display is the file's alone. False when the table is not loaded yet.
        template <class F>
        bool ForEachFileRow(F&& each)
        {
            namespace table = off::WowClientDB_ItemRec::fields;
            const int32_t count = *reinterpret_cast<const int32_t*>(kItemDb + table::m_numRecords);
            const uint8_t* records = *reinterpret_cast<const uint8_t* const*>(kItemDb + table::m_records);
            if (!records || count <= 0)
                return false;
            for (int32_t i = 0; i < count; ++i)
            {
                const uint8_t* row = records + off::ItemRec::fields::kSize * static_cast<size_t>(i);
                if (const uint32_t id = rec::U32(row, off::ItemRec::fields::m_id))
                    each(id, row);
            }
            return true;
        }

        uint32_t DisplayOfItem(uint32_t item)
        {
            const auto it = g_displayOfItem.find(item);
            if (it != g_displayOfItem.end())
                return it->second;
            const uint32_t display = Ready() ? Tables().DisplayOfItem(item) : 0;
            return g_displayOfItem[item] = display;
        }

        /// Whether an item of Item.dbc names a display (its rows' m_displayInfoID), the set made once.
        bool NamedByItem(uint32_t display3)
        {
            std::lock_guard<std::recursive_mutex> guard(g_lock);
            // Item.dbc's file rows alone (ForEachFileRow): an item an extension adds to the index (a generated
            // item, an item of the cache) names no display here, whenever the set is made.
            if (!g_namedBuilt)
                g_namedBuilt = ForEachFileRow(
                    [](uint32_t, const uint8_t* row) { g_namedDisplays.insert(rec::U32(row, off::ItemRec::fields::m_displayInfoID)); });
            return g_namedDisplays.count(display3) != 0;
        }
    }

    namespace detail
    {
        /// One line per key and kind, at most 256 of a kind (a kind's lines never silence another's).
        void Tell(bool warn, const char* kind, uint64_t key, const std::string& line)
        {
            static std::mutex lock;
            static std::set<std::pair<std::string, uint64_t>> told;
            static std::map<std::string, uint32_t> perKind;
            std::lock_guard<std::mutex> guard(lock);
            uint32_t& count = perKind[kind];
            if (count >= 256 || !told.insert({kind, key}).second)
                return;
            ++count;
            if (warn)
                wxl::Log::Warn("items: {}", line.c_str());
            else
                wxl::Log::Info("items: {}", line.c_str());
        }

        /// Whether a table of the client's (WowClientDB: m_maxID, m_minID, m_recordsById; the same reads inline in
        /// ReplaceParticleColor 0x004EA9E0 and GetItemEnchantmentVisualID 0x00759050) has a row of an id.
        bool InClientTable(uintptr_t db, uint32_t id)
        {
            namespace table = off::WowClientDB_T::fields;
            const auto* p = reinterpret_cast<const uint8_t*>(db);
            const int32_t maxId = *reinterpret_cast<const int32_t*>(p + table::m_maxID);
            const int32_t minId = *reinterpret_cast<const int32_t*>(p + table::m_minID);
            const auto* const* byId = *reinterpret_cast<const void* const* const*>(p + table::m_recordsById);
            if (!id || !byId || static_cast<int32_t>(id) < minId || static_cast<int32_t>(id) > maxId)
                return false;
            return byId[static_cast<int32_t>(id) - minId] != nullptr;
        }

        /// The client's 3.3.5 row of a display (the hook's next link: never a tag).
        bool Row3(int32_t display, uint8_t* out) { return display > 0 && g_getRecord.Original() && g_getRecord(kItemDisplayInfoDb, nullptr, display, out); }

        /// The tag of an item worn with a 3.3.5 display (0: none), made the first time; 0 when the item has no retail
        /// appearance (no ItemModifiedAppearance of modifier 0, or its ItemDisplayInfo row absent): logged once.
        uint32_t Tag(uint32_t item, uint32_t display3)
        {
            if (!item)
                return 0;
            std::lock_guard<std::recursive_mutex> guard(g_lock);
            if (const auto it = g_tagOf.find({item, display3}); it != g_tagOf.end())
                return it->second;
            Entry e;
            e.item = item, e.display3 = display3;
            const uint32_t display = DisplayOfItem(item);
            if (!display || !Tables().Display(display, e.display))
            {
                g_tagOf[{item, display3}] = 0;
                if (Ready())
                    Tell(false, "no-retail", item,
                         "item " + std::to_string(item) + " (display " + std::to_string(display3) + "): " +
                             (display ? "ItemDisplayInfo " + std::to_string(display) + " not in the deployed table"
                                      : std::string("no ItemModifiedAppearance in the deployed tables")) +
                             ": its 3.3.5 appearance");
                return 0;
            }
            e.sections = TextureSections(Tables(), display);
            const uint32_t tag = kTagBase + static_cast<uint32_t>(g_entries.size());
            g_markers.push_back("wxl-retail-item-" + std::to_string(tag));
            e.marker = g_markers.back().c_str();
            // Its effects: its retail row's ItemVisual and ParticleColorID where the client's tables hold
            // them, over the 3.3.5 row's own (character/items/RetailDisplayRule.hpp, MergeEffects).
            SetEffects(e, display);
            g_entries.push_back(e);
            g_tagOf[{item, display3}] = tag;
            Tell(false, "tag", tag,
                 "item " + std::to_string(item) + " (display " + std::to_string(display3) + ") drawn with retail ItemDisplayInfo " +
                     std::to_string(display) + " (body sections " + std::to_string(e.sections) + " as a mask, models " +
                     std::to_string(e.display.modelRes[0]) + "/" + std::to_string(e.display.modelRes[1]) + " of ModelType " +
                     std::to_string(e.display.modelType[0]) + "/" + std::to_string(e.display.modelType[1]) + "), display id " + std::to_string(tag));
            // A collection (ModelType 1) and a 3D cloak (ModelType 4) are drawn on a retail body in the cloak slot
            // (character/items/ItemCollections.hpp).
            for (uint32_t m = 0; m < 2; ++m)
                if (e.display.modelRes[m] && e.display.modelType[m] == 4)
                    Tell(false, "bones-model", (uint64_t{item} << 1) | m,
                         "item " + std::to_string(item) + ": model " + std::to_string(m) + " (resource " + std::to_string(e.display.modelRes[m]) +
                             ") is ModelType 4, a 3D cloak: drawn in the cloak slot on a retail body (its line \"3D cloak\")");
            return tag;
        }

        bool EntryOf(uint32_t tag, Entry& out)
        {
            if (tag < kTagBase)
                return false;
            std::lock_guard<std::recursive_mutex> guard(g_lock);
            const uint32_t i = tag - kTagBase;
            if (i >= g_entries.size())
                return false;
            out = g_entries[i];
            return true;
        }

        /// The tag of a display known alone (an item the client's Item.dbc lacks: its ItemID has no retail appearance)
        /// drawn with the retail ItemDisplayInfo of that id (0 otherwise; character/items/RetailDisplayRule.hpp):
        ///  - the client's ItemDisplayInfo.dbc has no row of it: a retail item the server knows and the client does not
        ///    (the imported items: item_template's display is the retail one, e.g. item 124319 sent with 141212, which
        ///    the deployed ItemDisplayInfo.dbc, ids up to 800010, had no row of; from a script over patch-D's
        ///    ItemDisplayInfo.dbc and Item.dbc). On the glue screens, which give the display alone, it named nothing:
        ///    the item was not drawn at all;
        ///  - its row draws nothing and no item of Item.dbc names it (RetailItemsIconOnlyRows): the added rows at the
        ///    retail ids of the generated items' appearances (entry 1 000 000 and up), the icon alone, the drawing left
        ///    to the retail files. The tag's row is that row (its icon kept), as an item's is its 3.3.5 one.
        /// A row that draws is never taken over, unless RetailItemsPreferRetail: then it is when the retail row of its
        /// id draws (a model or a body texture) and RetailItemsPreferRetailKeep does not name it; its icon stays the
        /// row's as well. No ItemID: the entry's item is 0.
        uint32_t TagOfRetailDisplay(uint32_t display3)
        {
            if (!display3 || display3 >= kTagBase || !Ready())
                return 0;
            std::lock_guard<std::recursive_mutex> guard(g_lock);
            if (const auto it = g_tagOf.find({0u, display3}); it != g_tagOf.end())
                return it->second;
            uint8_t row3[rec::kSize];
            Entry e;
            e.display3 = display3;
            const bool retail = Tables().Display(display3, e.display);
            const bool have3 = Row3(static_cast<int32_t>(display3), row3);
            // RetailItemsPreferRetail, read only for a 3.3.5 row that draws (off: nothing more is looked up).
            retail_display::Prefer prefer;
            if (g_config.preferRetail && have3 && retail && !retail_display::DrawsNothing(row3))
            {
                e.sections = TextureSections(Tables(), display3);
                prefer.on = true;
                prefer.retailDraws = e.display.modelRes[0] || e.display.modelRes[1] || e.sections;
                prefer.kept = std::binary_search(g_config.preferRetailKeep.begin(), g_config.preferRetailKeep.end(), display3);
            }
            const retail_display::Verdict verdict =
                retail_display::Judge(have3 ? row3 : nullptr, have3 && retail && NamedByItem(display3), retail, g_config.iconOnlyRows, prefer);
            if (!retail_display::Retail(verdict))
            {
                g_tagOf[{0u, display3}] = 0;
                // A row that draws nothing, left: told (the others are every display the client draws itself).
                if (verdict == retail_display::Verdict::NamedByItem || verdict == retail_display::Verdict::IconOnlyOff)
                    Tell(false, "display-kept", display3,
                         "display " + std::to_string(display3) + ": " + retail_display::Name(verdict) +
                             ", the retail ItemDisplayInfo of that id left: the client's (RetailItemsIconOnlyRows)");
                // A row that draws, the retail one of its id left by RetailItemsPreferRetail: told too.
                else if (verdict == retail_display::Verdict::Kept || verdict == retail_display::Verdict::RetailEmpty)
                    Tell(false, "prefer-kept", display3,
                         "display " + std::to_string(display3) + ": " + retail_display::Name(verdict) +
                             ": the client's row (RetailItemsPreferRetail)");
                return 0;
            }
            if (!prefer.on)
                e.sections = TextureSections(Tables(), display3);
            const uint32_t tag = kTagBase + static_cast<uint32_t>(g_entries.size());
            g_markers.push_back("wxl-retail-item-" + std::to_string(tag));
            e.marker = g_markers.back().c_str();
            // Its effects: the retail row's ItemVisual and ParticleColorID, each the client's table holds.
            SetEffects(e, display3);
            g_entries.push_back(e);
            g_tagOf[{0u, display3}] = tag;
            Tell(false, "tag-display", tag,
                 "display " + std::to_string(display3) + " (" + retail_display::Name(verdict) +
                     ") drawn with the retail ItemDisplayInfo of that id (body sections " + std::to_string(e.sections) + " as a mask, models " +
                     std::to_string(e.display.modelRes[0]) + "/" + std::to_string(e.display.modelRes[1]) + " of ModelType " +
                     std::to_string(e.display.modelType[0]) + "/" + std::to_string(e.display.modelType[1]) + "), display id " + std::to_string(tag) +
                     (verdict == retail_display::Verdict::IconOnly ? ", its icon the row's (RetailItemsIconOnlyRows)"
                      : verdict == retail_display::Verdict::Preferred ? ", over the client's drawing, its icon the row's (RetailItemsPreferRetail)"
                                                                       : ""));
            return tag;
        }

        /// The tag of a 3.3.5 display when all its items of Item.dbc with a retail appearance have the same one
        /// (99.6 % of the displays of the 3.3.5 items with one: 64 of 17 309 are shared by items of different retail
        /// appearances, from a script over Item.dbc 3.3.5 and the 12.1.7 tables); 0 otherwise (logged once).
        uint32_t TagByDisplay(uint32_t display3)
        {
            if (!g_config.byDisplay || !display3 || display3 >= kTagBase || !Ready())
                return 0;
            std::lock_guard<std::recursive_mutex> guard(g_lock);
            if (!g_byDisplayBuilt)
            {
                g_byDisplayBuilt = true;
                std::unordered_map<uint32_t, uint32_t> displayOfDisplay; // 3.3.5 display -> its retail display
                // Item.dbc's file rows alone (ForEachFileRow); a display's item is its smallest id, as the
                // walk of the index by id gave it (the deployed Item.dbc: 46 107 rows sorted by id, none twice).
                ForEachFileRow([&](uint32_t id, const uint8_t* row) {
                    const uint32_t d3 = rec::U32(row, off::ItemRec::fields::m_displayInfoID);
                    const uint32_t retail = d3 ? Tables().DisplayOfItem(id) : 0;
                    if (!retail)
                        return;
                    const auto [it, made] = g_itemOfDisplay.insert({d3, {id, false}});
                    const auto [rt, rmade] = displayOfDisplay.insert({d3, retail});
                    if (!made && id < it->second.first)
                        it->second.first = id;
                    if (!made && rt->second != retail)
                        it->second.second = true;
                });
                size_t ambiguous = 0;
                for (const auto& [d, v] : g_itemOfDisplay)
                    ambiguous += v.second;
                wxl::Log::Info("items: {} 3.3.5 displays named by their items of a retail appearance, {} of them by items of different "
                               "ones (kept 3.3.5) (RetailItemsByDisplay)", g_itemOfDisplay.size(), ambiguous);
            }
            const auto it = g_itemOfDisplay.find(display3);
            if (it == g_itemOfDisplay.end())
                return TagOfRetailDisplay(display3);
            if (it->second.second)
            {
                // RetailItemsPreferRetail: the retail row of its id, as for a display no item names (TagOfRetailDisplay
                // decides, the keep list with it).
                if (g_config.preferRetail)
                    if (const uint32_t tag = TagOfRetailDisplay(display3))
                        return tag;
                Tell(false, "ambiguous", display3, "display " + std::to_string(display3) +
                                                       ": its items have different retail appearances, no ItemID here: its 3.3.5 appearance");
                return 0;
            }
            const uint32_t tag = Tag(it->second.first, display3);
            // RetailItemsPreferRetail: its item of no retail appearance in the deployed tables, the retail row of its id.
            return tag || !g_config.preferRetail ? tag : TagOfRetailDisplay(display3);
        }
    }
}
