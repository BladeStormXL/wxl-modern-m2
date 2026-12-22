// SPDX-License-Identifier: GPL-3.0-or-later
// Our model programs: made through the client's ShaderCreate, their vs_3_0 / ps_3_0 code compiled at start from
// programs/*.hlsl (render/ProgramBuild.hpp), in the client's 90 vertex or 16 pixel permutations.

#pragma once

#include "render/ProgramBuild.hpp"

#include <cstdint>

namespace wxl_modern_m2::programs
{
    /// The programs compiled at start, kept for the device to make its shaders from (replacing any before).
    void Adopt(Library&& library);

    /// The edge-fade vertex programs, by the texture coordinates the effect reads.
    enum class EdgeFade : uint32_t
    {
        T1,    ///< one set
        T1_T2, ///< two sets
        T1_Env ///< the second texture on the environment sphere
    };

    /// The program's name in the client's tables (the effect's name is the vertex and pixel names joined).
    const char* VertexName(EdgeFade which);

    /// The vertex constant register the edge fade's parameters are written to (c240; the shader's EdgeFade).
    inline constexpr uint32_t kEdgeFadeRegister = 240;

    /// Whether the device runs the client's vs_3_0 and ps_3_0 programs: ours are paired with the client's pixel
    /// programs, and Direct3D 9 pairs a vs_3_0 only with a ps_3_0.
    bool DeviceRunsShaderModel3();

    /// Makes the family's 90 permutations once and gives them their code; false when the device cannot have them
    /// (logged once a family). The client's effect then finds them by name.
    bool Ensure(EdgeFade which);

    /// The level cross-fade's pixel programs (programs/ModelPixel.hlsl): the client's combiner `combiner` (its name,
    /// "Combiners_Opaque"...) with the fade's test, in the client's 16 permutations, made once and given their code; null
    /// for a combiner without one, or when the device cannot have them (logged once). `why`: the reason for a null.
    enum class FadeMiss : uint8_t
    {
        None,
        NotCombiner,   ///< the name is not one of the client's combiners ("Combiners_...")
        NotEmbedded,   ///< no program of ours for that combiner (none of that name, or it did not compile)
        Refused,       ///< the device did not make them all, or there is no device
    };
    void* const* FadePixels(const char* combiner, FadeMiss* why = nullptr);

    /// A pixel family of ours by its name (16 permutations, the client's order), made once and given its code;
    /// null when no program of that name exists or the device refused it (logged once, with `refusal`: what the batches do
    /// then).
    void* const* PixelFamily(const char* family, FadeMiss* why = nullptr, const char* refusal = nullptr);

    /// The depth fade's pixel constant registers (ModelPixel.hlsl, DEPTH): c16 the depth's row (wxl::d3d9::DepthRow:
    /// yards = x / (raw - y); z, w one over the depth's width and height), c17 the fade (scale, exponent, the alpha's
    /// share, the colour's share), c18 the colour it goes toward.
    inline constexpr uint32_t kDepthRowRegister = 16;
    inline constexpr uint32_t kDepthFadeRegister = 17;
    inline constexpr uint32_t kDepthNeutralRegister = 18;

    /// The pixel constant register the fade's row is written to (c15; ModelPixel.hlsl's Fade).
    inline constexpr uint32_t kFadeRegister = 15;

    /// The effect of a newer model's particles (ribbon false) or ribbons (true) of several textures: our vertex program
    /// (programs/ParticleVertex.hlsl: the client's Color_T1 / CDiffuse_T1 with three coordinate sets) and our pixel
    /// program (programs/ParticlePixel.hlsl: retail's combine of three textures), made once with their programs; null
    /// when the device cannot have them (logged once).
    void* MultiTextureEffect(bool ribbon);

    /// The pixel constant register of the three textures' combine (c16; ParticlePixel.hlsl's Combine).
    inline constexpr uint32_t kCombineRegister = 16;
    /// The vertex constant register of the particles' normal (c241; ParticleVertex.hlsl's ParticleNormal).
    inline constexpr uint32_t kParticleNormalRegister = 241;

    /// The pixel program of a newer model's effect 3, which the client lacks: retail's Combiners_Opaque_Mod2xNA_Alpha_Add
    /// (programs/ModelPixel.hlsl, OPAQUE_MOD2XNA_ALPHA_ADD: the client's Opaque_Mod2xNA_Alpha, then its third texture, at
    /// stage 2, added after the light), made once by that name in the client's 16 permutations so that the client's
    /// effects find it by name; false when the device cannot have it (no shader model 3, logged once).
    inline constexpr const char* kAddedLayerPixel = "Combiners_Opaque_Mod2xNA_Alpha_Add";
    bool AddedLayerPixels();

    /// The pixel program of a newer model's effects 4 and 6, which the client lacks: retail's Combiners_Mod_AddAlpha
    /// (programs/ModelPixel.hlsl, MOD_ADDALPHA: t0 + t1 * t1.a, lit, alpha t0.a; 12.1.7 combiners_uber_2_2, case 16), made
    /// once by that name in the client's 16 permutations; false when the device cannot have it (logged once).
    inline constexpr const char* kAddAlphaPixel = "Combiners_Mod_AddAlpha";
    bool AddAlphaPixels();

    /// The pixel program of a newer model's effect 23, which the client lacks: retail's Combiners_Opaque_Alpha
    /// (programs/ModelPixel.hlsl, OPAQUE_ALPHA: lerp(t0, t1, t1.a), lit; 12.1.7 combiners_uber_2_2, case 29), made once by
    /// that name in the client's 16 permutations; false when the device cannot have it (logged once).
    inline constexpr const char* kOpaqueAlphaPixel = "Combiners_Opaque_Alpha";
    bool OpaqueAlphaPixels();

    /// The vertex program of a newer model's effects 5, 6, 10, 14, 23 and 29, which the client lacks: retail's
    /// VS_Diffuse_T1_T1, both textures on the first coordinate set, each through its own matrix (programs/ModelFade.hlsl,
    /// kind 3), made once in the client's 90 permutations; false when the device cannot have it (logged once).
    inline constexpr const char* kFirstSetTwiceVertex = "WxlModelDiffuse_T1_T1";
    bool FirstSetTwiceVertices();

    /// A newer model's projected decal of three textures (render/DecalMasks.hpp): our pixel programs of the client's
    /// projected effects with the decal's second texture and mask (programs/ModelPixel.hlsl, PROJ_MASK_*), by the effect
    /// they stand in for.
    enum class DecalMask : uint8_t
    {
        Mod,         ///< Projected_ModMod's (WxlProjectedMask_ModMod): the mask on the alpha
        ModBlendAdd, ///< the same under blend 7 (WxlProjectedMask_ModMod_BlendAdd): the mask on the colour too
        Add,         ///< Projected_ModAdd's, the Mod blend's (WxlProjectedMask_ModAdd): the colour white outside the mask
    };

    /// The effect of a decal mask with the client's projected vertex program (Shaders\Effects\Model2.wfx: `lit`
    /// Diffuse_Proj_Proj, else Color_Proj_Proj) and its fixed-function pass, made once with its programs; null when the
    /// device cannot have them (logged once: such decals then draw with the client's pass, their mask lost).
    void* ProjectedMaskEffect(DecalMask mask, bool lit);

    /// The ground conform pass's programs (programs/GroundConform.hlsl), made by the pass on the Direct3D 9 device itself;
    /// null when it did not compile.
    inline constexpr const char* kGroundConformVertex = "WxlGroundConformVertex";
    inline constexpr const char* kGroundConformPixel = "WxlGroundConformPixel";
    const Blob* PassProgram(const char* name);

    /// Families made again at next need (the tests' device stand-ins change between runs).
    void Forget();
}
