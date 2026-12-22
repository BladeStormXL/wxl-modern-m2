// SPDX-License-Identifier: GPL-3.0-or-later
// A newer model's projected decal of three textures drawn with the mask of its shape (render/DecalMasks.hpp).

#include "render/DecalMasks.hpp"

#include "bind/Newer.hpp"
#include "client/Types.hpp"
#include "render/BlendModes.hpp"
#include "render/Programs.hpp"
#include "render/TextureMatrices.hpp"

#include "wxl/Hook.hpp"
#include "wxl/Log.hpp"
#include "wxl/offsets/CM2SceneRender.hpp"
#include "wxl/offsets/free/G.hpp"

#include <windows.h>

#include <cstdint>
#include <unordered_set>

namespace wxl_modern_m2::render::decalmasks
{
    namespace
    {
        using namespace client;
        namespace off = ::wxl::offsets;

        using ProjFn = void(__fastcall*)(CM2SceneRender* self, void* edx);
        /// The scene's projection callback as DrawBatchProj calls it (CM2Scene +0x104, World::ProjectTextureCallback
        /// 0x0077F500, cdecl): the region's box, its colour (four bytes), the render's local lighting, the scene's +0x108,
        /// the model's flag 0x4.
        using CallbackFn = void(__cdecl*)(const void* box, const void* colour, int32_t localLighting, void* user, uint32_t modelFlag);

        constexpr uint32_t kLayers = 3;      ///< the decal's textures: a colour, a second colour, the mask
        constexpr uint32_t kColourLayer = 1; ///< the second texture, bound at stage 3
        constexpr uint32_t kMaskLayer = 2;   ///< the third, bound at stage 2
        constexpr size_t kMostTold = 4096;   ///< the models told once (past them nothing more is told, said once)

        wxl::Hook<ProjFn> g_proj;

        /// What the callback binds for the decal being drawn.
        struct Pending
        {
            void* callback = nullptr; ///< the scene's own callback
            void* colour = nullptr;   ///< the batch's second texture (stage 3)
            void* mask = nullptr;     ///< its third (stage 2)
        };
        Pending g_pending;

        uint64_t g_since = 0, g_masked = 0, g_noTexture = 0, g_noProgram = 0;
        std::unordered_set<const void*> g_told;
        bool g_toldFull = false;

        void RsTexture(uint32_t which, void* gx) { reinterpret_cast<void(__cdecl*)(uint32_t, void*)>(off::GxRsSet)(which, gx); }

        void __cdecl Project(const void* box, const void* colour, int32_t localLighting, void* user, uint32_t modelFlag)
        {
            // Stage 1 emptied: the client's draw binds its depth gradient there, as for a batch of one texture.
            RsTexture(GxRs_Texture1, nullptr);
            RsTexture(GxRs_Texture2, g_pending.mask);
            RsTexture(GxRs_Texture3, g_pending.colour);
            reinterpret_cast<CallbackFn>(g_pending.callback)(box, colour, localLighting, user, modelFlag);
        }

        /// The material blend mode of a batch; the client's Alpha (2) when its material is past the model's.
        uint16_t BlendOf(const M2Data& data, const M2Batch& batch)
        {
            if (batch.m_materialIndex >= data.m_materials.m_count)
                return 2;
            return reinterpret_cast<const M2Material*>(static_cast<uintptr_t>(data.m_materials.m_offset))[batch.m_materialIndex].m_blendMode;
        }

        void TellModel(const CM2Model* model)
        {
            const CM2Shared* shared = model->m_shared;
            if (!shared || g_toldFull || g_told.count(shared))
                return;
            if (g_told.size() >= kMostTold) {
                g_toldFull = true;
                wxl::Log::Info("decal masks: {} models told: the next are not", kMostTold);
                return;
            }
            g_told.insert(shared);
            wxl::Log::Info("models: {}: projected decal batches of three textures drawn with their third texture as the mask of their "
                           "shape (our programs, colour t0 t1 under the client's depth gradient)",
                           shared->m_fileName);
        }

        void Tell()
        {
            const uint64_t now = GetTickCount64();
            if (!g_since) {
                g_since = now;
                return;
            }
            if (now - g_since < 60000)
                return;
            g_since = now;
            if (g_masked || g_noTexture || g_noProgram)
                wxl::Log::Info("decal masks: last minute: {} projected batches of three textures drawn with their mask, {} left to the "
                               "client's pass (a texture missing: a runtime texture nothing gave), {} (our programs not made)",
                               g_masked, g_noTexture, g_noProgram);
            g_masked = g_noTexture = g_noProgram = 0;
        }

        void __fastcall Proj(CM2SceneRender* self, void* edx)
        {
            const M2Element* element = self ? self->m_curElement : nullptr;
            const M2Batch* batch = element ? element->m_batch : nullptr;
            const CM2Model* model = self ? self->m_curModel : nullptr;
            CM2Scene* scene = self ? self->m_scene : nullptr;
            const M2Data* data = self ? self->m_data : nullptr;
            if (!batch || batch->m_textureCount < kLayers || !model || !data || !scene || !scene->m_projectTextureCallback ||
                !bind::Newer(model->m_shared))
                return g_proj(self, edx);

            bool unbound = false;
            void* const mask = texturematrices::LayerTexture(data, model, *batch, kMaskLayer, unbound);
            void* const colour = mask ? texturematrices::LayerTexture(data, model, *batch, kColourLayer, unbound) : nullptr;
            if (!mask || !colour) {
                ++g_noTexture;
                Tell();
                return g_proj(self, edx);
            }
            // Blend 7 drawn One + InvSrcAlpha (the premultiplied state in the device's tables) adds the colour whole: the
            // mask on the colour too. Without that state it is drawn additive, SrcAlpha + One, which the alpha masks.
            const bool blendAdd = BlendOf(*data, *batch) == blend::kModePremultiplied && blend::g_premultipliedState;
            const programs::DecalMask kind = blendAdd ? programs::DecalMask::ModBlendAdd : programs::DecalMask::Mod;
            CShaderEffect* const ours[4] = {
                static_cast<CShaderEffect*>(programs::ProjectedMaskEffect(kind, true)),
                static_cast<CShaderEffect*>(programs::ProjectedMaskEffect(kind, false)),
                static_cast<CShaderEffect*>(programs::ProjectedMaskEffect(programs::DecalMask::Add, true)),
                static_cast<CShaderEffect*>(programs::ProjectedMaskEffect(programs::DecalMask::Add, false)),
            };
            for (CShaderEffect* effect : ours)
                if (!effect) {
                    ++g_noProgram;
                    Tell();
                    return g_proj(self, edx);
                }

            // The pass picks one of the four (its blend state and local lighting): ours for this draw, the client's after.
            CShaderEffect** const fields[4] = {&self->m_projectedModModEffect, &self->m_projectedModModUnlitEffect, &self->m_projectedModAddEffect,
                                               &self->m_projectedModAddUnlitEffect};
            CShaderEffect* kept[4];
            for (int k = 0; k < 4; ++k)
                kept[k] = *fields[k], *fields[k] = ours[k];
            const Pending before = g_pending;
            g_pending = {scene->m_projectTextureCallback, colour, mask};
            scene->m_projectTextureCallback = reinterpret_cast<void*>(&Project);
            g_proj(self, edx);
            scene->m_projectTextureCallback = g_pending.callback;
            g_pending = before;
            for (int k = 0; k < 4; ++k)
                *fields[k] = kept[k];
            // Stage 3 emptied: no other program of a model reads it.
            RsTexture(GxRs_Texture3, nullptr);
            ++g_masked;
            TellModel(model);
            Tell();
        }
    }

    bool Install() { return g_proj.Attach("CM2SceneRender::DrawBatchProj (decal masks)", off::CM2SceneRender::DrawBatchProj, &Proj); }
}
