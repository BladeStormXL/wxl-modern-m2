// SPDX-License-Identifier: GPL-3.0-or-later
// What the units of CM2Model_InitializeLoaded share: the client functions it calls through their Wow.exe entry points
// (thiscall ones as __fastcall with an unused edx), the allocator's labels, and the steps that fill the zones of a
// model's instance block (CM2Model_InitializeLoadedRecords.cpp: bones to cameras; CM2Model_InitializeLoadedExtras.cpp:
// ribbons and particles).

#pragma once

#include "client/Types.hpp"

#include "wxl/offsets/CM2Light.hpp"
#include "wxl/offsets/CM2Model.hpp"
#include "wxl/offsets/CParticleEmitter2.hpp"
#include "wxl/offsets/CRibbonEmitter.hpp"
#include "wxl/offsets/SIMD.hpp"
#include "wxl/offsets/TSFixedArray.hpp"
#include "wxl/offsets/free/C.hpp"
#include "wxl/offsets/free/G.hpp"
#include "wxl/offsets/free/H.hpp"
#include "wxl/offsets/free/O.hpp"
#include "wxl/offsets/free/S.hpp"

// The SDK headers of the classes below that no other unit of this repository includes yet (named after the pattern of
// wxl/offsets/M2ModelOptGeo.hpp and wxl/offsets/TSFixedArray.hpp).
#include "wxl/offsets/CPlaneParticleEmitter.hpp"
#include "wxl/offsets/CSphereParticleEmitter.hpp"
#include "wxl/offsets/CSplineParticleEmitter.hpp"
#include "wxl/offsets/M2ModelBone.hpp"
#include "wxl/offsets/M2ModelLight.hpp"
#include "wxl/offsets/M2ModelParticle.hpp"
#include "wxl/offsets/TSGrowableArray.hpp"
#include "wxl/offsets/crt.hpp"

#include <cstdint>
#include <cstring>

namespace wxl_modern_m2::native::loaded
{
    namespace off = ::wxl::offsets;

    /// The file name and lines the client's allocators are given for a model's block and its two matrix arrays.
    inline constexpr const char* kAllocFile = ".\\M2Model.cpp";
    inline constexpr int32_t kBlockLine = 0x341;
    inline constexpr int32_t kBoneMatricesLine = 0x352;
    inline constexpr int32_t kTextureMatricesLine = 0x3AC;

    /// CM2Model::m_fFlags bits this function reads or writes.
    inline constexpr uint32_t kInitialized = 0x1;
    inline constexpr uint32_t kLoadPending = 0x2;
    inline constexpr uint32_t kInstanced = 0x10;
    inline constexpr uint32_t kInitializing = 0x800;
    inline constexpr uint32_t kStill = 0x1000;
    inline constexpr uint32_t kKeptAtRoot = 0x40000;
    inline constexpr uint32_t kSequenceEvents = 0x400000;

    /// CM2Shared::m_flags: the MD20 block parsed, the skin loaded.
    inline constexpr uint32_t kSharedReady = 0x3;

    /// The emitter kinds of a particle record (M2Particle::m_emitterType) and the room each takes in the block: the
    /// client's three, and the newer bone emitter (native/BoneParticleEmitter.cpp: a plane emitter, its owner, its index).
    inline constexpr uint8_t kPlane = 1, kSphere = 2, kSpline = 3, kBone = 4;
    inline constexpr uint32_t kPlaneSize = 0x244, kSphereSize = 0x248, kSplineSize = 0x40C, kBoneSize = 0x24C;
    inline constexpr uint32_t kRibbonEmitterSize = 0x180;

    static_assert(sizeof(client::M2ModelBone) == 0xAC);
    static_assert(sizeof(client::M2ModelLight) == 0xD4);
    static_assert(sizeof(client::M2ModelCamera) == 0x38);
    static_assert(sizeof(client::M2ModelColor) == 0x20);
    static_assert(sizeof(client::M2ModelTrack_float) == 0xC);
    static_assert(sizeof(client::M2ModelTrack_unsignedchar) == 0xC);
    static_assert(sizeof(client::M2ModelTextureTransform) == 0x40);
    static_assert(sizeof(client::M2ModelRibbon) == 0x50);
    static_assert(sizeof(client::M2ModelParticle) == 0x88);
    static_assert(sizeof(client::CRibbonEmitter) == kRibbonEmitterSize);
    static_assert(sizeof(client::CPlaneParticleEmitter) == kPlaneSize);
    static_assert(sizeof(client::CSphereParticleEmitter) == kSphereSize);
    static_assert(sizeof(client::CSplineParticleEmitter) == kSplineSize);
    static_assert(sizeof(client::M2Light) == 0x9C);
    static_assert(sizeof(client::CM2ModelCall) == 0x50);

    /// The client's functions, called at their entry points (so through any native laid over them).
    namespace stock
    {
        using namespace client;

        // Memory and handles.
        inline const auto SMemAlloc = reinterpret_cast<void*(__stdcall*)(size_t, const char*, int32_t, uint32_t)>(off::SMemAlloc);
        inline const auto SMemFree = reinterpret_cast<int32_t(__stdcall*)(void*, const char*, int32_t, uint32_t)>(off::SMemFree);
        inline const auto AllocA16 = reinterpret_cast<void*(__cdecl*)(uint32_t, const char*, int32_t)>(off::SIMD::AllocA16);
        inline const auto HandleDuplicate = reinterpret_cast<CTexture*(__cdecl*)(CTexture*)>(off::HandleDuplicate);
        inline const auto HandleClose = reinterpret_cast<void(__cdecl*)(HOBJECT__*)>(off::HandleClose);
        inline const auto ObjectFree = reinterpret_cast<void(__cdecl*)(uint32_t, uint32_t)>(off::ObjectFree);
        /// The global that points to the model pool (CM2ModelHeap: its heap id).
        inline CM2ModelHeap* ModelPool() { return *reinterpret_cast<CM2ModelHeap* const*>(off::g_modelPool); }

        // The model.
        inline const auto ModelDtor = reinterpret_cast<void(__fastcall*)(CM2Model*, void*)>(off::CM2Model::dtor);
        inline const auto DetachFromParent = reinterpret_cast<void(__fastcall*)(CM2Model*, void*)>(off::CM2Model::DetachFromParent);
        inline const auto SequenceFallbackById =
            reinterpret_cast<M2SequenceFallback*(__fastcall*)(CM2Model*, void*, M2SequenceFallback*, uint32_t)>(off::CM2Model::SequenceFallbackById);
        inline const auto HasSequence = reinterpret_cast<int32_t(__fastcall*)(CM2Model*, void*, M2Data*, uint32_t)>(off::CM2Model::HasSequence);
        inline const auto SetBoneSequence =
            reinterpret_cast<void(__fastcall*)(CM2Model*, void*, uint32_t, uint32_t, uint32_t, uint32_t, float, uint32_t, uint32_t)>(
                off::CM2Model::SetBoneSequence);
        inline const auto UpdateLoaded = reinterpret_cast<void(__fastcall*)(CM2Model*, void*)>(off::CM2Model::UpdateLoaded);

        // The deferred calls' targets.
        inline const auto ReplaceTexture = reinterpret_cast<void(__fastcall*)(CM2Model*, void*, uint32_t, CTexture*)>(off::CM2Model::ReplaceTexture);
        inline const auto SetGeometryVisible =
            reinterpret_cast<void(__fastcall*)(CM2Model*, void*, uint32_t, uint32_t, int32_t)>(off::CM2Model::SetGeometryVisible);
        inline const auto SetGeosetVisibilityRange =
            reinterpret_cast<void(__fastcall*)(CM2Model*, void*, uint32_t, uint32_t, uint32_t)>(off::CM2Model::SetGeosetVisibilityRange);
        inline const auto OptimizeVisibleGeometry = reinterpret_cast<void(__fastcall*)(CM2Model*, void*)>(off::CM2Model::OptimizeVisibleGeometry);
        inline const auto SetBoneFlags = reinterpret_cast<void(__fastcall*)(CM2Model*, void*, uint32_t, uint32_t, uint32_t)>(off::CM2Model::SetBoneFlags);
        inline const auto UnsetBoneSequence =
            reinterpret_cast<void(__fastcall*)(CM2Model*, void*, uint32_t, uint32_t, uint32_t)>(off::CM2Model::UnsetBoneSequence);
        inline const auto SetBoneSequenceTime = reinterpret_cast<void(__fastcall*)(CM2Model*, void*, uint32_t, uint32_t)>(off::CM2Model::SetBoneSequenceTime);
        inline const auto SetBoneSequenceSpeed = reinterpret_cast<void(__fastcall*)(CM2Model*, void*, uint32_t, float)>(off::CM2Model::SetBoneSequenceSpeed);
        inline const auto SetBoneProceduralTransform =
            reinterpret_cast<void(__fastcall*)(CM2Model*, void*, uint32_t, const C44Matrix*)>(off::CM2Model::SetBoneProceduralTransform);
        inline const auto SetLightEnabled = reinterpret_cast<void(__fastcall*)(CM2Model*, void*, uint32_t, uint32_t)>(off::CM2Model::SetLightEnabled);
        inline const auto ReplaceParticleColor =
            reinterpret_cast<void(__fastcall*)(CM2Model*, void*, uint32_t, CImVector, CImVector, CImVector)>(off::CM2Model::ReplaceParticleColor);
        inline const auto SetEmittersEnabled = reinterpret_cast<void(__fastcall*)(CM2Model*, void*, uint32_t)>(off::CM2Model::SetEmittersEnabled);
        inline const auto SetRibbonsEnabled = reinterpret_cast<void(__fastcall*)(CM2Model*, void*, uint32_t)>(off::CM2Model::SetRibbonsEnabled);
        inline const auto LoadSequence = reinterpret_cast<void(__fastcall*)(CM2Model*, void*, uint32_t)>(off::CM2Model::LoadSequence);

        // Bones, lights and cameras.
        inline const auto BoneCtor = reinterpret_cast<void(__fastcall*)(M2ModelBone*, void*)>(off::M2ModelBone::ctor);
        inline const auto LightCtor = reinterpret_cast<void(__fastcall*)(M2ModelLight*, void*)>(off::M2ModelLight::ctor);
        inline const auto LightInitialize = reinterpret_cast<void(__fastcall*)(CM2Light*, void*, CM2Scene*)>(off::CM2Light::Initialize);
        inline const auto SetLightType = reinterpret_cast<void(__fastcall*)(CM2Light*, void*, uint32_t)>(off::CM2Light::SetLightType);
        inline const auto CameraCreate = reinterpret_cast<CCamera*(__cdecl*)()>(off::CameraCreate);
        inline const auto CameraSetFloat = reinterpret_cast<void(__cdecl*)(CCamera*, int32_t, float)>(off::CameraSetFloat);

        // Ribbons.
        inline const auto RibbonCtor = reinterpret_cast<void(__fastcall*)(CRibbonEmitter*, void*)>(off::CRibbonEmitter::ctor);
        inline const auto RibbonInitialize = reinterpret_cast<void(__fastcall*)(
            CRibbonEmitter*, void*, float, float, const CImVector*, TSGrowableArray_CTexture_ptr*, TSGrowableArray_CRibbonMat*,
            TSGrowableArray_unsignedint*, const CAaRect*, uint32_t, uint32_t)>(off::CRibbonEmitter::Initialize);
        inline const auto RibbonSetGravity = reinterpret_cast<void(__fastcall*)(CRibbonEmitter*, void*, float)>(off::CRibbonEmitter::SetGravity);
        inline const auto RibbonSetDataEnabled = reinterpret_cast<void(__fastcall*)(CRibbonEmitter*, void*, int32_t)>(off::CRibbonEmitter::SetDataEnabled);
        inline const auto RibbonMatSetCount =
            reinterpret_cast<void(__fastcall*)(TSGrowableArray_CRibbonMat*, void*, uint32_t)>(off::TSGrowableArray_CRibbonMat::SetCount);
        inline const auto TexturesRealloc =
            reinterpret_cast<void(__fastcall*)(TSGrowableArray_CTexture_ptr*, void*, uint32_t)>(off::TSFixedArray_T::ReallocData_6169A0);
        inline const auto TypesRealloc =
            reinterpret_cast<void(__fastcall*)(TSGrowableArray_unsignedint*, void*, uint32_t)>(off::TSFixedArray_unsigned_int::ReallocData);
        inline const auto AtExit = reinterpret_cast<int32_t(__cdecl*)(void(__cdecl*)())>(off::crt::atexit);

        // Particles.
        inline const auto ParticleCtor = reinterpret_cast<void(__fastcall*)(M2ModelParticle*, void*)>(off::M2ModelParticle::ctor);
        inline const auto PlaneCtor = reinterpret_cast<void(__fastcall*)(CParticleEmitter2*, void*)>(off::CPlaneParticleEmitter::ctor);
        inline const auto SphereCtor = reinterpret_cast<void(__fastcall*)(CParticleEmitter2*, void*)>(off::CSphereParticleEmitter::ctor);
        inline const auto SplineCtor = reinterpret_cast<void(__fastcall*)(CParticleEmitter2*, void*)>(off::CSplineParticleEmitter::ctor);
        inline const auto SetSpline = reinterpret_cast<void(__fastcall*)(CParticleEmitter2*, void*, const C3Vector*, uint32_t)>(off::CSplineParticleEmitter::SetSpline);
        inline const auto SetZsource = reinterpret_cast<void(__fastcall*)(CParticleEmitter2*, void*, float)>(off::CParticleEmitter2::SetZsource);
        inline const auto SetParticleStyle =
            reinterpret_cast<void(__fastcall*)(CParticleEmitter2*, void*, uint32_t, uint32_t, float, uint32_t)>(off::CParticleEmitter2::SetParticleStyle);
        inline const auto SetTextureDimensions =
            reinterpret_cast<void(__fastcall*)(CParticleEmitter2*, void*, uint32_t, uint32_t)>(off::CParticleEmitter2::SetTextureDimensions);
        inline const auto SetChooseRandomTexture =
            reinterpret_cast<void(__fastcall*)(CParticleEmitter2*, void*, uint32_t)>(off::CParticleEmitter2::SetChooseRandomTexture);
        inline const auto SetMaterial =
            reinterpret_cast<void(__fastcall*)(CParticleEmitter2*, void*, const CParticleMat*, CTexture*)>(off::CParticleEmitter2::SetMaterial);
        inline const auto GetReplacementColors = reinterpret_cast<void(__fastcall*)(CParticleEmitter2*, void*, CImVector*, CImVector*, CImVector*)>(
            off::CParticleEmitter2::GetReplacementColors);
        inline const auto SetParticleColors = reinterpret_cast<void(__fastcall*)(CParticleEmitter2*, void*, const CImVector*, const CImVector*,
                                                                                 const CImVector*)>(off::CParticleEmitter2::SetParticleColors);
        inline const auto SetTwinkleScale = reinterpret_cast<void(__fastcall*)(CParticleEmitter2*, void*, const CRange*)>(off::CParticleEmitter2::SetTwinkleScale);
        inline const auto SetFollowParams =
            reinterpret_cast<void(__fastcall*)(CParticleEmitter2*, void*, float, float, float, float)>(off::CParticleEmitter2::SetFollowParams);
        inline const auto SetModel = reinterpret_cast<void(__fastcall*)(CParticleEmitter2*, void*, CM2Scene*, const char*)>(off::CParticleEmitter2::SetModel);
        inline const auto CreateChildEmitters = reinterpret_cast<void(__fastcall*)(CParticleEmitter2*, void*, CM2Scene*, const char*)>(
            off::CParticleEmitter2::CreateChildEmittersFromModel);
        inline const auto DetermineIfSimple = reinterpret_cast<void(__fastcall*)(CParticleEmitter2*, void*)>(off::CParticleEmitter2::DetermineIfSimple);
    }

    /// The room a particle record's emitter takes in the block. A kind neither the client nor retail knows takes a plane
    /// emitter's (the client gives it none, then writes through the missing emitter).
    inline uint32_t EmitterSize(uint8_t kind)
    {
        switch (kind)
        {
        case kSphere: return kSphereSize;
        case kSpline: return kSplineSize;
        case kBone: return kBoneSize;
        default: return kPlaneSize;
        }
    }

    /// The float at `from` copied into `to` bit for bit. No float travels through a return value: the x86 convention
    /// hands it back on the x87 stack, where a signalling NaN would turn quiet.
    inline void CopyFloat(float& to, const void* from) { std::memcpy(&to, from, sizeof to); }

    /// The records filled in their zones in three steps, each zone's pointer set just before its step (a zone of count 0
    /// skipped): the bones and their matrices; the loops, skin sections, colours, textures, texture weights and
    /// transforms and the transforms' matrices; the attachments, lights and cameras. The first two give false when their
    /// matrix array could not be allocated (what was filled before stays, the later zones' pointers are not set).
    bool FillBoneRecords(client::CM2Model* self);
    bool FillTrackRecords(client::CM2Model* self);
    void FillOtherRecords(client::CM2Model* self);

    /// The ribbons' states and their emitters (built from `room`, 0x180 bytes each); the particles' states and their
    /// emitters (built from `room`, each the size of its kind, packed in particle order).
    void FillRibbons(client::CM2Model* self, uint8_t* room);
    void FillParticles(client::CM2Model* self, uint8_t* room);

    /// Makes the plane emitter just built at `e` (kBoneSize bytes) the bone emitter of particle record `index` of
    /// `self`: its virtual table and what follows it. False, the emitter left a plane, when its table is not the plane
    /// table the first bone emitter was made from (logged once).
    bool MakeBoneEmitter(client::CM2Model* self, client::CParticleEmitter2* e, uint32_t index);
}
