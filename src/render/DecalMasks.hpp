// SPDX-License-Identifier: GPL-3.0-or-later
// DecalMasks: a newer model's projected decal of three textures drawn with its third texture, the mask of its shape.
//
// The client draws a projected batch through CM2SceneRender::DrawBatchProj (Wow.exe 0x00820720): SetupTextures,
// SetupLighting and SetupMaterial, then one of the render's four effects (+0xA8 Projected_ModMod, +0xAC its unlit twin,
// +0xB0 Projected_ModAdd, +0xB4 its unlit twin; Shaders\Effects\Model2.wfx: Diffuse_Proj_Proj or Color_Proj_Proj, then
// Combiners_Mod_Mod or Combiners_Mod_Add), ModAdd when the blend state is the client's Mod (4), lit when the render's
// local lighting (+0x78) is set; then the texture generations of stages 0 and 1 (CShaderEffect::SetTexMtx_TexGen 0x00873730:
// stage 0 straight down onto the batch's region, stage 1 its height) and the scene's projection callback (CM2Scene +0x104,
// World::ProjectTextureCallback 0x0077F500 -> ProjectTex2dDrawShaderEffect 0x007E3AA0). That draw binds a depth gradient at
// stage 1 (s_shadowModTexture under the Mod blend; s_shadowAddTexture under any other when the stage is empty) and draws
// the terrain's and map objects' triangles under the region. Two stages: a newer decal of three textures (a colour, a
// second colour, the mask of its shape, alpha 0 outside it: Stonecore's stalactite impact,
// 11fx_operationfloodgate_geezlegigazap_damrubble_travel.m2 batch 0, and its teleporter, fx_teleportawakeningmachine_impact.m2
// batch 6) lost its mask and read its second texture along the gradient's coordinates: a whole opaque square.
//
// For such a batch (a newer model's, three textures or more) the client's pass draws here with our pixel programs
// (programs/ModelPixel.hlsl, PROJ_MASK_MOD, PROJ_MASK_MOD_BLENDADD, PROJ_MASK_ADD) in place of the four effects' own, its
// vertex programs, region, texture generations, gradient and triangles kept. The textures: the first at stage 0 (the
// client's), the client's gradient at stage 1 (the stage emptied just before the callback, so that the client binds it as
// for a batch of one texture), the mask at stage 2 and the second texture at stage 3, both read at the first texture's
// coordinates, the mask clamped. Colour t0 t1 times the vertex colour and the gradient as Combiners_Mod_Mod, alpha t0.a
// t1.a times the gradient's, then times the mask's alpha; under blend 7 (One, InvSrcAlpha) the colour times the mask too,
// under the Mod blend (Combiners_Mod_Add's gradient) the colour toward white where the mask is 0. Not confirmed: retail's
// own program of these batches (pixel\proj_*, not read); retail's two-texture combiner of their shader id (0x4014: Mod then
// Mod2x) would double the colour. The texture transforms stay lost, as the client's pass loses them (the generations
// replace the matrices). Batches of one or two textures, and the client's own models, are drawn as before. Followed with
// ProjectedDecals 2; each model is told once, and the minute's line counts the draws.

#pragma once

namespace wxl_modern_m2::render::decalmasks
{
    /// Follows CM2SceneRender::DrawBatchProj; false when it is not followed (logged by the caller): such decals then draw
    /// with the client's pass, their mask lost.
    bool Install();
}
