// SPDX-License-Identifier: GPL-3.0-or-later
// Our program families: the HLSL of programs/ each family is compiled from, the macros of each of its permutations and
// how it reaches the device. Device-free: the table (render/ProgramFamilies.cpp) and the macros of a permutation.

#pragma once

#include <cstdint>
#include <string>

namespace wxl_modern_m2::programs
{
    /// The client's permutations: vertex lit + 2 * (local lights + 5 * (bone influences + 3 * shadow)), pixel shadow
    /// value + 4 PCF + 8 alpha test.
    inline constexpr uint32_t kVertexPermutations = 90, kPixelPermutations = 16;

    /// The file of programs/ a family is compiled from.
    enum class Source : uint8_t
    {
        ModelFade,        ///< ModelFade.hlsl: the model vertex programs (KIND)
        ModelPixel,       ///< ModelPixel.hlsl: the combiners (COMBINER, TWO, THREE, FADE, DEPTH, VIEW_AT) and the decals' masks
        ParticleVertex,   ///< ParticleVertex.hlsl: the multi-texture particles and ribbons (RIBBON)
        ParticlePixel,    ///< ParticlePixel.hlsl: their combine of three textures
        GroundConform,    ///< GroundConform.hlsl: the ground conform pass (VERTEX)
    };

    /// How a family reaches the device.
    enum class Use : uint8_t
    {
        Model,   ///< through the client's ShaderCreate, in the client's permutations, found by name (render/Programs.hpp)
        Pass,    ///< one program made on the Direct3D 9 device itself (the ground conform pass)
        Test,    ///< compiled by the tests alone: the client's combiners without the fade, held to the client's own
    };

    /// ModelPixel.hlsl's combiners (COMBINER), in its order: the client's 28, then retail's three the client lacks, then
    /// the projected decals' masks (three textures, the client's projected effects with a third: render/DecalMasks.hpp).
    enum class Combiner : uint8_t
    {
        Opaque, Mod, Decal, Add, Mod2x, Fade, ModAdd, ModAddNA, ModMod, ModMod2x, ModMod2xNA, ModOpaque, Mod2xAdd,
        Mod2xMod2x, Mod2xOpaque, OpaqueAdd, OpaqueAddAlpha, OpaqueAddAlphaAlpha, OpaqueAddNA, OpaqueMod, OpaqueMod2x,
        OpaqueMod2xNA, OpaqueMod2xNAAlpha, OpaqueOpaque, AddAdd, AddMod, AddMod2x, AddOpaque, OpaqueMod2xNAAlphaAdd,
        ModAddAlpha, OpaqueAlpha, ProjectedMaskMod, ProjectedMaskModBlendAdd, ProjectedMaskAdd,
    };

    struct Family
    {
        const char* name;    ///< the name the device knows the family by (its programs' keys "<name>:<n>")
        bool vertex;         ///< a vertex family (vs_3_0), else a pixel one (ps_3_0)
        Source source;
        Use use;
        uint8_t kind;        ///< ModelFade: KIND; ParticleVertex: RIBBON
        Combiner combiner;   ///< ModelPixel: COMBINER
        uint8_t textures;    ///< ModelPixel: the batch's textures it reads, 1 to 3 (TWO, THREE)
        bool fade;           ///< ModelPixel: FADE, the level cross-fade's test
        uint8_t viewAt;      ///< ModelPixel: VIEW_AT of the depth fade (DEPTH 1); 0: no depth fade
    };

    uint32_t FamilyCount();
    const Family& FamilyAt(uint32_t index);

    /// The family of a name, FamilyCount() when there is none; the tests' families only when `tests`.
    uint32_t FamilyOf(const char* name, bool tests = false);

    /// The client's 90 or 16 permutations; one for a pass's program.
    uint32_t Permutations(const Family& family);
    inline const char* Profile(const Family& family) { return family.vertex ? "vs_3_0" : "ps_3_0"; }
    inline const char* Entry() { return "main"; }

    /// The macro lines ("#define NAME value", by name) a permutation is compiled with; permutations with the same program
    /// give the same text (a define the program ignores there is left at 0).
    std::string Macros(const Family& family, uint32_t permutation);
}
