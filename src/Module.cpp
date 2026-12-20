// SPDX-License-Identifier: GPL-3.0-or-later
// wxl-modern-m2: newer model files read natively, wide submesh starts, added blend states, a large-buffer range.

#include "animate/AnimateSettings.settings.hpp"
#include "animate/AnimateThreads.hpp"
#include "animate/EmoteProps.hpp"
#include "animate/RetailAnimIds.hpp"
#include "character/CharacterSettings.settings.hpp"
#include "character/Install.hpp"
#include "character/items/RetailItems.hpp"
#include "character/looks/LookScript.hpp"
#include "character/looks/Looks.hpp"
#include "diagnostics/RibbonTrace.hpp"
#include "lod/DoodadFadeScale.hpp"
#include "lod/FadeSource.hpp"
#include "lod/Install.hpp"
#include "lod/LodSettings.settings.hpp"
#include "native/BonePoses.hpp"
#include "native/HitTestGuard.hpp"
#include "native/Install.hpp"
#include "native/NativeSettings.settings.hpp"
#include "occlusion/Doodads.hpp"
#include "occlusion/OcclusionSettings.settings.hpp"
#include "physics/Physics.hpp"
#include "physics/PhysicsSettings.settings.hpp"
#include "render/Configuration.hpp"
#include "render/DrawStats.hpp"
#include "render/DecalQueryCache.hpp"
#include "render/DepthFade.hpp"
#include "render/DepthFadeSettings.settings.hpp"
#include "render/DiagnosticsSettings.settings.hpp"
#include "render/GroundConform.hpp"
#include "render/Install.hpp"
#include "render/LateFog.hpp"
#include "render/Programs.hpp"
#include "render/RenderSettings.settings.hpp"
#include "render/WideIndices.hpp"
#include "render/WorldPass.hpp"
#include "wind/Wind.hpp"
#include "wind/WindSettings.settings.hpp"

#include "wxl/BonePose.hpp"
#include "wxl/wxl.hpp"

using namespace wxl;

class ModernM2 : public Extension
{
    // The section ModernM2, one struct a module (src/<module>/<Module>Settings.hpp), each read by its module's
    // Install and Configure.
    Settings<ModernM2RenderSettings> renderSettings;
    Settings<ModernM2DepthFadeSettings> depthFadeSettings;
    Settings<ModernM2DiagnosticsSettings> diagnosticsSettings;
    Settings<ModernM2AnimateSettings> animateSettings;
    Settings<ModernM2WindSettings> windSettings;
    Settings<ModernM2PhysicsSettings> physicsSettings;
    Settings<ModernM2CharacterSettings> characterSettings;
    Settings<ModernM2LodSettings> lodSettings;
    Settings<ModernM2OcclusionSettings> occlusionSettings;
    Settings<ModernM2NativeSettings> nativeSettings;
    Listener follow;
    Service<WXL_LuaApi> lua;
    Service<BonePose> bonePoses;

    void OnStart() override
    {
        renderSettings.Start();
        depthFadeSettings.Start();
        diagnosticsSettings.Start();
        animateSettings.Start();
        windSettings.Start();
        physicsSettings.Start();
        characterSettings.Start();
        lodSettings.Start();
        occlusionSettings.Start();
        nativeSettings.Start();
        wxl_modern_m2::render::Install(*renderSettings);
        if (nativeSettings->Enabled)
            InstallNewer();
        // A unit's alpha must be told apart from a doodad's distance fade before the levels list their batches.
        wxl_modern_m2::lod::InstallFadeSource(*diagnosticsSettings);
        // The doodads' fade distances brought to the view's end, read at each world pass.
        wxl_modern_m2::lod::doodadfade::Install(&lodSettings.Values());
        // The wind: the physics reads it.
        wxl_modern_m2::wind::Install();
        wxl_modern_m2::native::InstallHitTestGuard(*nativeSettings);
        wxl_modern_m2::occlusion::Install(&occlusionSettings.Values());
        wxl_modern_m2::render::InstallStats(*diagnosticsSettings);
        follow = On(nativeSettings.Changed(), [this](const auto&) { Follow(); });
        // The developer's script functions over wxl.character-look (LookScript), through the core's wxl.lua.
        if (nativeSettings->Enabled && characterSettings->LookScript)
            lua.OnReady([](auto& api) { wxl_modern_m2::character::looks::RegisterScript(api); });
    }

    // The native model functions (Enabled) and every module that hangs on them, in this order: the switches the natives
    // read before they go in, the load last but for the modules that need it in.
    void InstallNewer()
    {
        // The newer models' programs compiled (or read from the cache) before the client makes its device, the core's
        // progress window shown while some compile; a family that cannot be made leaves its draws to the client's programs.
        wxl_modern_m2::programs::Adopt(wxl_modern_m2::programs::Build({}));
        wxl_modern_m2::physics::Configure(*physicsSettings);
        wxl_modern_m2::wind::Configure(*windSettings);
        wxl_modern_m2::render::InstallSwitches(*renderSettings);
        wxl_modern_m2::diagnostics::Configure(*diagnosticsSettings);
        const bool loadGroup = wxl_modern_m2::native::Install(*nativeSettings);
        // Another extension's bone poses (wxl.m2.bone-pose): once published, asked once a model in each animation pass.
        bonePoses.OnReady([](auto& poses) { wxl_modern_m2::native::bonepose::Use(poses.Table()); });
        // A unit's animation past 505 its model has kept (animate/RetailAnimIds.hpp): the hooks go in whatever the
        // setting, which is followed live.
        wxl_modern_m2::animate::Install(*animateSettings);
        // The AnimateMT phase of the native CM2Scene::Animate over the animation pool (AnimateThreads), once it is in.
        wxl_modern_m2::animate::threads::Install(*animateSettings, loadGroup);
        const bool loaded = wxl_modern_m2::native::InstallLoad(loadGroup);
        wxl_modern_m2::character::Install(*characterSettings, *diagnosticsSettings, loaded);
        wxl_modern_m2::native::TellLoad(loaded);
        wxl_modern_m2::render::InstallDraws(*renderSettings, *depthFadeSettings, *diagnosticsSettings, loaded);
        wxl_modern_m2::lod::Install(*lodSettings, loaded);
        wxl_modern_m2::render::InstallRuns(*renderSettings, *diagnosticsSettings);
    }

    // A device vtable routed through the wide draw hook gets its Draw back.
    void OnStop() override { wxl_modern_m2::StopWideIndices(); }

    // The configuration (render/Configuration.hpp): the services once every extension has published its own, the
    // renderer at the first device event.
    void OnExtensionsLoaded(uint32_t) override { wxl_modern_m2::render::configuration::Resolve(); }
    void OnFrame(void*) override { wxl_modern_m2::render::configuration::Settle(); }

    // A setting changed while the game runs: each module takes its own and logs what changed.
    void Follow()
    {
        wxl_modern_m2::physics::Configure(*physicsSettings);
        wxl_modern_m2::wind::Configure(*windSettings);
        wxl_modern_m2::native::Configure(*nativeSettings);
        if (nativeSettings->Enabled)
            wxl_modern_m2::animate::Configure(*animateSettings);
        wxl_modern_m2::render::Configure(*renderSettings, *depthFadeSettings, *diagnosticsSettings);
        wxl_modern_m2::diagnostics::Configure(*diagnosticsSettings);
        wxl_modern_m2::character::Configure(*characterSettings);
        wxl_modern_m2::lod::ConfigureFadeSource(*lodSettings);
    }

    // Once a frame, between the client's own work: the models a changed look has made again (wxl.character-look), the
    // wind's walk and its state, the props of the units' emotes.
    void OnUpdate(float dt, uint32_t) override
    {
        wxl_modern_m2::character::looks::Frame();
        wxl_modern_m2::character::items::PendingFrame();
        wxl_modern_m2::wind::Frame(dt);
        wxl_modern_m2::animate::Frame();
        wxl_modern_m2::animate::props::Frame();
    }

    void OnWorldRender(void* device) override
    {
        wxl_modern_m2::render::configuration::Settle();
        wxl_modern_m2::lod::doodadfade::NewFrame();
        wxl_modern_m2::render::worldpass::NewFrame(device);
        wxl_modern_m2::render::depthfade::NewFrame();
        wxl_modern_m2::render::latefog::NewFrame();
        wxl_modern_m2::render::groundconform::NewFrame();
        wxl_modern_m2::occlusion::NewFrame();
        wxl_modern_m2::lod::fadesource::NewFrame();
        wxl_modern_m2::render::drawstats::NewFrame();
        wxl_modern_m2::render::decalquery::NewFrame();
    }
    // The ground conform's target and its depth (default pool) before a Reset; the client's own release goes first.
    void OnDeviceLost(void*, void*) override { wxl_modern_m2::render::groundconform::DeviceLost(); }
    void OnWorldEnter(MapId) override
    {
        wxl_modern_m2::character::looks::WorldEntered();
        wxl_modern_m2::animate::props::WorldEntered();
        wxl_modern_m2::character::items::PendingWorld(true);
    }
    void OnWorldLeave(MapId) override
    {
        wxl_modern_m2::occlusion::Summary();
        wxl_modern_m2::lod::fadesource::Summary();
        wxl_modern_m2::animate::Summary("world leave");
        wxl_modern_m2::animate::props::WorldLeft();
        wxl_modern_m2::character::looks::WorldLeft();
        wxl_modern_m2::character::items::PendingWorld(false);
    }
};

Export<ModernM2> extension;
