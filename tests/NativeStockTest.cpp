// SPDX-License-Identifier: GPL-3.0-or-later
// The native model functions beside Wow.exe's own, through Wow.exe's entry points (each native laid over its
// function): load and parse, textures, skin and key file names, skin set-up and effects, a bone's primary sequence, the batch
// readers, a unit's fades, the device's bone budget, the effect choices and the shadow batch draw. The client's
// models must give Wow.exe's results byte for byte; newer models (WXL_NEWER_MODELS, folders separated by ';' or '|') must load,
// relocate only pointer fields, keep their memory budget, and set up their skins.

#include "StockImage.hpp"
#include "Check.hpp"
#include "client/Types.hpp"

#include "bind/FileNames.hpp"
#include "bind/ModelExtras.hpp"
#include "bind/ModelSide.hpp"
#include "bind/Skeleton.hpp"
#include "format/Walk.hpp"
#include "native/DeviceBones.hpp"
#include "native/Natives.hpp"
#include "native/CM2Model_InitializeLoaded.hpp"
#include "format/Records.hpp"
#include "bind/Records.hpp"
#include "character/items/ItemCollections.hpp"
#include "character/looks/CharacterGeosets.hpp"
#include "character/looks/FaceBones.hpp"
#include "character/looks/SkinnedModels.hpp"
#include "character/sheet/SheetCompose.hpp"
#include "character/sheet/SkinSheet.hpp"
#include "character/sheet/SpawnFade.hpp"
#include "diagnostics/RibbonTrace.hpp"
#include "native/Skeletons.hpp"
#include "physics/Physics.hpp"
#include "bind/Newer.hpp"
#include "format/Newer.hpp"
#include "lod/Config.hpp"
#include "lod/FadeSource.hpp"
#include "lod/LodSettings.hpp"
#include "render/EdgeFade.hpp"
#include "render/InstanceLights.hpp"
#include "render/LightAttenuation.hpp"
#include "render/Programs.hpp"
#include "render/BlendModes.hpp"
#include "render/particles/BoneGenerator.hpp"
#include "SplitCheck.hpp"
#include "wxl/abi/Fdid.h"
#include "wxl/corpus/Corpus.hpp"
#include "wxl/offsets/AsyncFile.hpp"
#include "wxl/offsets/CCharacterComponent.hpp"
#include "wxl/offsets/CGxDevice.hpp"
#include "wxl/offsets/CGxTexFlags.hpp"
#include "wxl/offsets/CM2Light.hpp"
#include "wxl/offsets/CM2Model.hpp"
#include "wxl/offsets/CM2Scene.hpp"
#include "wxl/offsets/CM2Shared.hpp"
#include "wxl/offsets/CParticleEmitter2.hpp"
#include "wxl/offsets/CRibbonEmitter.hpp"
#include "wxl/offsets/CShaderEffect.hpp"
#include "wxl/offsets/CShaderEffectManager.hpp"
#include "wxl/offsets/CharSectionsRec.hpp"
#include "wxl/offsets/ItemDisplayInfoRec.hpp"
#include "wxl/offsets/SFile.hpp"
#include "wxl/offsets/SIMD.hpp"
#include "wxl/offsets/TSFixedArray.hpp"
#include "wxl/offsets/World.hpp"
#include "wxl/offsets/WowClientDB.hpp"
#include "wxl/offsets/WowClientDB_RLE.hpp"
#include "wxl/offsets/free/A.hpp"
#include "wxl/offsets/free/C.hpp"
#include "wxl/offsets/free/G.hpp"
#include "wxl/offsets/free/H.hpp"
#include "wxl/offsets/free/M.hpp"
#include "wxl/offsets/free/S.hpp"
#include "wxl/offsets/free/T.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <float.h>
#include <limits>
#include <map>
#include <set>
#include <memory>
#include <new>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
    namespace stock = wxl::stock;
    namespace off = wxl::offsets;
    using namespace wxl_modern_m2::client;
    using stock::Check;

#include "NativeStockRelays.inl"
#include "NativeStockHarness.inl"
#include "NativeStockParsedModel.inl"
#include "NativeStockFileNames.inl"
#include "NativeStockClientModel.inl"
#include "NativeStockSkeleton.inl"
#include "NativeStockLooks.inl"
#include "NativeStockGeosets.inl"
#include "NativeStockRaceComponent.inl"
#include "NativeStockSkinSheet.inl"
#include "NativeStockNewerModel.inl"
#include "NativeStockSkinProfile.inl"
#include "NativeStockParticles.inl"
#include "NativeStockParticleReplace.inl"
#include "NativeStockParticleAnimate.inl"
#include "NativeStockAnimateMT.inl"
#include "NativeStockAnimateMTCases.inl"
#include "NativeStockNewerCameras.inl"
#include "NativeStockAnimateST.inl"
#include "NativeStockBoneSequence.inl"
#include "NativeStockLoad.inl"
#include "NativeStockBatchReaders.inl"
#include "NativeStockUnitFades.inl"
#include "NativeStockDeviceBones.inl"
#include "NativeStockScene.inl"
#include "NativeStockEffects.inl"
#include "NativeStockShadowBatch.inl"
#include "NativeStockShadowBinds.inl"
#include "NativeStockGeometryVisible.inl"
#include "NativeStockGeosPrep.inl"
#include "NativeStockInitLoaded.inl"
#include "NativeStockInitLoadedCases.inl"
}

int main(int argc, char** argv)
{
    const char* exe = stock::ExePath(argc, argv);
    if (!exe)
    {
        std::printf("no Wow.exe (WXL_WOW_EXE): skipped\n");
        return stock::kSkipped;
    }
    std::string why;
    if (!stock::Map(exe, why))
    {
        std::printf("FAIL %s\n", why.c_str());
        return 1;
    }
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    {
        // The stand-ins are programs the client names itself: each name is a string of Wow.exe.
        const std::vector<uint8_t> image = ReadAll(exe);
        const std::string bytes(image.begin(), image.end());
        bool all = !image.empty();
        for (uint32_t id = 0; id < 64; ++id)
        {
            wxl_modern_m2::format::StandIn standIn{};
            if (wxl_modern_m2::format::StandInFor(id, standIn))
                all = all && bytes.find(std::string(standIn.vertex) + '\0') != std::string::npos &&
                      bytes.find(std::string(standIn.pixel) + '\0') != std::string::npos;
        }
        Check(all, "every stand-in vertex and pixel program is one Wow.exe names");
    }
    StubLayers();
    stock::Stub(off::CM2Shared::Initialize, reinterpret_cast<const void*>(&InitializeStub));
    wxl_modern_m2::bind::UseNames(&kNames);
    auto cacheMemory = std::make_unique<uint8_t[]>(sizeof(CM2Cache));
    std::memset(cacheMemory.get(), 0, sizeof(CM2Cache));
    auto* cache = reinterpret_cast<CM2Cache*>(cacheMemory.get());
    g_cache = cache;
    cache->m_flags = 8; // shaders: effects, no vertex rebuild

    FileNames();
    MadeUpModels(cache);
    ParticleReaders();
    ModelAnimateTests();
    NewerCameraTests();
    ModelAnimateSTTests();
    LoadEdges(cache);
    SkinProfiles(cache);
    ClientSequenceKeys(cache);
    NewerSequenceKeys(cache);
    PrimaryBoneSequences();
    SkinSheetUpload();
    BatchReaders();
    UnitFades();
    DeviceBonesTests(cache);
    EffectChoices();
    ShadowBatches(cache);
    GeometryVisibleTests();
    GeosPrepTests();
    InitializeLoadedTests();

    if (const char* dir = std::getenv("WXL_STOCK_MODELS"); dir && *dir)
    {
        ClientModels(cache, dir);
        ClientSequenceFiles(cache, dir);
        ClientScenes(cache, dir);
    }
    if (const char* dir = std::getenv("WXL_NEWER_MODELS"); dir && *dir)
        NewerModels(cache, dir);
    return stock::Result();
}
