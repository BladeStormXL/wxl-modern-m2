// SPDX-License-Identifier: GPL-3.0-or-later
// The client's model functions replaced whole by the native ones, or wrapped by them, group by group (low_level).

#include "native/Install.hpp"

#include "bind/Newer.hpp"
#include "native/HitTestGuard.hpp"
#include "native/NativeSettings.hpp"
#include "native/Natives.hpp"
#include "native/Skeletons.hpp"

#include "wxl/Hook.hpp"
#include "wxl/Log.hpp"
#include "wxl/offsets/CM2Model.hpp"
#include "wxl/offsets/CM2Scene.hpp"
#include "wxl/offsets/CM2Shared.hpp"
#include "wxl/offsets/free/M.hpp"

#include <string>

namespace wxl_modern_m2::native
{
    namespace
    {
        /// ProjectedDecals as the switch holds it: 0 to 2.
        uint8_t DecalMode(int v) { return static_cast<uint8_t>(v < 0 ? 0 : v > 2 ? 2 : v); }

        void TellDecals()
        {
            const uint8_t mode = bind::g_switches.projectedDecals;
            wxl::Log::Info("models: newer models' projected decals {} (ProjectedDecals {})",
                           mode == 0   ? "not drawn"
                           : mode == 1 ? "drawn as their quad, where it lies"
                                       : "projected straight down onto the terrain and map objects under them by the client's projected-texture pass",
                           mode);
        }

        template <class H, class F>
        bool Replace(H& hook, const char* name, uintptr_t address, F* with)
        {
            if (hook.Attach(name, address, with))
                return true;
            wxl::Log::Warn("{}: not replaced", name);
            return false;
        }
        /// A wrapper laid over the client's function, which it calls through `link`: the core writes the next link of the
        /// chain there and keeps it up to date whenever the chain changes.
        template <class F>
        bool Wrap(const char* name, uintptr_t address, F* with, F*& link)
        {
            if (wxl::AttachLink(name, address, with, link))
                return true;
            wxl::Log::Warn("{}: not wrapped", name);
            return false;
        }
        // Each replacement is the whole function: its hook's next link is never called. A wrapper has no hook object: it
        // calls the client's function through its field of native::g_original, which the core keeps up to date (the load
        // and the parse do for the client's own models).
        wxl::Hook<decltype(&native::CM2Shared_InitializeSkinProfile)> g_initializeSkin;
        wxl::Hook<decltype(&native::CM2Shared_GetEffect_00836C90)> g_batchEffect;
        wxl::Hook<decltype(&native::CM2Shared_GetEffect_00836600)> g_countEffect;
        wxl::Hook<decltype(&native::CM2Model_InitializeLoaded)> g_initializeLoaded;
        wxl::Hook<decltype(&native::CM2Model_AnimateMT)> g_animateMT;
        wxl::Hook<decltype(&native::CM2Model_AnimateST)> g_animateST;
        wxl::Hook<decltype(&native::CM2Model_AnimateParticlesMT)> g_animateParticlesMT;
        wxl::Hook<decltype(&native::CM2Model_AnimateParticleST)> g_animateParticleST;
        wxl::Hook<decltype(&native::CM2Scene_Animate)> g_sceneAnimate;
        wxl::Hook<decltype(&native::CM2Model_ReplaceTexture)> g_replaceTexture;
        wxl::Hook<decltype(&native::CM2Model_ReplaceParticleColor)> g_replaceParticleColor;
        wxl::Hook<decltype(&native::CM2Model_GetNumGeometryBatches)> g_geometryBatches;
        wxl::Hook<decltype(&native::CM2Model_GetNumCombinableDoodadBatches)> g_combinableBatches;
        wxl::Hook<decltype(&native::CM2Model_GetNumPrimitives)> g_primitives;
        wxl::Hook<decltype(&native::CM2Model_GatherModelBatchesShadowMap)> g_shadowBatches;
        wxl::Hook<decltype(&native::CM2Model_RenderBatchShadowMap)> g_shadowBatchRender;
        wxl::Hook<decltype(&native::CM2Model_SetGeometryVisible)> g_geometryVisible;

        /// The record group: every reader of particles and cameras (CM2Scene::Animate, which also reads the
        /// merged-layer mark, goes in with the load group), and the blend times, or none of them.
        bool InstallRecords()
        {
            namespace off = wxl::offsets;
            return Replace(g_initializeLoaded, "CM2Model::InitializeLoaded", off::CM2Model::InitializeLoaded, &native::CM2Model_InitializeLoaded) &&
                   Replace(g_animateMT, "CM2Model::AnimateMT", off::CM2Model::AnimateMT, &native::CM2Model_AnimateMT) &&
                   Replace(g_animateST, "CM2Model::AnimateST", off::CM2Model::AnimateST, &native::CM2Model_AnimateST) &&
                   Replace(g_animateParticlesMT, "CM2Model::AnimateParticlesMT", off::CM2Model::AnimateParticlesMT,
                           &native::CM2Model_AnimateParticlesMT) &&
                   Replace(g_animateParticleST, "CM2Model::AnimateParticleST", off::CM2Model::AnimateParticleST,
                           &native::CM2Model_AnimateParticleST) &&
                   Replace(g_replaceTexture, "CM2Model::ReplaceTexture", off::CM2Model::ReplaceTexture, &native::CM2Model_ReplaceTexture) &&
                   Replace(g_replaceParticleColor, "CM2Model::ReplaceParticleColor", off::CM2Model::ReplaceParticleColor,
                           &native::CM2Model_ReplaceParticleColor) &&
                   Wrap("CM2Model::SetPrimaryBoneSequence", off::CM2Model::SetPrimaryBoneSequence, &native::CM2Model_SetPrimaryBoneSequence,
                        g_original.setPrimaryBoneSequence);
        }
    }

    bool Install(const ModernM2NativeSettings& s)
    {
        namespace off = wxl::offsets;
        bind::g_switches.projectedDecals = DecalMode(s.ProjectedDecals);
        TellDecals();
        bind::g_switches.emitterGuard = s.EmitterGuard;
        bind::SetHiddenModels(s.HideModels.c_str());
        bind::g_switches.splitPalettes = s.SplitPalettes;
        // The record readers go in first: a newer model with particles or cameras loads only once they are in.
        bind::g_switches.records = InstallRecords();
        if (!bind::g_switches.records)
            wxl::Log::Warn("models: the record readers are not all in: newer models with particles or cameras stay unread");
        // The load group goes together: a model the native load reads is only freed, parsed and drawn by natives.
        const bool all =
            Wrap("CM2Shared::~CM2Shared", off::CM2Shared::CancelAllDeferredSequences::CM2Shared::dtor, &native::CM2Shared_dtor,
                 g_original.sharedDtor) &&
            Wrap("CM2Shared::FinishLoading", off::CM2Shared::FinishLoading, &native::CM2Shared_FinishLoading, g_original.finishLoading) &&
            Wrap("CM2Shared::Initialize", off::CM2Shared::Initialize, &native::CM2Shared_Initialize, g_original.initialize) &&
            Wrap("MakeSkinFileName", off::MakeSkinFileName, &native::MakeSkinFileName, g_original.makeSkinFileName) &&
            Replace(g_initializeSkin, "CM2Shared::InitializeSkinProfile", off::CM2Shared::InitializeSkinProfile,
                    &native::CM2Shared_InitializeSkinProfile) &&
            Wrap("CM2Shared::SubstituteSimpleShaders", off::CM2Shared::SubstituteSimpleShaders, &native::CM2Shared_SubstituteSimpleShaders,
                 g_original.substituteSimpleShaders) &&
            Replace(g_batchEffect, "CM2Shared::GetEffect (batch)", off::CM2Shared::GetEffect_836C90, &native::CM2Shared_GetEffect_00836C90) &&
            Replace(g_countEffect, "CM2Shared::GetEffect (count)", off::CM2Shared::GetEffect, &native::CM2Shared_GetEffect_00836600) &&
            // Every reader of the merged-layer mark: a newer model's effect 0 drawn, counted and shadowed.
            Replace(g_sceneAnimate, "CM2Scene::Animate", off::CM2Scene::Animate, &native::CM2Scene_Animate) &&
            Replace(g_geometryBatches, "CM2Model::GetNumGeometryBatches", off::CM2Model::GetNumGeometryBatches,
                    &native::CM2Model_GetNumGeometryBatches) &&
            Replace(g_combinableBatches, "CM2Model::GetNumCombinableDoodadBatches", off::CM2Model::GetNumCombinableDoodadBatches,
                    &native::CM2Model_GetNumCombinableDoodadBatches) &&
            Replace(g_primitives, "CM2Model::GetNumPrimitives", off::CM2Model::GetNumPrimitives, &native::CM2Model_GetNumPrimitives) &&
            Replace(g_shadowBatches, "CM2Model::GatherModelBatchesShadowMap", off::CM2Model::GatherModelBatchesShadowMap,
                    &native::CM2Model_GatherModelBatchesShadowMap) &&
            Replace(g_shadowBatchRender, "CM2Model::RenderBatchShadowMap", off::CM2Model::RenderBatchShadowMap,
                    &native::CM2Model_RenderBatchShadowMap);
        // Skeleton files (SKID) read with their model; streamed sequences' key files (.anim) named by AFID through the
        // wrapper of the client's name function and parsed from their chunks through the native of its sequence parse
        // (or neither: such models refused).
        bind::g_switches.skeletons = true;
        bind::g_switches.streamedSequences =
            all &&
            Wrap("MakeAnimFileName", off::MakeAnimFileName, &native::MakeAnimFileName, g_original.makeAnimFileName) &&
            Wrap("CM2Shared::FinishLoadingLowPrioritySequence", off::CM2Shared::FinishLoadingLowPrioritySequence,
                 &native::CM2Shared_FinishLoadingLowPrioritySequence, g_original.finishSequence);
        bind::g_switches.skeletonParents = s.SkeletonParents;
        bind::g_switches.skeletonParentPivots = s.SkeletonParentPivots;
        wxl::Log::Info("models: chunked models' skeleton files (SKID) {}; their streamed sequences (.anim by AFID) {}; a "
                       "skeleton's parent (SKPD) {}",
                       bind::g_switches.skeletons ? "read with them (Skeletons)" : "not read: such models are not loaded",
                       bind::g_switches.streamedSequences ? "read when first played (StreamedSequences)" : "not read: such models are not loaded",
                       bind::g_switches.skeletonParents
                           ? "read with it, the sequences its skeleton leaves to it played on the parent's keys (SkeletonParents)"
                           : "not read: such a model plays its own skeleton's sequences alone");
        return all;
    }

    bool InstallLoad(bool loadGroup)
    {
        namespace off = wxl::offsets;
        // A newer section's geoset id read as its 16 low bits, before any newer model loads.
        const bool geosets = loadGroup && Replace(g_geometryVisible, "CM2Model::SetGeometryVisible", off::CM2Model::SetGeometryVisible,
                                                  &native::CM2Model_SetGeometryVisible);
        // The load last: no newer model is read unless everything that handles one is in.
        return loadGroup && geosets && Wrap("CM2Shared::Load", off::CM2Shared::Load, &native::CM2Shared_Load, g_original.load);
    }

    void TellLoad(bool loaded)
    {
        if (loaded)
            wxl::Log::Info("models: chunked models (MD21, 272-274) read natively");
        else
            wxl::Log::Warn("models: the native model load is not in: chunked models stay unread");
    }

    void Configure(const ModernM2NativeSettings& s)
    {
        SetHitTestGuard(s.HitTestGuard);
        if (bind::g_switches.emitterGuard != s.EmitterGuard)
        {
            bind::g_switches.emitterGuard = s.EmitterGuard;
            wxl::Log::Info("models: particles without an emitter {}", s.EmitterGuard ? "left out and logged (EmitterGuard)" : "read as the client does");
        }
        if (bind::g_switches.projectedDecals != DecalMode(s.ProjectedDecals))
        {
            bind::g_switches.projectedDecals = DecalMode(s.ProjectedDecals);
            TellDecals();
        }
        static std::string s_hidden;
        if (s_hidden != s.HideModels)
        {
            s_hidden = s.HideModels;
            bind::SetHiddenModels(s_hidden.c_str());
            if (s_hidden.empty())
                wxl::Log::Info("models: HideModels empty: every model drawn");
        }
    }
}
