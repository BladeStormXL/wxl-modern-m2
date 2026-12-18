// SPDX-License-Identifier: GPL-3.0-or-later
// The settings of the native model functions: the switch of the whole group, the guards, the projected decals and the
// skeleton files.

#pragma once

#include <wxl/Annotate.hpp>

#include <string>

struct WXL_SETTINGS("ModernM2") ModernM2NativeSettings
{
    /// Read newer model files natively. Off: the client's own model functions only.
    WXL_SETTING() bool Enabled = true;
    /// Debug: the models whose file name holds one of these comma-separated parts (any case) are not drawn, to tell
    /// which model draws what (e.g. "ripple01_misty,fog_volume"). Each one left out is logged once. Empty: none. Takes
    /// effect at once.
    WXL_SETTING() std::string HideModels = "";
    /// The mouse's sphere test of the models (CM2Scene::SphereTestModels) leaves out a model whose shared data cannot
    /// answer it (no sequences, its data unreadable or not an MD20 block), each one logged with what its shared model
    /// holds. Off: every model read as the client does, and such a model ends the game. Takes effect at once.
    WXL_SETTING() bool HitTestGuard = true;
    /// A loaded model's particle found with no emitter (its instance block not what its shared data says) left out of
    /// the animation and the draw, the first 16 logged with what the model and its shared model hold. Off: read as the
    /// client does, and such a model ends the game (CParticleEmitter2::HasLiveParticles on null). Takes effect at once.
    WXL_SETTING() bool EmitterGuard = true;
    /// Chunked models' skin sections with more bones than the device draws at once split at load into parts
    /// that fit, drawn in turn. Off: such models are not loaded.
    WXL_SETTING() bool SplitPalettes = true;
    /// Newer models' projected decals (a batch of a model of version 274 whose second flags carry 0x2: ground decals,
    /// pools, caustics, spell marks): 0 not drawn; 1 drawn as their quad, where it lies; 2 projected straight down onto
    /// the terrain and map objects under them by the client's projected-texture pass (a decal of three textures drawn
    /// there with our programs, its third texture the mask of its shape). Takes effect at once.
    WXL_SETTING(range(0, 2), step = 1) int ProjectedDecals = 2;
    /// A skeleton file's parent (SKPD) read with it, as shipped: the sequences the model's own skeleton does not hold
    /// (a mechagnome's holds its Stand, swims and emotes; its walk, run, jump and fights are the gnome's) become the
    /// model's too, played on the parent's keys; their events come from the model's PEDC chunk, their bounds from
    /// its PSBC. Off: such a model plays its own skeleton's sequences alone. Read at start.
    WXL_SETTING() bool SkeletonParents = true;
    /// A parent skeleton is used only when every bone's pivot lies within this many yards of the parent's: the
    /// parent's keys turn the model's bones about the model's own pivots (the mechagnomes' lie within 1e-7 of the
    /// gnomes'; 5 helper bones of the upright orc's up to 0.17 from the orc's, 6 of the goblin skeleton's up to 0.07
    /// from the goblin's). Read at start.
    WXL_SETTING(range(0, 2), step = 0.01) float SkeletonParentPivots = 0.2f;
};
