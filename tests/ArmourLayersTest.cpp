// SPDX-License-Identifier: GPL-3.0-or-later
// The armour layers of a retail skin sheet (character/sheet/ArmourLayers.hpp), client-free: a made-up component driven
// as the client drives one (UpdateItemDisplay, FreeSectionTexture, ItemsLoaded, DestroyRenderTextures), and the layers a
// sheet composed after one item changes. The owner's case: a draenei in plate takes off the gloves, puts them back,
// then takes off and puts back the chest; every worn item stays on the sheet.

#include "Check.hpp"

#include "character/sheet/ArmourLayers.hpp"

#include <cstdint>
#include <initializer_list>
#include <set>
#include <utility>
#include <vector>

namespace
{
    using namespace wxl_modern_m2::character::sheet;

    /// A texture cache entry: its display and section (never freed here, its identity is enough).
    struct Entry
    {
        uint32_t display, section;
        bool read = true;
    };

    /// CCharacterComponent's part the sheet reads: m_flags, m_dirtySections, m_section[10] (m_layerTex[7],
    /// m_layerItemDisplayId[7], m_layerMask).
    struct Component
    {
        uint32_t flags = 0, dirty = 0;
        struct Section
        {
            const Entry* tex[7] = {};
            uint32_t display[7] = {};
            uint32_t mask = 0;
        } section[10];
        std::vector<Entry> entries = std::vector<Entry>(256);
        size_t used = 0;
        bool reading = false; ///< textures asked from now on not read yet

        uint32_t Flags() const { return flags; }
        uint32_t LayerMask(uint32_t s) const { return section[s].mask; }
        const uint8_t* LayerTex(uint32_t s, uint32_t l) const { return reinterpret_cast<const uint8_t*>(section[s].tex[l]); }

        /// UpdateItemDisplay (0x004EE380) and SetDirtySections (0x004E8E20): the layer's display set, its bit cleared
        /// until ItemsLoaded reads it.
        void Equip(uint32_t s, uint32_t l, uint32_t display)
        {
            section[s].mask &= ~(1u << l);
            section[s].tex[l] = nullptr;
            section[s].display[l] = display;
            dirty |= 1u << s;
        }
        /// FreeSectionTexture (0x004EA880) and SetDirtySections.
        void Free(uint32_t s, uint32_t l)
        {
            section[s].tex[l] = nullptr;
            section[s].display[l] = 0;
            section[s].mask &= ~(1u << l);
            dirty |= 1u << s;
        }
        /// ItemsLoaded(0) (0x004ED6D0): the dirty sections' textures asked (LoadItemComponentTexture), each layer's bit
        /// set once read; false while one is not.
        bool ItemsLoaded()
        {
            bool loaded = true;
            for (uint32_t s = 0; s < 10; ++s)
            {
                if (!((dirty >> s) & 1))
                    continue;
                for (uint32_t l = 0; l < 7; ++l)
                {
                    if (section[s].display[l] && !section[s].tex[l])
                    {
                        entries[used] = {section[s].display[l], s, !reading};
                        section[s].tex[l] = &entries[used++];
                    }
                    if (!section[s].tex[l])
                        continue;
                    if (!section[s].tex[l]->read)
                    {
                        loaded = false;
                        continue;
                    }
                    section[s].mask |= 1u << l;
                }
            }
            return loaded;
        }
        /// ProcessFinishedRequest (0x004F0E80) after a sheet: the dirty sections done, DestroyRenderTextures (0x004E7650)
        /// letting go of every item layer's texture, m_layerMask kept.
        void Painted()
        {
            dirty = 0;
            flags &= ~1u;
            for (auto& sec : section)
                for (uint32_t l = 0; l < 7; ++l)
                    if (sec.display[l])
                        sec.tex[l] = nullptr;
        }
    };

    /// What a sheet composed now holds: (section, display) of each layer shown that has its texture; `missing` the
    /// layers shown without one (left off the sheet).
    std::set<std::pair<uint32_t, uint32_t>> Sheet(const Component& c, uint32_t* missing = nullptr)
    {
        std::set<std::pair<uint32_t, uint32_t>> out;
        uint32_t none = 0;
        ForEachArmourLayer(c, [&](uint32_t s, const uint8_t* tex) {
            if (tex)
                out.insert({s, reinterpret_cast<const Entry*>(tex)->display});
            else
                ++none;
        });
        if (missing)
            *missing = none;
        return out;
    }

    /// The sheet's request as the extension asks it (Ask): every body section's textures, then the layers.
    bool Ask(Component& c, std::set<std::pair<uint32_t, uint32_t>>& sheet)
    {
        if (!LoadEveryBodySection(c.dirty, [&] { return c.ItemsLoaded(); }))
            return false;
        sheet = Sheet(c);
        return true;
    }

    constexpr uint32_t kChest = 100, kGloves = 200, kLegs = 300, kBoots = 400, kBracers = 500, kBelt = 600;

    /// Every item's layers: (section, layer, display), the layers in their sections' ranges.
    const std::vector<std::vector<std::pair<uint32_t, uint32_t>>>& Layers()
    {
        static const std::vector<std::vector<std::pair<uint32_t, uint32_t>>> items = {
            /* chest */ {{0, 1}, {1, 5}, {3, 3}, {4, 3}},
            /* gloves */ {{1, 6}, {2, 0}},
            /* legs */ {{4, 1}, {5, 1}, {6, 1}},
            /* boots */ {{6, 4}, {7, 0}},
            /* bracers */ {{1, 3}},
            /* belt */ {{4, 5}},
        };
        return items;
    }
    constexpr uint32_t kDisplays[6] = {kChest, kGloves, kLegs, kBoots, kBracers, kBelt};

    void EquipItem(Component& c, size_t item)
    {
        for (const auto& [s, l] : Layers()[item])
            c.Equip(s, l, kDisplays[item]);
    }
    void RemoveItem(Component& c, size_t item)
    {
        for (const auto& [s, l] : Layers()[item])
            c.Free(s, l);
    }
    /// The layers a sheet should hold for the items worn.
    std::set<std::pair<uint32_t, uint32_t>> Expected(std::initializer_list<size_t> worn)
    {
        std::set<std::pair<uint32_t, uint32_t>> out;
        for (size_t item : worn)
            for (const auto& [s, l] : Layers()[item])
                out.insert({s, kDisplays[item]});
        return out;
    }
}

int main()
{
    // The section ranges of the client's paste (RenderPrepAU..FO): the legs' narrowed by flag 0x20, no face section.
    uint32_t first = 0, last = 0;
    LayerRange(1, 0, first, last);
    CHECK(first == 0 && last == 7);
    LayerRange(5, 0x20, first, last);
    CHECK(first == 1 && last == 2);
    LayerRange(6, 0, first, last);
    CHECK(first == 0 && last == 6);
    LayerRange(8, 0, first, last);
    CHECK(first == 0 && last == 0);

    Component c;
    c.flags = 1, c.dirty = 0xFFFFFFFFu; // a new component: everything dirty
    for (size_t i = 0; i < 6; ++i)
        EquipItem(c, i);
    std::set<std::pair<uint32_t, uint32_t>> sheet;
    CHECK(Ask(c, sheet));
    const auto all = Expected({0, 1, 2, 3, 4, 5});
    CHECK(sheet == all && all.size() == 13);
    c.Painted();

    // The client's own reload after one change (the cause): the gloves off, ItemsLoaded alone reads sections 1 and 2,
    // and every other section's layers are shown with no texture (the chest, legs and boots left off a whole sheet).
    {
        Component stock = c;
        RemoveItem(stock, 1);
        CHECK(stock.ItemsLoaded());
        uint32_t missing = 0;
        const auto left = Sheet(stock, &missing);
        CHECK(missing > 0 && left.size() < Expected({0, 2, 3, 4, 5}).size());
    }

    // The gloves off: every other item stays on the sheet, the client's dirty mask the same after.
    RemoveItem(c, 1);
    CHECK(c.dirty == 0x6u);
    CHECK(Ask(c, sheet));
    CHECK(c.dirty == 0x6u);
    CHECK(sheet == Expected({0, 2, 3, 4, 5}));
    c.Painted();

    // The gloves back: all of it.
    EquipItem(c, 1);
    CHECK(Ask(c, sheet));
    CHECK(sheet == all);
    c.Painted();

    // The chest off then back: the gloves stay.
    RemoveItem(c, 0);
    CHECK(Ask(c, sheet));
    CHECK(sheet == Expected({1, 2, 3, 4, 5}));
    c.Painted();
    EquipItem(c, 0);
    CHECK(Ask(c, sheet));
    CHECK(sheet == all);
    c.Painted();

    // Only a face section dirty (a look change): the armour still whole.
    c.dirty = 0x100u;
    CHECK(Ask(c, sheet));
    CHECK(sheet == all && c.dirty == 0x100u);
    c.Painted();

    // A texture still being read: the sheet waits (no partial sheet), the dirty mask given back; asked again once read.
    c.reading = true;
    RemoveItem(c, 3);
    CHECK(!Ask(c, sheet));
    CHECK(c.dirty == 0xC0u);
    for (auto& e : c.entries)
        e.read = true;
    CHECK(Ask(c, sheet));
    CHECK(sheet == Expected({0, 1, 2, 4, 5}));

    if (g_failures)
        std::printf("%d failure(s)\n", g_failures);
    return g_failures ? 1 : 0;
}
