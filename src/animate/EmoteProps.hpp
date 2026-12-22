// SPDX-License-Identifier: GPL-3.0-or-later
// The props of a unit's emote: the SpellVisualKit a retail Emotes row names, played on the unit and held.
//
// Retail gives an emote its prop by the row's SpellVisualKitID (Emotes.db2 12.1.7: 483 STATE_READ -> kit 29521, the
// scroll item/objectcomponents/scroll/player_scroll_animated.m2 on attachment 22; 887 STATE_WAHAMMERLOOP -> 87008, the
// Kul Tiras hammer on 22 and nail on 21). The client 3.3.5's EmotesRec has no such field: the state plays its animation
// alone. Here, once a few frames, every unit in view is read: a state (UNIT_NPC_EMOTESTATE, CGUnitData +0x134) whose
// emote has a kit, on a living unit out of combat with its model loaded, gets that kit played as an aura's state kit
// (CGObject_C::PlaySpellVisualKit 0x00745230, kit type 2), with its animation set aside (KitRowFor: an aura's state
// kit's animation overrides the state's, CGUnit_C::ApplyAttachmentAnimOverride 0x0071E400) unless the emote's own
// Emotes row names the kit and its SpellVisualAnim gives a loop the model has (KitLoop), under a spell id of its own
// that no Spell.dbc row holds (kSpellBase + emote), and taken off by that id (CGObject_C::ClearSpellEffect 0x00743B40,
// as CGUnit_C::RemoveAuraEffect 0x0071E930 takes an aura's off) when the state changes or ends, the unit dies or
// fights. A unit that leaves the view takes its effects with it (the client releases an object's effect list with it).
// A one-shot emote's kit (SMSG_EMOTE, CGUnit_C::PlayEmoteAnimation) lasts while the unit's torso plays the emote's
// animation.
//
// The kit rows are wxl-db2's (Db2Settings::RetailLoneKits: the kits of the export no visual reaches), the emote -> kit
// table read from Emotes.db2 through wxl.db2. An emote without a kit (retail gives its prop by an aura) takes the one
// the role table names (kRoleKits, EmotePropsFill), emote by emote; never another emote's by a shared animation.

#pragma once

#include <cstddef>
#include <cstdint>

struct ModernM2AnimateSettings;

namespace wxl_modern_m2::animate::props
{
    /// The spell id a unit's emote prop is played under: kSpellBase + the emote id (no Spell.dbc row is that high).
    /// GUESSED: any range no spell uses would do.
    inline constexpr uint32_t kSpellBase = 0x7E000000u;

    /// The client's SpellVisualKitRec (0x98 bytes; wxl-db2 tables/SpellVisualRecords.hpp): +0x04 m_startAnimID,
    /// +0x08 m_animID.
    inline constexpr size_t kKitRecSize = 0x98, kKitStartAnim = 0x04, kKitAnim = 0x08;

    /// The loop animation a prop kit is played with, -1 for none (the emote's own animation then plays). Only a kit the
    /// emote's own retail Emotes row names (`own`) plays its animation, as retail plays it: its SpellVisualAnim's
    /// LoopAnimID (retail's id, past 505 kept by RetailAnimIds), with EmotePropsKitAnims, when the unit's model has that
    /// sequence (else the client would fall back to Stand). A role table's kit never: it is chosen for its model, its
    /// animation is the spell's it comes from (16419's AnimKit 823 sits a drinking unit on a high chair, 46964's AnimKit
    /// 6635 makes a fishing one jump). An AnimKit (retail's segments) is not played: the client has none, and its first
    /// segment is often a start (AnimKit 3179 of the reading kit: 518, then 520 the emote's own).
    constexpr int32_t KitLoop(bool own, bool kitAnims, int32_t loop, bool modelHas)
    {
        return own && kitAnims && loop >= 0 && modelHas ? loop : -1;
    }

    /// One row of the role table (EmotePropsFill): the prop kit an emote takes when its own Emotes row shows none.
    struct RoleKit
    {
        uint32_t emote;
        uint32_t kit;
        const char* prop; ///< what it shows, for the log
        const char* from; ///< the retail spell or emote the kit is taken from (SpellXSpellVisual -> SpellVisualEvent)
    };

    /// The role table, emote by emote: the object each role holds in retail, a retail kit that attaches it, for the
    /// state emotes of working and idle units. No animation is shared to pick a kit: the generic animations (63
    /// handling, 136 work, 61 eating) serve emotes of very different props (873 skinning with a knife, 1050 herbalism
    /// with a scythe). The kits and their models are proven (spellvisualkit*.db2 12.1.7); which kit stands for a role
    /// is chosen (GUESSED), sourced by the spell named. An emote absent here and without a kit of its own gets nothing.
    inline constexpr RoleKit kRoleKits[] = {
        // Reading a scroll (STATE_USESTANDING, standing or sitting): retail's reading kit of 483 STATE_READ.
        {69, 29521, "a scroll (player_scroll_animated, attachment 22)", "emote 483 STATE_READ"},
        // Hammering at a forge and working (STATE_WORK: one emote for both).
        {173, 37129, "a hammer (humanhammer01, attachment 1)", "spell 148670 Hammer Hold Aura"},
        // Mining with a pick.
        {233, 97615, "a mining pick (miningpick_spellobject, attachment 1)", "spell 269870 Cosmetic - Vulpera Mining"},
        // Chopping wood (234): none. Kit 245827's lumber axe is a world doodad (6hu_lumbermill_lumberaxe01: centred on
        // its origin, its handle along Z, where a held tool's runs along X from the grip: humanhammer01,
        // axe_1h_herbalism_b_01), no retail spell plays it, and a unit the server gives an axe would hold two (one
        // through the arm).
        // Drinking from a mug (sitting and drinking, the drunk states, the one-shot sips 765 and 742).
        {418, 16419, "a foaming mug (mugfoam01, attachment 22)", "spell 82951 AoBB: Drunken Singing Worgen Pirate"},
        {751, 16419, "a foaming mug (mugfoam01, attachment 22)", "spell 82951 AoBB: Drunken Singing Worgen Pirate"},
        {765, 16419, "a foaming mug (mugfoam01, attachment 22)", "spell 82951 AoBB: Drunken Singing Worgen Pirate"},
        {742, 16419, "a foaming mug (mugfoam01, attachment 22)", "spell 82951 AoBB: Drunken Singing Worgen Pirate"},
        // Fishing (STATE_FISHING).
        {379, 46964, "a fishing rod (tradeskill_fishing_01, attachment 1)", "spell 166856 Grabbing the Fishing Rod"},
        // Scrubbing the floor: the 8.0 series of the Boralus animations.
        {722, 84023, "a scrubbing brush and bubbles (8hu_kultiras_scrubbingbrushmedium01, attachments 22 and 1)",
         "spell 244868 Scrubbing Floor (w/ brush + bubbles)"},
        // Serving a tray of drinks.
        {1058, 100915, "a tray of cups (plattergoldornate01, be_cup01, goblincup_01, attachment 22)", "spell 275437 Carry Drink Tray"},
        // Offering a scroll held out: retail's kit made for the offer loop, its animation
        // 1784 STATE_OFFER_LOOP's own, the scroll on attachment 22 as retail holds it out. Not 17867 (Holding Loot): a
        // tauren sack doodad standing on its base (Z 0 to 1.2), on the weapon grip 1 with no rotation, no animation.
        {1071, 216802, "a deed scroll (10dg_dragon_scroll01, attachment 22)",
         "spell 468171 Hand Over Gallagio Deed (its kit's animation 1784, the offer loop)"},
        // Digging with a shovel: retail's own 1024 kit shows an item in hand (procedure 17), which the client
        // cannot; the one kit of STATE_SHOVEL's animation 1772 that attaches a shovel.
        {1024, 195879, "a shovel (11ea_earthen_shovel01, attachment 1)", "spell 439144 Earthen - Shovel"},
        {1083, 195879, "a shovel (11ea_earthen_shovel01, attachment 1)", "spell 439144 Earthen - Shovel"},
        // Hammering a nail into boards: 887's own kit, the same emote with its sound.
        {728, 87008, "a hammer and a nail (8hu_kultiras_hammermedium01, nailmedium01, attachments 22 and 21)",
         "emote 887 STATE_WAHAMMERLOOP"},
        // Carrying a crate, a barrel or a sack, pushing a wheelbarrow (the Boralus carrying animations): retail's
        // "8.0 ... New Anim" spells (state kits).
        {900, 84024, "a crate (8hu_kultiras_crate01, attachment 22, scale 0.5)", "spell 244874 8.0 Carry Crate New Anim"},
        {908, 84020, "a barrel (8hu_kultiras_barrel01, attachment 22, scale 0.6)", "spell 244863 8.0 Carry Barrel New Anim"},
        {909, 84020, "a barrel (8hu_kultiras_barrel01, attachment 22, scale 0.6)", "spell 244863 8.0 Carry Barrel New Anim"},
        {731, 84021, "a sack on the shoulder (8hu_kultiras_shouldersackmedium01, attachment 22)", "spell 244867 8.0 Carry Sack New Anim"},
        {981, 84869, "a wheelbarrow (8hu_kultiras_wheelbarrowmedium01, attachment 22)", "spell 246441 8.0 Wheelbarrow New Anim"},
    };

    /// The hand an attachment holds in (1 HandRight and 22 SpellRightHand: the main hand, slot 0 of
    /// UNIT_VIRTUAL_ITEM_SLOT_ID; 2 HandLeft and 21 SpellLeftHand: the off hand, slot 1), -1 for any other.
    constexpr int32_t HandSlot(int32_t attachment)
    {
        return attachment == 1 || attachment == 22 ? 0 : attachment == 2 || attachment == 21 ? 1 : -1;
    }

    /// The role table's row of an emote, or null.
    constexpr const RoleKit* RoleKitOf(uint32_t emote)
    {
        for (const RoleKit& r : kRoleKits)
            if (r.emote == emote)
                return &r;
        return nullptr;
    }

    /// Why a unit's prop is taken off (the summary's counts).
    enum class Off : uint8_t
    {
        Changed, ///< the state became another emote's
        Ended,   ///< the state went back to none
        Dead,
        Combat,
        Gone,    ///< the unit left the view (its effects released with it)
        Setting, ///< EmoteProps turned off
        Count
    };

    /// What a unit should hold, from what is read of it: the kit of its state, or 0.
    constexpr uint32_t Wanted(uint32_t state, uint32_t stateKit, bool alive, bool inCombat, bool modelReady)
    {
        if (!state || !stateKit || !alive || inCombat || !modelReady)
            return 0;
        return stateKit;
    }

    /// Why a held prop goes (state, then life, then combat), Off::Count when it stays.
    constexpr Off Reason(uint32_t heldEmote, uint32_t state, bool alive, bool inCombat)
    {
        if (!alive)
            return Off::Dead;
        if (inCombat)
            return Off::Combat;
        if (!state)
            return Off::Ended;
        if (state != heldEmote)
            return Off::Changed;
        return Off::Count;
    }

    /// EmoteProps, EmotePropsFill, EmotePropsKitAnims and EmotePropsFreeHands, followed live; logs a change (every prop
    /// is taken off and posed again by the next scan).
    void Configure(const ModernM2AnimateSettings& settings);

    /// The world entered / left: the scan runs only in a world (the object manager is read unchecked).
    void WorldEntered();
    void WorldLeft();

    /// Once a frame (main thread): the scan every kScanMs, the one-shots every frame, the summary each minute.
    void Frame();

    /// A one-shot emote the client plays now on `unit` (its animation `anim`): its kit, held while that animation plays.
    void OneShot(void* unit, uint32_t emote, int32_t anim);

    /// The summary at once (world leave).
    void Summary(const char* when);
}
