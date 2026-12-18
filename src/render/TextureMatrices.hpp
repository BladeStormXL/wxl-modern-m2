// SPDX-License-Identifier: GPL-3.0-or-later
// TwoTextureMatrices: a batch of three textures or more given the texture matrices of its first two only.
// ThirdLayers: a newer model's effect 3 given its third texture at stage 2, for retail's program.
//
// CM2SceneRender::SetupTextures (0x0081F450), with the programs on (CShaderEffect::s_enableShaders), binds each texture of
// the batch (M2Batch +0x0E, its count) and gives each one a texture matrix through CShaderEffect::SetTexMtx (0x00873620) or
// SetTexMtx_Identity (0x00873480): two vertex constants each, at c(6 + 2 * stage). The client's model vertex programs have
// two texture matrices, c6 to c9; the next rows are the light's, c10 (times N.L) and c11 (added: the ambient), which
// CM2SceneRender::SetupLighting (0x0081FB10) has just written (DrawBatch 0x008203B0 and DrawBatchDoodad 0x00820AE0 call
// SetupLighting, SetupMaterial, then SetupTextures). A third texture's matrix lands on them: the identity, rows (1,0,0,0)
// and (0,1,0,0), makes the light red and the ambient green (programs/ModelFade.hlsl, read from the client's programs:
// light = N.L * c10 + c11). The client's own models never have more than two textures a batch; a newer model's do
// (effect 3, Combiners_Opaque_Mod2xNA_Alpha_Add: its diffuse, an environment map and an added layer). The
// goblin raid weapons and armour of 11.1 (mace_2h_goblinraid_d_02, *_raidwarriorgoblin_d_01) were drawn a flat green.
//
// With TwoTextureMatrices, SetupTextures is given a copy of the batch whose count is two (the render's batch pointer,
// CM2SceneRender +0x88, put back after): stages 0 and 1 as the client sets them, no third matrix. Off: as the client
// does. Followed at once; the minute's line counts the batches.
//
// ThirdLayers: effect 3 draws its third texture as retail does, an emissive layer t2.rgb * t2.a added after
// the light (12.1.7 pixel\combiners_uber_3_3.bls, case 15 of its switch; on mace_2h_goblinraid_d_02 the handle's
// inlays and the gem, _6309220.blp), with our pixel program of that name (programs/ModelPixel.hlsl,
// OPAQUE_MOD2XNA_ALPHA_ADD, which native/CM2Shared_GetEffect_00836C90.cpp gives the effect; the client's effect 1 when
// the device cannot have it). With TwoTextureMatrices on, the third texture is bound here at stage 2 (GxRs_Texture2,
// found as SetupTextures finds each texture, with its wrap) after the client's two. The program reads it at the first
// texture's coordinates (retail: the first set too, VS_Diffuse_T1_Env_T1, but through its own matrix; the minute's line
// counts the layers whose own transform differs). A runtime texture (type 3...) nothing gave the model is left out: the
// model then holds its shared model's solid white, which added whole whitened the goblin armour's collections and
// belt buckle (before their type 3 was bound from their display). A runtime texture a display does not give stays left
// out. No other program a model batch is drawn with reads stage 2 (the client's model pixel programs read s0 and s1).
// Off: the stage emptied, the layer adds nothing (the look before). Followed at once.

#pragma once

#include <cstdint>

namespace wxl_modern_m2::client
{
    struct CM2Model;
    struct M2Batch;
    struct M2Data;
}

namespace wxl_modern_m2::render::texturematrices
{
    bool Install();
    void Configure(bool on);
    void ConfigureLayers(bool on);

    /// A batch's texture `layer` (0 its first) as SetupTextures finds each of its textures, given the wrap of its flags;
    /// null for none, and for a runtime texture nothing gave the model (`unbound` then set). ThirdLayers' third texture,
    /// and a projected decal's (render/DecalMasks.hpp).
    void* LayerTexture(const client::M2Data* data, const client::CM2Model* model, const client::M2Batch& batch, uint32_t layer,
                       bool& unbound);
}
