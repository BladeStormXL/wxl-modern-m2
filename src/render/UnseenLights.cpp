// SPDX-License-Identifier: GPL-3.0-or-later
// UnseenDoodadLights (render/UnseenLights.hpp): the doodads with point lights near the camera kept animated by the culls.

#include "render/UnseenLights.hpp"

#include "client/Types.hpp"

#include "wxl/Hook.hpp"
#include "wxl/Log.hpp"
#include "wxl/offsets/CM2Model.hpp"
#include "wxl/offsets/CWorldScene.hpp"

#include <windows.h>

#include <cstdint>
#include <format>
#include <string>

namespace wxl_modern_m2::render::unseenlights
{
    using namespace wxl_modern_m2::client;

    namespace
    {
        namespace off = ::wxl::offsets;

        constexpr uint32_t kInitialized = 0x1;   ///< CM2Model::m_fFlags: M2_INITIALIZED

        float g_yards = 0.0f;
        bool g_installed = false;   ///< every hook made: the setting is told once they are
        uint32_t g_inCull = 0;   ///< inside one of the doodad culls (the main thread's)
        uint64_t g_kept = 0, g_since = 0;

        void Tell()
        {
            const uint64_t now = GetTickCount64();
            if (!g_since)
                g_since = now;
            if (now - g_since < 60000)
                return;
            g_since = now;
            const uint64_t kept = g_kept;
            g_kept = 0;
            if (kept)
                wxl::Log::Info("unseen doodad lights: last minute: {} animations of doodads with point lights outside the view kept "
                               "within {:.0f} yards of the camera (UnseenDoodadLights): their lights stay on the world",
                               kept, g_yards);
        }

        /// A model whose point lights light the world when it is animated, within the reach of the camera.
        bool KeepsLights(const CM2Model* model)
        {
            if (!model || !(model->m_fFlags & kInitialized) || model->m_attachParent)
                return false;
            const CM2Shared* shared = model->m_shared;
            const M2Data* data = shared ? shared->m_data : nullptr;
            if (!data || !data->m_lights.m_count)
                return false;
            const float* camera = reinterpret_cast<const float*>(off::CWorldScene::s_camPos);
            const C44Matrix& at = model->m_worldTransform;
            const float dx = at.d0 - camera[0], dy = at.d1 - camera[1], dz = at.d2 - camera[2];
            return dx * dx + dy * dy + dz * dz < g_yards * g_yards;
        }

        // CM2Model::SetAnimating (thiscall): a doodad cull's 0 made 1 for a model that keeps its lights.
        void __fastcall SetAnimating(CM2Model* model, void* edx, int32_t animating);
        wxl::Hook<decltype(&SetAnimating)> g_setAnimating;

        void __fastcall SetAnimating(CM2Model* model, void* edx, int32_t animating)
        {
            if (!animating && g_inCull && g_yards > 0.0f && KeepsLights(model)) {
                animating = 1;
                ++g_kept;
            }
            g_setAnimating(model, edx, animating);
        }

        /// The culls framed (observed, then passed on): their SetAnimating calls are the ones looked at. The small
        /// arguments are read and passed as the 32-bit slots the client pushes.
        struct InCull
        {
            InCull() { ++g_inCull; }
            ~InCull() { --g_inCull; }
        };

        void __cdecl CullDoodads(void* sortEntry, uint32_t fadeLevel);
        void __cdecl CullDoodadsExterior(void* links, uint32_t fadeLevel);
        void __cdecl CullDoodadsInterior(void* links, void* frustum, uint32_t fadeLevel, int32_t interior);
        wxl::Hook<decltype(&CullDoodads)> g_cullDoodads;
        wxl::Hook<decltype(&CullDoodadsExterior)> g_cullExterior;
        wxl::Hook<decltype(&CullDoodadsInterior)> g_cullInterior;

        void __cdecl CullDoodads(void* sortEntry, uint32_t fadeLevel)
        {
            const InCull in;
            g_cullDoodads(sortEntry, fadeLevel);
            Tell();
        }

        void __cdecl CullDoodadsExterior(void* links, uint32_t fadeLevel)
        {
            const InCull in;
            g_cullExterior(links, fadeLevel);
        }

        void __cdecl CullDoodadsInterior(void* links, void* frustum, uint32_t fadeLevel, int32_t interior)
        {
            const InCull in;
            g_cullInterior(links, frustum, fadeLevel, interior);
        }
    }

    void Configure(float yards)
    {
        const float reach = yards > 0.0f ? yards : 0.0f;
        if (reach == g_yards)
            return;
        g_yards = reach;
        if (!g_installed)
            return;
        wxl::Log::Info("unseen doodad lights: {}", reach > 0.0f
                                                       ? std::format("a doodad with point lights outside the view kept animated within {:.0f} "
                                                                     "yards of the camera, its lights kept on the world (UnseenDoodadLights)",
                                                                     reach)
                                                       : std::string("a doodad outside the view animated as the client does (within 10 yards, "
                                                                     "its lights off the world past them; UnseenDoodadLights 0)"));
    }

    bool Install()
    {
        const bool made =
            g_setAnimating.Attach("CM2Model::SetAnimating", off::CM2Model::SetAnimating, &SetAnimating) &&
            g_cullDoodads.Attach("CWorldScene::CullDoodads", off::CWorldScene::CullDoodads, &CullDoodads) &&
            g_cullExterior.Attach("CWorldScene::CullDoodadsExterior", off::CWorldScene::CullDoodadsExterior, &CullDoodadsExterior) &&
            g_cullInterior.Attach("CWorldScene::CullDoodadsInterior", off::CWorldScene::CullDoodadsInterior, &CullDoodadsInterior);
        g_installed = made;
        if (!made)
            wxl::Log::Warn("unseen doodad lights: a doodad cull or CM2Model::SetAnimating not observed: a doodad outside the view "
                           "takes its lights off the world, as the client does");
        return made;
    }
}
