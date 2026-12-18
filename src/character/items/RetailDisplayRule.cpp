// SPDX-License-Identifier: GPL-3.0-or-later
// Whether a display known alone is drawn with the retail ItemDisplayInfo of its id (character/items/RetailDisplayRule.hpp).

#include "character/items/RetailDisplayRule.hpp"

#include "wxl/offsets/ItemDisplayInfoRec.hpp"

#include <algorithm>
#include <cstring>

// The client's record holds 32-bit pointers (Wow.exe is x86): read as this module is built.
static_assert(sizeof(const char*) == 4, "ItemDisplayInfoRec is read with 32-bit string pointers");

namespace wxl_modern_m2::character::items::retail_display
{
    using namespace ::wxl::offsets::ItemDisplayInfoRec::fields;

    namespace
    {
        bool Empty(const uint8_t* record, uint32_t at)
        {
            const char* s;
            std::memcpy(&s, record + at, sizeof s);
            return !s || !*s;
        }
    }

    bool DrawsNothing(const uint8_t* record)
    {
        for (uint32_t m = 0; m < 2; ++m)
            if (!Empty(record, m_modelName_0 + 4 * m) || !Empty(record, m_modelTexture_0 + 4 * m))
                return false;
        for (uint32_t s = 0; s < 8; ++s)
            if (!Empty(record, m_texture + 4 * s))
                return false;
        return true;
    }

    Verdict Judge(const uint8_t* record, bool namedByItem, bool retail, bool iconOnlyRows, const Prefer& prefer)
    {
        if (!retail)
            return Verdict::NoRetail;
        if (!record)
            return Verdict::Absent;
        if (!DrawsNothing(record))
        {
            if (!prefer.on)
                return Verdict::Drawn;
            if (!prefer.retailDraws)
                return Verdict::RetailEmpty;
            return prefer.kept ? Verdict::Kept : Verdict::Preferred;
        }
        if (namedByItem)
            return Verdict::NamedByItem;
        return iconOnlyRows ? Verdict::IconOnly : Verdict::IconOnlyOff;
    }

    const char* Name(Verdict v)
    {
        switch (v)
        {
            case Verdict::NoRetail: return "no retail row";
            case Verdict::Absent: return "no row of ItemDisplayInfo.dbc";
            case Verdict::IconOnly: return "a row of ItemDisplayInfo.dbc that draws nothing, named by no item of Item.dbc";
            case Verdict::Drawn: return "a row of ItemDisplayInfo.dbc that draws";
            case Verdict::NamedByItem: return "a row of ItemDisplayInfo.dbc that draws nothing, named by an item of Item.dbc";
            case Verdict::IconOnlyOff: return "a row of ItemDisplayInfo.dbc that draws nothing (RetailItemsIconOnlyRows off)";
            case Verdict::Preferred: return "a row of ItemDisplayInfo.dbc that draws, the retail row drawing too (RetailItemsPreferRetail)";
            case Verdict::Kept: return "a row of ItemDisplayInfo.dbc that draws, its id in RetailItemsPreferRetailKeep";
            case Verdict::RetailEmpty: return "a row of ItemDisplayInfo.dbc that draws, the retail row drawing nothing (RetailItemsPreferRetail)";
        }
        return "?";
    }

    std::vector<uint32_t> ParseIds(const char* text)
    {
        std::vector<uint32_t> ids;
        uint64_t value = 0;
        bool inNumber = false;
        const auto flush = [&] {
            if (inNumber && value && value <= 0xFFFFFFFFull)
                ids.push_back(static_cast<uint32_t>(value));
            value = 0, inNumber = false;
        };
        for (const char* p = text ? text : ""; ; ++p)
        {
            if (*p >= '0' && *p <= '9')
            {
                value = value > 0xFFFFFFFFull ? value : value * 10 + static_cast<uint32_t>(*p - '0');
                inNumber = true;
                continue;
            }
            flush();
            if (!*p)
                break;
        }
        std::sort(ids.begin(), ids.end());
        ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
        return ids;
    }

    Effects EffectsOf(uint32_t visual, uint32_t particleColor, bool visualKnown, bool colorKnown)
    {
        Effects e;
        e.visual = visual && visualKnown ? visual : 0;
        e.particleColor = particleColor && colorKnown ? particleColor : 0;
        e.visualDropped = visual && !visualKnown;
        e.colorDropped = particleColor && !colorKnown;
        return e;
    }

    Effects MergeEffects(const Effects& retail, uint32_t rowVisual, uint32_t rowColor)
    {
        Effects e = retail;
        if (!e.visual)
            e.visual = rowVisual;
        if (!e.particleColor)
            e.particleColor = rowColor;
        return e;
    }

    void WriteEffects(uint8_t* record, const Effects& effects)
    {
        std::memcpy(record + m_itemVisual, &effects.visual, sizeof effects.visual);
        std::memcpy(record + m_particleColorID, &effects.particleColor, sizeof effects.particleColor);
    }
}
