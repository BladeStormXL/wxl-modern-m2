// SPDX-License-Identifier: GPL-3.0-or-later
// The program families and the macros of each permutation.

#include "render/ProgramFamilies.hpp"

#include <cstring>
#include <format>

namespace wxl_modern_m2::programs
{
    namespace
    {
        using C = Combiner;

        constexpr Family Vertex(const char* name, Source source, uint8_t kind)
        {
            return {name, true, source, Use::Model, kind, C::Opaque, 0, false, 0};
        }

        /// A pixel family of ModelPixel.hlsl: the textures it reads follow from its combiner (one for the client's first six,
        /// three for the added layer and the decals' masks, two for the others).
        constexpr Family Pixel(const char* name, Use use, C combiner, bool fade, uint8_t viewAt)
        {
            const auto id = static_cast<uint8_t>(combiner);
            const bool three = combiner == C::OpaqueMod2xNAAlphaAdd || id >= static_cast<uint8_t>(C::ProjectedMaskMod);
            const uint8_t textures = three ? 3 : id > static_cast<uint8_t>(C::Fade) ? 2 : 1;
            return {name, false, Source::ModelPixel, use, 0, combiner, textures, fade, viewAt};
        }

        /// The level cross-fade's program of a combiner (lod/Effects.cpp: WxlModelFade_<x> for the client's Combiners_<x>).
        constexpr Family Fade(const char* name, C combiner) { return Pixel(name, Use::Model, combiner, true, 0); }

        /// The depth fade's program of a combiner (render/DepthFadeRule.hpp, FamilyFor): the view position after the
        /// combiner's own coordinate sets (`viewAt` 2 after a two-set vertex program for a one-texture combiner, V2).
        /// Built with the cross-fade's test too: its row of zeros keeps every pixel outside a level cross-fade.
        constexpr Family Depth(const char* name, C combiner, uint8_t viewAt) { return Pixel(name, Use::Model, combiner, true, viewAt); }

        /// A copy of the client's own combiner without the fade, for the tests to hold ours to the client's.
        constexpr Family Plain(const char* name, C combiner) { return Pixel(name, Use::Test, combiner, false, 0); }

        constexpr Family kFamilies[] = {
            // The model vertex programs (ModelFade.hlsl, KIND): the edge-fade effects' and retail's VS_Diffuse_T1_T1.
            Vertex("WxlModelEdgeFade_T1", Source::ModelFade, 0),
            Vertex("WxlModelEdgeFade_T1_T2", Source::ModelFade, 1),
            Vertex("WxlModelEdgeFade_T1_ENV", Source::ModelFade, 2),
            Vertex("WxlModelDiffuse_T1_T1", Source::ModelFade, 3),
            // The particles and ribbons of several textures (ParticleVertex.hlsl, RIBBON; ParticlePixel.hlsl).
            Vertex("WxlParticleMulti", Source::ParticleVertex, 0),
            Vertex("WxlRibbonMulti", Source::ParticleVertex, 1),
            {"WxlParticleMultiPixel", false, Source::ParticlePixel, Use::Model, 0, C::Opaque, 3, false, 0},
            // Retail's combiners the client lacks, by retail's names: the client's effects find them by name.
            Pixel("Combiners_Opaque_Mod2xNA_Alpha_Add", Use::Model, C::OpaqueMod2xNAAlphaAdd, false, 0),
            Pixel("Combiners_Mod_AddAlpha", Use::Model, C::ModAddAlpha, false, 0),
            Pixel("Combiners_Opaque_Alpha", Use::Model, C::OpaqueAlpha, false, 0),
            // A newer model's projected decal of three textures, with the client's projected vertex programs
            // (render/DecalMasks.hpp): Projected_ModMod's, the same under blend 7, Projected_ModAdd's.
            Pixel("WxlProjectedMask_ModMod", Use::Model, C::ProjectedMaskMod, false, 0),
            Pixel("WxlProjectedMask_ModMod_BlendAdd", Use::Model, C::ProjectedMaskModBlendAdd, false, 0),
            Pixel("WxlProjectedMask_ModAdd", Use::Model, C::ProjectedMaskAdd, false, 0),
            // The level cross-fade's programs.
            Fade("WxlModelFade_Opaque", C::Opaque),
            Fade("WxlModelFade_Mod", C::Mod),
            Fade("WxlModelFade_Decal", C::Decal),
            Fade("WxlModelFade_Add", C::Add),
            Fade("WxlModelFade_Mod2x", C::Mod2x),
            Fade("WxlModelFade_Fade", C::Fade),
            Fade("WxlModelFade_Mod_Add", C::ModAdd),
            Fade("WxlModelFade_Mod_AddNA", C::ModAddNA),
            Fade("WxlModelFade_Mod_Mod", C::ModMod),
            Fade("WxlModelFade_Mod_Mod2x", C::ModMod2x),
            Fade("WxlModelFade_Mod_Mod2xNA", C::ModMod2xNA),
            Fade("WxlModelFade_Mod_Opaque", C::ModOpaque),
            Fade("WxlModelFade_Mod2x_Add", C::Mod2xAdd),
            Fade("WxlModelFade_Mod2x_Mod2x", C::Mod2xMod2x),
            Fade("WxlModelFade_Mod2x_Opaque", C::Mod2xOpaque),
            Fade("WxlModelFade_Opaque_Add", C::OpaqueAdd),
            Fade("WxlModelFade_Opaque_AddAlpha", C::OpaqueAddAlpha),
            Fade("WxlModelFade_Opaque_AddAlpha_Alpha", C::OpaqueAddAlphaAlpha),
            Fade("WxlModelFade_Opaque_AddNA", C::OpaqueAddNA),
            Fade("WxlModelFade_Opaque_Mod", C::OpaqueMod),
            Fade("WxlModelFade_Opaque_Mod2x", C::OpaqueMod2x),
            Fade("WxlModelFade_Opaque_Mod2xNA", C::OpaqueMod2xNA),
            Fade("WxlModelFade_Opaque_Mod2xNA_Alpha", C::OpaqueMod2xNAAlpha),
            Fade("WxlModelFade_Opaque_Opaque", C::OpaqueOpaque),
            Fade("WxlModelFade_Add_Add", C::AddAdd),
            Fade("WxlModelFade_Add_Mod", C::AddMod),
            Fade("WxlModelFade_Add_Mod2x", C::AddMod2x),
            Fade("WxlModelFade_Add_Opaque", C::AddOpaque),
            Fade("WxlModelFade_Opaque_Mod2xNA_Alpha_Add", C::OpaqueMod2xNAAlphaAdd),
            Fade("WxlModelFade_Mod_AddAlpha", C::ModAddAlpha),
            Fade("WxlModelFade_Opaque_Alpha", C::OpaqueAlpha),
            // The depth fade's programs.
            Depth("WxlModelDepth_Opaque", C::Opaque, 1),
            Depth("WxlModelDepth_Mod", C::Mod, 1),
            Depth("WxlModelDepth_Decal", C::Decal, 1),
            Depth("WxlModelDepth_Add", C::Add, 1),
            Depth("WxlModelDepth_Mod2x", C::Mod2x, 1),
            Depth("WxlModelDepth_Fade", C::Fade, 1),
            Depth("WxlModelDepth_Mod_Add", C::ModAdd, 2),
            Depth("WxlModelDepth_Mod_AddNA", C::ModAddNA, 2),
            Depth("WxlModelDepth_Mod_Mod", C::ModMod, 2),
            Depth("WxlModelDepth_Mod_Mod2x", C::ModMod2x, 2),
            Depth("WxlModelDepth_Mod_Mod2xNA", C::ModMod2xNA, 2),
            Depth("WxlModelDepth_Mod_Opaque", C::ModOpaque, 2),
            Depth("WxlModelDepth_Mod2x_Add", C::Mod2xAdd, 2),
            Depth("WxlModelDepth_Mod2x_Mod2x", C::Mod2xMod2x, 2),
            Depth("WxlModelDepth_Mod2x_Opaque", C::Mod2xOpaque, 2),
            Depth("WxlModelDepth_Opaque_Add", C::OpaqueAdd, 2),
            Depth("WxlModelDepth_Opaque_AddAlpha", C::OpaqueAddAlpha, 2),
            Depth("WxlModelDepth_Opaque_AddAlpha_Alpha", C::OpaqueAddAlphaAlpha, 2),
            Depth("WxlModelDepth_Opaque_AddNA", C::OpaqueAddNA, 2),
            Depth("WxlModelDepth_Opaque_Mod", C::OpaqueMod, 2),
            Depth("WxlModelDepth_Opaque_Mod2x", C::OpaqueMod2x, 2),
            Depth("WxlModelDepth_Opaque_Mod2xNA", C::OpaqueMod2xNA, 2),
            Depth("WxlModelDepth_Opaque_Mod2xNA_Alpha", C::OpaqueMod2xNAAlpha, 2),
            Depth("WxlModelDepth_Opaque_Opaque", C::OpaqueOpaque, 2),
            Depth("WxlModelDepth_Add_Add", C::AddAdd, 2),
            Depth("WxlModelDepth_Add_Mod", C::AddMod, 2),
            Depth("WxlModelDepth_Add_Mod2x", C::AddMod2x, 2),
            Depth("WxlModelDepth_Add_Opaque", C::AddOpaque, 2),
            Depth("WxlModelDepth_Opaque_Mod2xNA_Alpha_Add", C::OpaqueMod2xNAAlphaAdd, 2),
            Depth("WxlModelDepth_Mod_AddAlpha", C::ModAddAlpha, 2),
            Depth("WxlModelDepth_Opaque_Alpha", C::OpaqueAlpha, 2),
            Depth("WxlModelDepthV2_Opaque", C::Opaque, 2),
            Depth("WxlModelDepthV2_Mod", C::Mod, 2),
            Depth("WxlModelDepthV2_Decal", C::Decal, 2),
            Depth("WxlModelDepthV2_Add", C::Add, 2),
            Depth("WxlModelDepthV2_Mod2x", C::Mod2x, 2),
            Depth("WxlModelDepthV2_Fade", C::Fade, 2),
            // The ground conform pass (GroundConform.hlsl, VERTEX), made on the Direct3D 9 device.
            {"WxlGroundConformVertex", true, Source::GroundConform, Use::Pass, 0, C::Opaque, 0, false, 0},
            {"WxlGroundConformPixel", false, Source::GroundConform, Use::Pass, 0, C::Opaque, 0, false, 0},
            // The tests' copies of the client's combiners.
            Plain("WxlModelCombiner_Opaque", C::Opaque),
            Plain("WxlModelCombiner_Mod", C::Mod),
            Plain("WxlModelCombiner_Decal", C::Decal),
            Plain("WxlModelCombiner_Add", C::Add),
            Plain("WxlModelCombiner_Mod2x", C::Mod2x),
            Plain("WxlModelCombiner_Fade", C::Fade),
            Plain("WxlModelCombiner_Mod_Add", C::ModAdd),
            Plain("WxlModelCombiner_Mod_AddNA", C::ModAddNA),
            Plain("WxlModelCombiner_Mod_Mod", C::ModMod),
            Plain("WxlModelCombiner_Mod_Mod2x", C::ModMod2x),
            Plain("WxlModelCombiner_Mod_Mod2xNA", C::ModMod2xNA),
            Plain("WxlModelCombiner_Mod_Opaque", C::ModOpaque),
            Plain("WxlModelCombiner_Mod2x_Add", C::Mod2xAdd),
            Plain("WxlModelCombiner_Mod2x_Mod2x", C::Mod2xMod2x),
            Plain("WxlModelCombiner_Mod2x_Opaque", C::Mod2xOpaque),
            Plain("WxlModelCombiner_Opaque_Add", C::OpaqueAdd),
            Plain("WxlModelCombiner_Opaque_AddAlpha", C::OpaqueAddAlpha),
            Plain("WxlModelCombiner_Opaque_AddAlpha_Alpha", C::OpaqueAddAlphaAlpha),
            Plain("WxlModelCombiner_Opaque_AddNA", C::OpaqueAddNA),
            Plain("WxlModelCombiner_Opaque_Mod", C::OpaqueMod),
            Plain("WxlModelCombiner_Opaque_Mod2x", C::OpaqueMod2x),
            Plain("WxlModelCombiner_Opaque_Mod2xNA", C::OpaqueMod2xNA),
            Plain("WxlModelCombiner_Opaque_Mod2xNA_Alpha", C::OpaqueMod2xNAAlpha),
            Plain("WxlModelCombiner_Opaque_Opaque", C::OpaqueOpaque),
            Plain("WxlModelCombiner_Add_Add", C::AddAdd),
            Plain("WxlModelCombiner_Add_Mod", C::AddMod),
            Plain("WxlModelCombiner_Add_Mod2x", C::AddMod2x),
            Plain("WxlModelCombiner_Add_Opaque", C::AddOpaque),
        };
        constexpr uint32_t kCount = sizeof kFamilies / sizeof kFamilies[0];
    }

    uint32_t FamilyCount() { return kCount; }

    const Family& FamilyAt(uint32_t index) { return kFamilies[index < kCount ? index : 0]; }

    uint32_t FamilyOf(const char* name, bool tests)
    {
        if (!name)
            return kCount;
        for (uint32_t i = 0; i < kCount; ++i)
            if ((tests || kFamilies[i].use != Use::Test) && std::strcmp(kFamilies[i].name, name) == 0)
                return i;
        return kCount;
    }

    uint32_t Permutations(const Family& family)
    {
        if (family.source == Source::GroundConform)
            return 1;
        return family.vertex ? kVertexPermutations : kPixelPermutations;
    }

    std::string Macros(const Family& family, uint32_t permutation)
    {
        // Vertex: lit + 2 * (local lights + 5 * (influences + 3 * shadow)); local lights light a lit vertex alone.
        const uint32_t lit = permutation % 2, rest = permutation / 2, lights = lit ? rest % 5 : 0;
        // Pixel: the shadow value, then PCF (only where a shadow map is read), then the alpha test.
        const uint32_t mode = permutation % 4, pcf = mode ? (permutation / 4) % 2 : 0, alphaTest = permutation / 8;
        switch (family.source) {
        case Source::ModelFade:
            return std::format("#define INFLUENCES {}\n#define KIND {}\n#define LIGHTS {}\n#define LIT {}\n#define SHADOW {}\n",
                               (rest / 5) % 3, family.kind, lights, lit, rest / 15);
        case Source::ParticleVertex: {
            // No bone influences and no shadow for particles; a ribbon is never lit.
            const uint32_t particleLit = family.kind ? 0 : lit;
            return std::format("#define LIGHTS {}\n#define LIT {}\n#define RIBBON {}\n", particleLit ? lights : 0, particleLit, family.kind);
        }
        case Source::ParticlePixel:
            return std::format("#define ALPHATEST {}\n", alphaTest);
        case Source::GroundConform:
            return std::format("#define VERTEX {}\n", family.vertex ? 1 : 0);
        case Source::ModelPixel:
            break;
        }
        std::string macros = std::format("#define ALPHATEST {}\n#define COMBINER {}\n#define DEPTH {}\n#define FADE {}\n#define MODE {}\n"
                                         "#define PCF {}\n#define THREE {}\n#define TWO {}\n",
                                         alphaTest, static_cast<uint32_t>(family.combiner), family.viewAt ? 1 : 0, family.fade ? 1 : 0,
                                         mode, pcf, family.textures >= 3 ? 1 : 0, family.textures >= 2 ? 1 : 0);
        if (family.viewAt)
            macros += std::format("#define VIEW_AT {}\n", family.viewAt);
        return macros;
    }
}
