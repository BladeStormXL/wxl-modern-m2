// SPDX-License-Identifier: GPL-3.0-or-later
// The settings of the model draw: wide indices, effects, particles (their draw, budget and z source), ribbons, blend 7,
// the instanced runs and the lights of the doodads outside the view.

#pragma once

#include <wxl/Annotate.hpp>

struct WXL_SETTINGS("ModernM2") ModernM2RenderSettings
{
    /// Read a submesh's triangle start as (level << 16) | indexStart, and draw models past 65535
    /// vertices one submesh window at a time.
    WXL_SETTING() bool WideIndices = true;
    /// Chunked models' batches of edge-fade and depth-fade effects (fog volumes, soft glows) left undrawn. Off: drawn
    /// with the edge fade of the model's EDGF chunk. Takes effect at once.
    WXL_SETTING() bool HideFadeEffects = false;
    /// Instanced doodads (the client draws a run of the same model's batches in one call, lit by the run's first model's
    /// point lights and sun) grouped only with models lit by the same point lights and the same sun (its direction, the
    /// interior and shadow flags): every model of a run lit by its own, the map's lights near it included (a level of
    /// detail's models combine the most). Fewer models a run, more draws. Off: the client's runs. Followed live.
    WXL_SETTING() bool MapLightInstances = true;
    /// The instanced runs themselves: the copies of one model's batch the client draws in one call (CM2SceneRender::
    /// DrawBatchDoodad) instead of one call each. 0: none, every batch drawn alone (the client's table of 251 keys read
    /// as one slot; "0.0 instanced runs a frame" in the log). 1: the client's own table of 251 keys (a city holds more:
    /// the keys past them draw alone, and each batch walks the full table). 2: every batch finds the batches of its key
    /// (a table of our own): the client's runs and those its table had no room for. The same pixels at 0, 1 and 2;
    /// fewer draws at 1 and 2 ("model scene" and "model draws" in the log). Followed live.
    WXL_SETTING(range(0, 2), step = 1) int InstancedRuns = 2;
    /// Newer models' refraction particles (a particle record's flag 0x100000 without multi-texture: the ripples and mist
    /// at the foot of waterfalls, splashes, vents) drawn as the client's plain particles. Retail draws them with a
    /// refraction program that bends the scene behind each quad by its texture, a distortion map (red the pattern, green
    /// and blue full, alpha full), never as colours; drawn plain they are flat cyan squares with sharp edges. Off: not
    /// emitted (the client has no refraction program). Takes effect at once.
    WXL_SETTING() bool RefractionParticles = false;
    /// Newer models' particles of several textures (a record's flag 0x10000000: two or three textures, smoke and flames
    /// broken up by a mask, the masks scrolling): on, their textures multiplied as retail combines them (12.1.7
    /// particle_3colortex_3alphatex: colour t0 t1 (t2) times 2 or 4, alpha t0 t1 t2 times 2 or 4), each mask at its own
    /// scale and drift; off, their first texture alone, as before. Takes effect at once.
    WXL_SETTING() bool MultiTextureParticles = true;
    /// Newer models' ribbons that name more textures than materials (light trails: three textures, one material): 0 as
    /// the client draws them, one pass a texture, the passes past the materials taking a material read past the record
    /// (opaque, lit: grey bands); 1 only the passes with a material (the first texture); 2 their textures multiplied in
    /// one pass as retail's ribbons (12.1.7 gpuribbon: t0 t1 t2 colour times 4), with the record's life when shorter than
    /// the client's 0.25 s. 0 and 1 take effect for the models loaded after; 2 and 1 swap at once.
    WXL_SETTING(range(0, 2), step = 1) int RibbonTextures = 2;
    /// Newer models' ribbons emit at least 8 edges a life: the client drops a ribbon's edges whole once older than their
    /// life and draws nothing while none is left, so a record of fewer edges a second than its life holds (light trails:
    /// 3 a second for 0.15 s) is drawn a part of the time only, a trail that blinks; retail draws its trails whole. Off:
    /// the record's rate. For the models loaded after the change.
    WXL_SETTING() bool RibbonEdges = true;
    /// Ribbons drawn as retail draws them, a cubic between each two edges cut into RibbonCurveSteps points (12.1.7
    /// vertex\gpuribbon.bls: a cubic polynomial of each side a segment, its colour and coordinates read linearly
    /// between the two edges), instead of the client's straight chords (a fast trail, 12 edges a second, bent at each
    /// edge). The cubic's tangents are Catmull-Rom over the edges' ages (not confirmed: retail makes its polynomials on
    /// its CPU). 0 the client's chords, 1 newer models' ribbons, 2 every ribbon. Takes effect at once.
    WXL_SETTING(range(0, 2), step = 1) int RibbonCurve = 1;
    /// The points a ribbon's curve takes between two edges (RibbonCurve). Retail's count (cb1[0].y of gpuribbon) is set
    /// by its CPU and is not confirmed. Takes effect at once.
    WXL_SETTING(range(1, 16), step = 1) int RibbonCurveSteps = 4;
    /// Newer models' ribbons of an opaque material (blend 0) whose texture has an alpha channel drawn additive, without
    /// writing depth (the client draws blend 0 opaque: the frostbolt missile's ribbonne1_white.blp, black where its
    /// alpha is 0, made a solid band with black edges). The texture's colour follows its alpha (black under alpha 0):
    /// added, it leaves neither edge nor band. Not confirmed: what retail does (gpuribbon has no alpha test; the one
    /// blend 0 ribbon of the 12.1.7 spells). Off: the client's opaque draw. Takes effect at once.
    WXL_SETTING() bool OpaqueRibbonsAdditive = true;
    /// Newer models' particles of blend 7 (sparks, embers, flares of retail's spells and armours) drawn as retail's
    /// blend add, One + InvSrcAlpha: the texture's colour added and its alpha darkening what is behind, the same blend
    /// as the materials' mode 7 (the documented particle blend table; the client's particle switch maps 0..6 as the
    /// materials'). Off: as the client's additive, SrcAlpha + One, as before. Takes effect at once.
    WXL_SETTING() bool ParticleBlendAdd = true;
    /// Blend 7 (newer materials and particles) drawn as retail draws it: no alpha test (the client tests at 1/255 and
    /// cuts off the glow its alpha 0 adds; retail's particle_mod and combiners_mod test none outside alpha keys),
    /// fogged toward black (the client read past its fog table: unfogged; retail fogs colour (1 - f) + alpha f fog, an
    /// approximation), and a fading model's particles of blend 7 dimmed with it (the blend factor; retail multiplies
    /// their colour by its fades; not confirmed: that the model's alpha is one). Off: as the client read it. Takes
    /// effect at once.
    WXL_SETTING() bool BlendAddRule = true;
    /// An emitter's particle vertices built in a scratch buffer of ordinary memory, then copied whole into the device's
    /// vertex buffer (the same bytes), instead of built straight into the device's buffer one field at a time (some 1.3
    /// to 1.8 us a particle there, DrawStats). Off: as the client builds them. Followed at once.
    WXL_SETTING() bool ParticleScratch = true;
    /// A newer model's effects 4 and 6 (retail's Combiners_Mod_AddAlpha, the first with VS_Diffuse_T1_Env, the second with
    /// VS_Diffuse_T1_T1) drawn with retail's program, which the client lacks: colour t0 + t1 * t1.a, lit, alpha t0.a alone
    /// (12.1.7 combiners_uber_2_2, case 16), effect 6's second texture on the first coordinate set as the first's (our
    /// vertex program WxlModelDiffuse_T1_T1). Off: the client's Mod_Add, whose alpha adds the second texture's, effect 6's
    /// second texture on the second set, as before: on the Progenitor raid polearm (polearm_2h_progenitorraid_d_01, item
    /// 189861) the glowing blade, of alpha blend, then drew whole and opaque, in hard-edged blocks, its scrolling glow one
    /// flat colour (its second set is all zero). Read when a model loads.
    WXL_SETTING() bool AddAlphaEffects = true;
    /// A newer model's effect 23 (retail's Combiners_Opaque_Alpha with VS_Diffuse_T1_T1) drawn with retail's program,
    /// which the client lacks: colour lerp(t0, t1, t1.a), lit (12.1.7 combiners_uber_2_2, case 29), both textures on
    /// the first coordinate set (our vertex program WxlModelDiffuse_T1_T1). Off: the client's fallback, Mod_Mod on
    /// Diffuse_T1_T2, as before: its second texture read at a second coordinate set the files leave at zero, so the
    /// Stratholme dagger (knife_1h_stratholme_d_03, display 184694) drew all black; 170 deployed skins have such
    /// batches (weapons, helms, the mechagnome, creatures). Read when a model loads.
    WXL_SETTING() bool OpaqueAlphaEffects = true;
    /// A newer model's effects 5, 10, 14 and 29 (retail's VS_Diffuse_T1_T1: 5 Opaque_AddAlpha, 10 Opaque_AddAlpha_Wgt,
    /// 14 Mod_AddAlpha_Wgt, 29 Illum; the documented skin layout) read their second texture on the first coordinate
    /// set, as the first (our vertex program WxlModelDiffuse_T1_T1), with the client's program they stand in for. Off:
    /// their stand-in's Diffuse_T1_T2, as before: the second texture read at a second set the files leave at zero, its
    /// corner's colour over the whole batch; a glow map's grey corner, added after the light, washed the batch out near
    /// white (Kul Tiras signposts, signpost01glow 0.47; the warden's judgement pool at Quillgrave, moonglow 0.46). The
    /// second texture's weight (retail's _Wgt, cb0[24].y, a flicker on these lamps) stays 1 (not confirmed). Read when
    /// a model loads.
    WXL_SETTING() bool FirstSetEffects = true;
    /// A newer model's point lights reach as far as their file says (its attenuation start and end), as 1 / (1 + (d /
    /// m)^2), m the middle of the two (the curve is not confirmed: retail's is not read, and the client's programs draw
    /// no cut-off). Off: the client's 1 / (0.7 d + 0.03 d^2) for every model light, whatever its file says, as before:
    /// 20 yards from a light, 4 % of it; the mechagnome's selection background, lit by its nine point lights alone
    /// (four reaching 84 yards), drew its far half (the lamp post, the crates) black. Followed at once.
    WXL_SETTING() bool NewerLightAttenuation = true;
    /// A doodad with point lights (torches, braziers, lamps) outside the view and within this many yards of the camera
    /// stays animated, its lights kept on the walls and the models around it: the client animates a doodad outside the
    /// view only within 10 yards, and a model not animated this frame lights nothing (CM2Scene::SelectLights takes a
    /// light only when its model was animated), so the lights went on and off as the camera turned (Black Rook Hold's
    /// torches). Retail lights the world by its lights whatever is seen. Such a doodad is animated, not drawn. 0: the
    /// client's way. Followed at once; the line "unseen doodad lights" counts them.
    WXL_SETTING(range(0, 300), step = 10) float UnseenDoodadLights = 100.0f;
    /// Any model's particle pools rounded up with one spare slot, and an emitter of about one particle at a time kept out
    /// of the distance falloff, so an effect of one particle at a time never blinks out. Off: the client's pools, rounded
    /// to nearest. Read at start.
    WXL_SETTING() bool ParticleBudget = true;
    /// An emitter's z source of 255, which newer models write for "no point source", read as the client's 0: a rising
    /// cone stays one instead of a sideways spray. Read at start.
    WXL_SETTING() bool ParticleZSource = true;
};
