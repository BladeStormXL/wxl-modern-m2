// SPDX-License-Identifier: GPL-3.0-or-later
// The settings of the animation: the ids past the client's 505 (animate/RetailAnimIds.hpp), the pool of threads of
// the AnimateMT phase (animate/AnimateThreads.hpp) and the props of a unit's emote (animate/EmoteProps.hpp).

#pragma once

#include <wxl/Annotate.hpp>

struct WXL_SETTINGS("ModernM2") ModernM2AnimateSettings
{
    /// A unit's animation past the client's 505 (retail's AnimationData ids: a guard at rest 1240, leaning 1260,
    /// scrubbing 1272...) kept when its model has the sequence, on the ground: a state emote (UNIT_NPC_EMOTESTATE) of such
    /// an animation loops on it, a one-shot emote (SMSG_EMOTE) of one plays. Off: the client's, which plays its tier's
    /// default (Stand) for a state and nothing for a one-shot. The log's "retail animation ids" lines tell each model and
    /// id the first time, and a summary each minute. Followed live.
    WXL_SETTING() bool RetailAnimationIds = true;
    /// Threads that animate the models beside the main thread (the AnimateMT phase of the native CM2Scene::Animate), in
    /// place of the client's one M2 worker (M2UseThreads on). -1 picks the physical cores less two, at most 8; 0 keeps
    /// the client's own worker. Needs Enabled. Read at start; the log's "animation pool" lines say what is in.
    WXL_SETTING(range(-1, 31), step = 1) int AnimateThreads = -1;
    /// A unit in an emote whose retail Emotes row names a SpellVisualKitID (483 STATE_READ: the scroll, 887
    /// STATE_WAHAMMERLOOP: the hammer and the nail) holds that kit's props: the kit is played on it when it enters the
    /// state (UNIT_NPC_EMOTESTATE) and taken off when the state changes or ends, when the unit dies, fights or leaves the
    /// view; a one-shot emote's (SMSG_EMOTE) for the time of its animation. The kit rows come from wxl-db2
    /// (RetailLoneKits). The log's "emote props" lines tell each (emote, kit) the first time, and a summary each minute.
    /// Needs Enabled. Off: no prop. Followed live.
    WXL_SETTING() bool EmoteProps = true;
    /// With EmoteProps: an emote whose row shows no kit (retail gives that prop by an aura) takes the one the role table
    /// names, emote by emote (animate/EmoteProps.hpp kRoleKits: a hammer for 173 work, a mining pick for 233, a foaming
    /// mug for 418 and the other drinking emotes, a fishing rod for 379, a scrubbing brush for 722, a tray for 1058,
    /// a deed scroll held out for 1071, a shovel for 1024, the hammer and nail for 728, retail's 8.0 Boralus kits for
    /// the crate 900, the barrel 908 and 909, the sack 731 and the wheelbarrow 981). Never another emote's kit by a
    /// shared animation. The log gives each choice. Off: only the kits the rows name. Followed live.
    WXL_SETTING() bool EmotePropsFill = true;
    /// With EmoteProps: a kit the emote's own retail Emotes row names plays its retail loop animation (its
    /// SpellVisualAnim's LoopAnimID, past 505 kept by RetailAnimationIds) over the emote's, as retail plays it, when the
    /// unit's model has that sequence (1050 herbalism: kit 211857's 1742 over 136). A role table's kit never plays
    /// its animation (another spell's: 16419 would sit a drinking unit on a high chair, 46964 make a fishing one jump),
    /// nor an AnimKit (the client has none), nor a one-shot's kit. Off: every kit without its animation, the emote's own
    /// plays. The log names each kit played with its loop and each set aside. Followed live.
    WXL_SETTING() bool EmotePropsKitAnims = true;
    /// With EmotePropsFill: a role table's kit is not played on a unit that holds an item (UNIT_VIRTUAL_ITEM_SLOT_ID,
    /// the server's creature_equip_template) in a hand the kit attaches to (1 or 22 the main hand, 2 or 21 the off
    /// hand): the unit's own tool stays alone (a hatchet for chopping wood, a hammer at the forge, a fishing pole).
    /// Off: both. The log names each unit's kit left out. Followed live.
    WXL_SETTING() bool EmotePropsFreeHands = true;
};
