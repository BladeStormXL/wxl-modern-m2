// SPDX-License-Identifier: GPL-3.0-or-later
// Whether a display known alone takes the retail ItemDisplayInfo of its id, without the client
// (character/items/RetailDisplayRule.hpp). The rows are the deployed ItemDisplayInfo.dbc's (with the added rows, 64 794 in all),
// cut to the strings the rule reads: 220 (a robe of body textures), 453 (an axe: a model and its texture), 18397 (the
// ring 862's: an icon alone, named by Item.dbc) and 57607 (an added row at a retail id: an icon alone, named by no
// item).

#include "Check.hpp"

#include "character/items/RetailDisplayRule.hpp"

#include "wxl/offsets/ItemDisplayInfoRec.hpp"

#include <cstring>
#include <initializer_list>
#include <utility>
#include <vector>

namespace rd = wxl_modern_m2::character::items::retail_display;
namespace field = ::wxl::offsets::ItemDisplayInfoRec::fields;

namespace
{
    struct Row
    {
        uint8_t bytes[field::kSize] = {};
        Row()
        {
            // Every string the client gives is a pointer into its string block, "" for none.
            for (uint32_t at = field::m_modelName_0; at < field::m_geosetGroup; at += 4)
                Set(at, "");
            for (uint32_t s = 0; s < 8; ++s)
                Set(field::m_texture + 4 * s, "");
        }
        Row& Set(uint32_t at, const char* s)
        {
            std::memcpy(bytes + at, &s, sizeof s);
            return *this;
        }
    };

    void Rule()
    {
        // 220: body textures alone (sleeves, chest, legs).
        Row robe;
        robe.Set(field::m_texture + 0, "Generic_HuWk_01_Sleeve_AU").Set(field::m_texture + 12, "Generic_HuWk_01_Chest_TU");
        CHECK(!rd::DrawsNothing(robe.bytes));
        // 453: a model and its texture, no body texture.
        Row axe;
        axe.Set(field::m_modelName_0, "Axe_1H_Flint_A_01.mdx").Set(field::m_modelTexture_0, "Axe_1H_Flint_A_01Brown");
        CHECK(!rd::DrawsNothing(axe.bytes));
        // The second model alone, its texture alone, the last section alone: each draws.
        Row second, secondTexture, lastSection;
        second.Set(field::m_modelName_1, "Shoulder_Plate_A_01.mdx");
        secondTexture.Set(field::m_modelTexture_1, "Shoulder_Plate_A_01");
        lastSection.Set(field::m_texture + 28, "Generic_Foot");
        CHECK(!rd::DrawsNothing(second.bytes) && !rd::DrawsNothing(secondTexture.bytes) && !rd::DrawsNothing(lastSection.bytes));
        // 18397 and 57607: an icon alone (the icon, geoset groups, flags and visual are no drawing of their own).
        Row icon;
        icon.Set(field::m_inventoryIcon_0, "inv_chest_leather_07");
        CHECK(rd::DrawsNothing(icon.bytes));
        // Null strings (a row made of zeros) draw nothing either.
        uint8_t zeros[field::kSize] = {};
        CHECK(rd::DrawsNothing(zeros));

        // The verdicts.
        using V = rd::Verdict;
        // No retail row of that id: the client's, whatever the 3.3.5 row.
        const uint8_t* const anyRow[] = {nullptr, robe.bytes, icon.bytes};
        for (const uint8_t* r : anyRow)
            CHECK(rd::Judge(r, false, false, true) == V::NoRetail);
        // No 3.3.5 row (the imported items): the retail one, the setting or not.
        CHECK(rd::Judge(nullptr, false, true, true) == V::Absent && rd::Retail(V::Absent));
        CHECK(rd::Judge(nullptr, false, true, false) == V::Absent);
        // A 3.3.5 row that draws: never taken over, named or not, the setting or not.
        for (bool named : {false, true})
            for (bool on : {false, true})
            {
                CHECK(rd::Judge(robe.bytes, named, true, on) == V::Drawn);
                CHECK(rd::Judge(axe.bytes, named, true, on) == V::Drawn);
            }
        CHECK(!rd::Retail(V::Drawn));
        // An added row (57607): the retail one; off, its own.
        CHECK(rd::Judge(icon.bytes, false, true, true) == V::IconOnly && rd::Retail(V::IconOnly));
        CHECK(rd::Judge(icon.bytes, false, true, false) == V::IconOnlyOff && !rd::Retail(V::IconOnlyOff));
        // A ring's row (18397, named by item 862): its own, should a later export add that id.
        CHECK(rd::Judge(icon.bytes, true, true, true) == V::NamedByItem && !rd::Retail(V::NamedByItem));
        CHECK(!rd::Retail(V::NoRetail));
        for (V v : {V::NoRetail, V::Absent, V::IconOnly, V::Drawn, V::NamedByItem, V::IconOnlyOff, V::Preferred, V::Kept, V::RetailEmpty})
            CHECK(std::strcmp(rd::Name(v), "?") != 0);
    }

    // RetailItemsPreferRetail. The rows: 65267 (Makogg's shoulders: lshoulder_plate_pvpwarrior_b_04.mdx, the retail
    // row of that id ModelResourcesID 952), 17700 (Mail_C_04Black_Pant_LU, the retail row's sections 5 and 6), 3153
    // (cloth_r_02_glove_al, the retail row another texture: in the keep list), 242 (generic_dwma_01_boot_fo, the
    // retail row of nothing: an icon).
    void Prefer()
    {
        using V = rd::Verdict;
        Row shoulders, pants, gloves, boots, icon;
        shoulders.Set(field::m_modelName_0, "lshoulder_plate_pvpwarrior_b_04.mdx").Set(field::m_modelName_1, "rshoulder_plate_pvpwarrior_b_04.mdx");
        pants.Set(field::m_texture + 20, "Mail_C_04Black_Pant_LU").Set(field::m_texture + 24, "Mail_C_04Black_Pant_LL");
        gloves.Set(field::m_texture + 4, "cloth_r_02_glove_al");
        boots.Set(field::m_texture + 28, "generic_dwma_01_boot_fo");
        icon.Set(field::m_inventoryIcon_0, "inv_chest_leather_07");
        const rd::Prefer off, on{true, true, false}, kept{true, true, true}, empty{true, false, false}, emptyKept{true, false, true};

        // Off (the default, as before the setting): a row that draws keeps its own, whatever the retail row.
        for (const Row* r : {&shoulders, &pants, &gloves, &boots})
            for (bool named : {false, true})
            {
                CHECK(rd::Judge(r->bytes, named, true, true) == V::Drawn);
                CHECK(rd::Judge(r->bytes, named, true, true, off) == V::Drawn);
                CHECK(rd::Judge(r->bytes, named, true, false, off) == V::Drawn);
            }
        // On: the retail row when it draws, named by an item or not, RetailItemsIconOnlyRows or not.
        for (bool named : {false, true})
            for (bool iconRows : {false, true})
            {
                CHECK(rd::Judge(shoulders.bytes, named, true, iconRows, on) == V::Preferred);
                CHECK(rd::Judge(pants.bytes, named, true, iconRows, on) == V::Preferred);
            }
        CHECK(rd::Retail(V::Preferred));
        // The keep list: its own.
        CHECK(rd::Judge(gloves.bytes, false, true, true, kept) == V::Kept && !rd::Retail(V::Kept));
        // A retail row that draws nothing (242's, an icon or geosets alone): its own, kept or not.
        CHECK(rd::Judge(boots.bytes, false, true, true, empty) == V::RetailEmpty && !rd::Retail(V::RetailEmpty));
        CHECK(rd::Judge(boots.bytes, false, true, true, emptyKept) == V::RetailEmpty);
        // No retail row of that id: the client's, the setting or not.
        CHECK(rd::Judge(shoulders.bytes, false, false, true, on) == V::NoRetail);
        // The other verdicts do not move with it: no 3.3.5 row, a row of nothing (the icon rows), named or not, off or not.
        for (const rd::Prefer* p : {&off, &on, &kept, &empty})
        {
            CHECK(rd::Judge(nullptr, false, true, true, *p) == V::Absent);
            CHECK(rd::Judge(icon.bytes, false, true, true, *p) == V::IconOnly);
            CHECK(rd::Judge(icon.bytes, false, true, false, *p) == V::IconOnlyOff);
            CHECK(rd::Judge(icon.bytes, true, true, true, *p) == V::NamedByItem);
        }
    }

    // RetailItemsPreferRetailKeep's text.
    void Ids()
    {
        CHECK(rd::ParseIds("").empty() && rd::ParseIds(nullptr).empty() && rd::ParseIds(" , ;").empty());
        const std::vector<uint32_t> a = rd::ParseIds("53807, 242 302\t3153,242,,0");
        CHECK(a.size() == 4 && a[0] == 242 && a[1] == 302 && a[2] == 3153 && a[3] == 53807);
        // A number past 32 bits is left out, the next one read.
        const std::vector<uint32_t> b = rd::ParseIds("99999999999 4294967295 7");
        CHECK(b.size() == 2 && b[0] == 7 && b[1] == 4294967295u);
    }

    uint32_t At(const uint8_t* r, uint32_t at)
    {
        uint32_t v;
        std::memcpy(&v, r + at, sizeof v);
        return v;
    }

    // The retail row's ItemVisual and ParticleColorID. The rows are the deployed ones (the 3.3.5
    // ItemDisplayInfo.dbc against the retail itemdisplayinfo.db2, compared by a script): 683827 (item 68163: retail
    // ItemVisual 130, the 3.3.5 row's 0), 125327 (item 103827: retail ParticleColorID 1143, the 3.3.5 row's 0; the
    // stock ParticleColor has no 1143), 695118 (116116: ItemVisual 25 in both).
    void Effects()
    {
        // The offsets the client reads (ItemDisplayInfoRec; AddLink's `mov eax, [eax+60h]` at 0x004EAB32).
        CHECK(field::m_itemVisual == 0x5C && field::m_particleColorID == 0x60 && field::m_particleColorID + 4 <= field::kSize);

        // 683827: ItemVisual 130 in the client's ItemVisuals (stock), no colour.
        rd::Effects e = rd::EffectsOf(130, 0, true, false);
        CHECK(e.visual == 130 && e.particleColor == 0 && !e.visualDropped && !e.colorDropped);
        // 125327 with ParticleColor retail loaded: 1143 laid.
        e = rd::EffectsOf(0, 1143, false, true);
        CHECK(e.visual == 0 && e.particleColor == 1143 && !e.visualDropped && !e.colorDropped);
        // 125327 before it: 1143 the client's table lacks, left at 0 (else every emitter green), told.
        e = rd::EffectsOf(0, 1143, false, false);
        CHECK(e.particleColor == 0 && e.colorDropped && !e.visualDropped);
        // An ItemVisual the client's table lacks (196, cut by ItemVisualMaxEmitters; 267, 453, 502 before their export).
        e = rd::EffectsOf(196, 0, false, true);
        CHECK(e.visual == 0 && e.visualDropped && !e.colorDropped);
        // Nothing: nothing dropped.
        e = rd::EffectsOf(0, 0, false, false);
        CHECK(e.visual == 0 && e.particleColor == 0 && !e.visualDropped && !e.colorDropped);

        // Written into the row: its two columns and nothing else (695118's 25 stays 25; a 3.3.5 colour the retail row
        // has not is cleared: the row no longer depends on the 3.3.5 table's columns 23 and 24).
        Row row;
        row.Set(field::m_inventoryIcon_0, "inv_sword_1h_draenorcrafted_d_01_a");
        uint8_t before[field::kSize];
        uint32_t stale = 25, staleColor = 7;
        std::memcpy(row.bytes + field::m_itemVisual, &stale, 4);
        std::memcpy(row.bytes + field::m_particleColorID, &staleColor, 4);
        std::memcpy(before, row.bytes, sizeof before);
        rd::WriteEffects(row.bytes, rd::EffectsOf(25, 0, true, true));
        CHECK(At(row.bytes, field::m_itemVisual) == 25 && At(row.bytes, field::m_particleColorID) == 0);
        CHECK(std::memcmp(row.bytes, before, field::m_itemVisual) == 0);
        CHECK(std::memcmp(row.bytes + field::m_particleColorID + 4, before + field::m_particleColorID + 4,
                          field::kSize - field::m_particleColorID - 4) == 0);
        rd::WriteEffects(row.bytes, rd::EffectsOf(130, 1143, true, true));
        CHECK(At(row.bytes, field::m_itemVisual) == 130 && At(row.bytes, field::m_particleColorID) == 1143);
    }

    // An item's tag over its 3.3.5 row, the deployed rows: 115584 (WoD helm, retail 139974: ParticleColorID
    // 1366, its icon-only row 0 and 0), 13314 (stock row ItemVisual 42, retail none), 32344 (stock row 0, retail 104).
    void ItemEffects()
    {
        // 115584: the retail colour over the row's 0.
        rd::Effects e = rd::MergeEffects(rd::EffectsOf(0, 1366, false, true), 0, 0);
        CHECK(e.visual == 0 && e.particleColor == 1366);
        // 13314: the stock glow kept where retail has none.
        e = rd::MergeEffects(rd::EffectsOf(0, 0, false, false), 42, 0);
        CHECK(e.visual == 42 && e.particleColor == 0);
        // 32344: the retail glow over the row's 0.
        e = rd::MergeEffects(rd::EffectsOf(104, 0, true, false), 0, 0);
        CHECK(e.visual == 104 && e.particleColor == 0);
        // A retail colour the client lacks: the row's own (in the client's table, as the client draws it today).
        e = rd::MergeEffects(rd::EffectsOf(0, 1366, false, false), 0, 7);
        CHECK(e.particleColor == 7 && e.colorDropped);
        // A retail value over a different stock one: the retail one.
        e = rd::MergeEffects(rd::EffectsOf(25, 1366, true, true), 32, 7);
        CHECK(e.visual == 25 && e.particleColor == 1366);
    }
}

int main()
{
    Rule();
    Prefer();
    Ids();
    Effects();
    ItemEffects();
    if (g_failures)
        std::printf("%d failure(s)\n", g_failures);
    else
        std::printf("retail display rule: ok\n");
    return g_failures ? 1 : 0;
}
