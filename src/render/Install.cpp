// SPDX-License-Identifier: GPL-3.0-or-later
// The model draw's hooks and switches from its settings: wide indices and blend states, the newer models' switches, the
// newer models' draws, the instanced runs and the draw statistics.

#include "render/Install.hpp"

#include "bind/Newer.hpp"
#include "render/BlendAdd.hpp"
#include "render/BlendStates.hpp"
#include "render/DecalMasks.hpp"
#include "render/DecalQueryCache.hpp"
#include "render/DepthFade.hpp"
#include "render/DepthFadeSettings.hpp"
#include "render/DiagnosticsSettings.hpp"
#include "render/DrawStats.hpp"
#include "render/GroundConform.hpp"
#include "render/InstanceLights.hpp"
#include "render/LateFog.hpp"
#include "render/MultiTexture.hpp"
#include "render/ParticleScratch.hpp"
#include "render/RenderSettings.hpp"
#include "render/RibbonCurve.hpp"
#include "render/SceneStats.hpp"
#include "render/TextureMatrices.hpp"
#include "render/UnseenLights.hpp"
#include "render/WideIndices.hpp"
#include "render/particles/Particles.hpp"

#include "wxl/Log.hpp"

#include <cstdint>

namespace wxl_modern_m2::render
{
    namespace
    {
        // Flat spell sheets laid over the ground's relief (render/GroundConform.hpp).
        constexpr float kGroundConformFlatness = 0.0500000007f;
        constexpr float kGroundConformReach = 2.5f;
        constexpr int kGroundConformResolution = 512;

        uint8_t RibbonMode(int v) { return static_cast<uint8_t>(v < 0 ? 0 : v > 2 ? 2 : v); }

        void TellMultiTexture()
        {
            wxl::Log::Info("models: newer particles of several textures {}; newer ribbons' textures past their materials {}",
                           bind::g_switches.multiTextureParticles ? "combined as retail (MultiTextureParticles)" : "drawn with their first texture",
                           bind::g_switches.ribbonTextures == 0   ? "drawn as the client does, with the materials read past the record (RibbonTextures 0)"
                           : bind::g_switches.ribbonTextures == 1 ? "left out (RibbonTextures 1)"
                                                                    : "combined in one pass as retail (RibbonTextures 2)");
        }

        void TellOpaqueRibbons()
        {
            wxl::Log::Info("models: newer ribbons of an opaque material (blend 0) whose texture has an alpha channel {}",
                           bind::g_switches.opaqueRibbonsAdditive
                               ? "drawn additive, without writing depth (OpaqueRibbonsAdditive; not confirmed for retail)"
                               : "drawn opaque, as the client draws them (OpaqueRibbonsAdditive off)");
        }

        void TellRuns()
        {
            const int mode = render::instancelights::Runs();
            wxl::Log::Info("models: instanced runs (InstancedRuns {}): {}", mode,
                           mode == 0   ? "none, every combinable batch drawn alone (as the module did since its table was read as one slot)"
                           : mode == 1 ? "the client's own, its table of 251 keys"
                                       : "every batch grouped with the batches of its key (a table of our own, no key lost past 251)");
        }
    }

    void Install(const ModernM2RenderSettings& s)
    {
        if (s.WideIndices && !InstallWideIndices()) wxl::Log::Warn("wide indices: not installed");
        const bool states = InstallBlendStates();
        if (!states) wxl::Log::Warn("blend states: not installed");
        // Always: a newer model's material blend mode past the client's seven reads past its table.
        const bool modes = InstallBlendModes(states);
        if (!modes) wxl::Log::Warn("blend modes: not installed");
        // Before any model loads: a newer particle of blend 7 keeps the blend add state only once its reads are in.
        blendadd::Install(states && modes, s.ParticleBlendAdd, s.BlendAddRule);
        // Any model's particle pools and z source (render/particles/Particles.hpp), read at start.
        const bool budget = s.ParticleBudget && particles::InstallEmitterBudget();
        if (s.ParticleBudget && !budget)
            wxl::Log::Warn("particles: CParticleEmitter2::Sync not hooked: the client's pools, rounded to nearest");
        const bool zSource = s.ParticleZSource && particles::InstallZSource();
        if (s.ParticleZSource && !zSource)
            wxl::Log::Warn("particles: CParticleEmitter2::SetZsource not hooked: a z source of 255 read as a far point");
        wxl::Log::Info("particles: pools {}; a z source of 255 {}",
                       budget ? "rounded up with a spare slot, a single particle kept out of the falloff (ParticleBudget)"
                              : "as the client sizes them",
                       zSource ? "read as none (ParticleZSource)" : "read as a far point, as the client does");
    }

    void InstallSwitches(const ModernM2RenderSettings& s)
    {
        bind::g_switches.wideIndices = s.WideIndices;
        bind::g_switches.hideFadeEffects = s.HideFadeEffects;
        bind::g_switches.legacyEdgeFade = true;
        bind::g_switches.refractionParticles = s.RefractionParticles;
        bind::g_switches.multiTextureParticles = s.MultiTextureParticles;
        bind::g_switches.ribbonTextures = RibbonMode(s.RibbonTextures);
        bind::g_switches.ribbonEdges = s.RibbonEdges;
        bind::g_switches.opaqueRibbonsAdditive = s.OpaqueRibbonsAdditive;
        bind::g_switches.addAlphaEffects = s.AddAlphaEffects;
        bind::g_switches.opaqueAlphaEffects = s.OpaqueAlphaEffects;
        bind::g_switches.firstSetEffects = s.FirstSetEffects;
        bind::g_switches.newerLightAttenuation = s.NewerLightAttenuation;
        TellOpaqueRibbons();
    }

    void InstallDraws(const ModernM2RenderSettings& s, const ModernM2DepthFadeSettings& depthFade,
                      const ModernM2DiagnosticsSettings& diagnostics, bool loaded)
    {
        // Particles and ribbons of several textures (render/MultiTexture.hpp).
        if (loaded && !render::multitexture::Install())
            wxl::Log::Warn("models: the particle and ribbon draws are not all followed: particles and ribbons of several textures draw their first texture");
        TellMultiTexture();
        // Ribbons drawn as a cubic between each two edges (render/RibbonCurve.hpp), through the multi-texture link on
        // CM2SceneRender::DrawRibbon.
        if (loaded && !render::ribboncurve::Install())
            wxl::Log::Warn("models: CRibbonEmitter::Render not followed: ribbons drawn with straight chords, as the client draws them");
        render::ribboncurve::Configure(s.RibbonCurve, s.RibbonCurveSteps);
        // A projected batch's map object query made once for its box (render/DecalQueryCache.hpp).
        render::decalquery::Configure(true);
        render::decalquery::ConfigureTriangles(true);
        if (!render::decalquery::Install())
            wxl::Log::Warn("models: the projected batches' map object query not followed: every placement walked, as the client does");
        // A newer model's projected decal of three textures drawn with the mask of its shape (render/DecalMasks.hpp).
        if (loaded && !render::decalmasks::Install())
            wxl::Log::Warn("models: CM2SceneRender::DrawBatchProj not followed for the decal masks: a newer projected decal of three "
                           "textures draws with the client's pass, its mask lost");
        // The blended batches faded where they near the world's depth (render/DepthFade.hpp), any model's.
        render::depthfade::Configure(depthFade.DepthFade, depthFade.DepthFadeScale, depthFade.DepthFadeExponent, diagnostics.DepthFadeTrace.c_str());
        render::depthfade::ConfigureModels(depthFade.DepthFadeModels, depthFade.DepthFadeAttached);
        render::depthfade::Install();
        // Flat spell sheets laid over the ground's relief (render/GroundConform.hpp), through the same batch draw.
        render::groundconform::Configure(true, kGroundConformFlatness, kGroundConformReach, kGroundConformResolution);
        render::groundconform::Install();
        // A batch of three textures or more given two texture matrices, the client's programs' (render/TextureMatrices.hpp).
        render::texturematrices::Configure(true);
        render::texturematrices::ConfigureLayers(true);
        if (loaded)
            render::texturematrices::Install();
        // Particle vertices built in ordinary memory (render/ParticleScratch.hpp).
        render::particlescratch::Configure(s.ParticleScratch);
        if (!render::particlescratch::Install())
            wxl::Log::Warn("models: the particle vertex writer not followed: particles built in the device's buffer, as the client does");
        wxl::Log::Info("models: newer ribbons {}", s.RibbonEdges ? "emit at least 8 edges a life (RibbonEdges)" : "emit at their record's rate");
    }

    void InstallRuns(const ModernM2RenderSettings& s, const ModernM2DiagnosticsSettings& diagnostics)
    {
        // The world's mesh draws counted and traced, Draw(1)'s fogged batches given the scene's fog (render/LateFog.hpp).
        render::latefog::SetTrace(diagnostics.FogTrace);
        render::latefog::SetTraceModels(diagnostics.FogTraceModels.c_str());
        render::latefog::Install();
        bind::g_switches.ditherFade = true;
        wxl::Log::Info("models: opaque batches faded by their model's alpha drawn opaque, screen-door, before the fog passes");
        // Instanced doodads lit by their own point lights (render/InstanceLights.hpp), counted at their draw.
        render::instancelights::Configure(s.MapLightInstances);
        render::instancelights::ConfigureRuns(s.InstancedRuns);
        TellRuns();
        if (!render::instancelights::Install())
            wxl::Log::Warn("models: CM2SceneRender::DrawBatchDoodad not observed: the instanced runs' lights not counted");
        wxl::Log::Info("models: instanced runs {}", s.MapLightInstances ? "split by their models' point lights (MapLightInstances)"
                                                                        : "lit by their first model's point lights, as the client draws them");
        // The doodads with point lights outside the view kept animated near the camera (render/UnseenLights.hpp).
        if (render::unseenlights::Install())
            render::unseenlights::Configure(s.UnseenDoodadLights);
    }

    void InstallStats(const ModernM2DiagnosticsSettings& diagnostics)
    {
        drawstats::Install(diagnostics.DrawStats);
        scenestats::Configure(diagnostics.DrawStats);
    }

    void Configure(const ModernM2RenderSettings& s, const ModernM2DepthFadeSettings& depthFade,
                   const ModernM2DiagnosticsSettings& diagnostics)
    {
        if (render::instancelights::On() != s.MapLightInstances)
        {
            render::instancelights::Configure(s.MapLightInstances);
            wxl::Log::Info("models: instanced runs {}", s.MapLightInstances ? "split by their models' point lights (MapLightInstances)"
                                                                            : "lit by their first model's point lights, as the client draws them");
        }
        if (render::instancelights::Runs() != s.InstancedRuns)
        {
            render::instancelights::ConfigureRuns(s.InstancedRuns);
            TellRuns();
        }
        render::unseenlights::Configure(s.UnseenDoodadLights);
        render::latefog::SetTrace(diagnostics.FogTrace);
        render::latefog::SetTraceModels(diagnostics.FogTraceModels.c_str());
        render::particlescratch::Configure(s.ParticleScratch);
        render::depthfade::Configure(depthFade.DepthFade, depthFade.DepthFadeScale, depthFade.DepthFadeExponent, diagnostics.DepthFadeTrace.c_str());
        render::depthfade::ConfigureModels(depthFade.DepthFadeModels, depthFade.DepthFadeAttached);
        if (bind::g_switches.refractionParticles != s.RefractionParticles)
        {
            bind::g_switches.refractionParticles = s.RefractionParticles;
            wxl::Log::Info("models: refraction particles {}", s.RefractionParticles ? "drawn as plain particles" : "not emitted");
        }
        if (bind::g_switches.multiTextureParticles != s.MultiTextureParticles ||
            bind::g_switches.ribbonTextures != RibbonMode(s.RibbonTextures))
        {
            bind::g_switches.multiTextureParticles = s.MultiTextureParticles;
            bind::g_switches.ribbonTextures = RibbonMode(s.RibbonTextures);
            TellMultiTexture();
        }
        render::ribboncurve::Configure(s.RibbonCurve, s.RibbonCurveSteps);
        if (bind::g_switches.opaqueRibbonsAdditive != s.OpaqueRibbonsAdditive)
        {
            bind::g_switches.opaqueRibbonsAdditive = s.OpaqueRibbonsAdditive;
            TellOpaqueRibbons();
        }
        render::blendadd::Configure(s.ParticleBlendAdd, s.BlendAddRule);
        if (bind::g_switches.addAlphaEffects != s.AddAlphaEffects)
        {
            bind::g_switches.addAlphaEffects = s.AddAlphaEffects;
            wxl::Log::Info("models: a newer model's effects 4 and 6 loaded from now drawn {}",
                           s.AddAlphaEffects ? "with retail's Combiners_Mod_AddAlpha (AddAlphaEffects)"
                                             : "with the client's Mod_Add, its alpha adding the second texture's");
        }
        if (bind::g_switches.opaqueAlphaEffects != s.OpaqueAlphaEffects)
        {
            bind::g_switches.opaqueAlphaEffects = s.OpaqueAlphaEffects;
            wxl::Log::Info("models: a newer model's effect 23 loaded from now drawn {}",
                           s.OpaqueAlphaEffects ? "with retail's Combiners_Opaque_Alpha (OpaqueAlphaEffects)"
                                                : "with the client's fallback, Mod_Mod on its second coordinate set");
        }
        if (bind::g_switches.firstSetEffects != s.FirstSetEffects)
        {
            bind::g_switches.firstSetEffects = s.FirstSetEffects;
            wxl::Log::Info("models: a newer model's effects 5, 10, 14 and 29 loaded from now drawn {}",
                           s.FirstSetEffects ? "with their second texture on the first coordinate set (FirstSetEffects)"
                                             : "with their second texture on the second coordinate set, as their stand-in's");
        }
        if (bind::g_switches.newerLightAttenuation != s.NewerLightAttenuation)
        {
            bind::g_switches.newerLightAttenuation = s.NewerLightAttenuation;
            wxl::Log::Info("models: a newer model's point lights reach {}",
                           s.NewerLightAttenuation ? "as far as their file says, 1 / (1 + (d / m)^2), m the middle of its attenuation start and end (NewerLightAttenuation; curve not confirmed)"
                                                   : "as the client's, 1 / (0.7 d + 0.03 d^2), whatever their file says");
        }
        if (bind::g_switches.ribbonEdges != s.RibbonEdges)
        {
            bind::g_switches.ribbonEdges = s.RibbonEdges;
            wxl::Log::Info("models: newer ribbons loaded from now {}",
                           s.RibbonEdges ? "emit at least 8 edges a life" : "emit at their record's rate");
        }
        if (bind::g_switches.hideFadeEffects == s.HideFadeEffects)
            return;
        bind::g_switches.hideFadeEffects = s.HideFadeEffects;
        wxl::Log::Info("models: edge-fade and depth-fade batches {}", s.HideFadeEffects ? "not drawn" : "drawn with the client's fallback");
    }
}
