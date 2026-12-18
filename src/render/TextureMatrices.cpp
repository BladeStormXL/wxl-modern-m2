// SPDX-License-Identifier: GPL-3.0-or-later
// A batch of three textures or more given the texture matrices of its first two only, and its third texture bound at
// stage 2 for retail's program of effect 3 (render/TextureMatrices.hpp).

#include "render/TextureMatrices.hpp"

#include "client/Types.hpp"

#include "wxl/Hook.hpp"
#include "wxl/Log.hpp"
#include "wxl/offsets/CM2SceneRender.hpp"
#include "wxl/offsets/CShaderEffect.hpp"
#include "wxl/offsets/free/G.hpp"
#include "wxl/offsets/free/T.hpp"

#include <windows.h>

#include <cstdint>

namespace wxl_modern_m2::render::texturematrices
{
    namespace
    {
        using client::M2Batch;
        using client::M2Data;
        using client::CM2Model;
        namespace off = ::wxl::offsets;

        using ThisFn = void(__fastcall*)(uint8_t* self, void* edx);

        constexpr uintptr_t kRenderKind = off::CM2SceneRender::fields::m_curType;  ///< CM2SceneRender: past 2 SetupTextures only clears stages 0 and 1 (a ribbon)
        constexpr uintptr_t kRenderBatch = off::CM2SceneRender::fields::m_curBatch; ///< CM2SceneRender: the batch drawn (DrawBatch, DrawBatchDoodad)
        constexpr uintptr_t kRenderData = off::CM2SceneRender::fields::m_data;      ///< CM2SceneRender: the drawn model's M2Data (m_data)
        constexpr uintptr_t kRenderModel = off::CM2SceneRender::fields::m_curModel; ///< CM2SceneRender: the drawn model (m_curModel)
        /// The client's model vertex programs' texture matrices (c6 to c9, two rows each).
        constexpr uint16_t kMatrices = 2;
        constexpr uint32_t kTexture2 = 23;       ///< EGxRenderState GxRs_Texture2 (SetupTextures binds stage k at 0x15 + k)
        constexpr uint16_t kEffect3 = 0x8003;    ///< a newer batch's effect 3, Combiners_Opaque_Mod2xNA_Alpha_Add

        wxl::Hook<ThisFn> g_setup;
        bool g_on = true, g_told = false;
        bool g_layersOn = true, g_layersTold = false;
        uint64_t g_since = 0, g_batches = 0, g_layers = 0, g_added = 0, g_missing = 0, g_ownTransform = 0, g_unbound = 0;

        /// The third texture of a batch (LayerTexture).
        void* ThirdTexture(uint8_t* self, const M2Batch& batch, bool& unbound)
        {
            const auto* data = *reinterpret_cast<const M2Data* const*>(self + kRenderData);
            const auto* model = *reinterpret_cast<const CM2Model* const*>(self + kRenderModel);
            return LayerTexture(data, model, batch, 2, unbound);
        }

        /// Whether the third texture's own transform (its transform combo, M2Batch +0x16, plus 2) is a transform of the
        /// file and not the first texture's: retail moves it on its own, ours reads the first's coordinates.
        bool OwnTransform(uint8_t* self, const M2Batch& batch)
        {
            const auto* data = *reinterpret_cast<const M2Data* const*>(self + kRenderData);
            if (!data)
                return false;
            const uint32_t first = batch.m_textureTransformComboIndex, third = first + 2u;
            if (third >= data->m_textureTransformCombos.m_count)
                return false;
            const auto* combos = reinterpret_cast<const uint16_t*>(static_cast<uintptr_t>(data->m_textureTransformCombos.m_offset));
            return combos[third] < data->m_textureTransforms.m_count && combos[third] != combos[first];
        }

        void RsTexture(uint32_t which, void* gx) { reinterpret_cast<void(__cdecl*)(uint32_t, void*)>(off::GxRsSet)(which, gx); }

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
            if (g_batches)
                wxl::Log::Info("texture matrices: last minute: {} batch draws of three textures or more given the matrices of their "
                               "first two only, {} texture stages left out (TwoTextureMatrices on: the client's third matrix would "
                               "have been written on the light's rows, c10 and c11); effect 3: {} draws given their added layer at "
                               "stage 2, {} without it (ThirdLayers {}, or no texture), of which {} whose runtime texture nothing "
                               "gave (the shared model's white left out), {} whose layer has a texture transform of its own (drawn "
                               "through the first texture's)",
                               g_batches, g_layers, g_added, g_missing, g_layersOn ? "on" : "off", g_unbound, g_ownTransform);
            g_batches = g_layers = g_added = g_missing = g_ownTransform = g_unbound = 0;
        }

        void __fastcall SetupTextures(uint8_t* self, void* edx)
        {
            if (!g_on || !self || *reinterpret_cast<const int32_t*>(self + kRenderKind) > 2 ||
                !*reinterpret_cast<const int32_t*>(off::CShaderEffect::s_enableShaders))
                return g_setup(self, edx);
            M2Batch** slot = reinterpret_cast<M2Batch**>(self + kRenderBatch);
            M2Batch* batch = *slot;
            if (!batch || batch->m_textureCount <= kMatrices)
                return g_setup(self, edx);
            M2Batch two = *batch;
            two.m_textureCount = kMatrices;
            *slot = &two;
            g_setup(self, edx);
            *slot = batch;
            // The third texture at stage 2, which only our program of effect 3 reads (programs/ModelPixel.hlsl, sampler 2,
            // at the first texture's coordinates); with ThirdLayers off, or none, the stage emptied: its layer adds nothing.
            bool unbound = false;
            void* third = g_layersOn ? ThirdTexture(self, *batch, unbound) : nullptr;
            RsTexture(kTexture2, third);
            if (batch->m_shader == kEffect3) {
                ++(third ? g_added : g_missing);
                g_unbound += unbound;
                if (third && OwnTransform(self, *batch))
                    ++g_ownTransform;
            }
            ++g_batches;
            g_layers += batch->m_textureCount - kMatrices;
            Tell();
        }
    }

    /// As SetupTextures finds each texture of a batch (Wow.exe 0x0081F450): the batch's combo (M2Batch +0x10) plus the
    /// layer into the model's texture combos, a texture of the model's (CM2Model +0xA4) when the index is one of its
    /// file's textures; given the wrap of that texture's flags (bit 0 u, bit 1 v). Null for none, and for a runtime texture
    /// (its file's type not 0) that nothing gave the model: the model still holds its shared model's own
    /// (CM2Model::InitializeLoaded takes a reference to CM2Shared +0x174's, TextureAddRef 0x0047BF70 hands the same pointer
    /// back), which for a runtime texture is a solid white (CM2Shared::Initialize: TextureCreateSolid 0xFFFFFFFF). Added
    /// whole, it whitened every piece whose type 3 no one bound (the collections, a belt's buckle: since bound from their
    /// display). `unbound` is set for that case.
    void* LayerTexture(const M2Data* data, const CM2Model* model, const M2Batch& batch, uint32_t layer, bool& unbound)
    {
        unbound = false;
        if (!data || !model || !model->m_textures)
            return nullptr;
        const uint32_t combo = batch.m_textureComboIndex + layer;
        if (combo >= data->m_textureCombos.m_count)
            return nullptr;
        const uint16_t index = reinterpret_cast<const uint16_t*>(static_cast<uintptr_t>(data->m_textureCombos.m_offset))[combo];
        if (index >= data->m_textures.m_count)
            return nullptr;
        void* texture = model->m_textures[index];
        if (!texture)
            return nullptr;
        const auto* textures = reinterpret_cast<const client::M2Texture*>(static_cast<uintptr_t>(data->m_textures.m_offset));
        const client::CM2Shared* shared = model->m_shared;
        if (textures[index].m_type != 0 && shared && shared->m_textures && texture == shared->m_textures[index]) {
            unbound = true;
            return nullptr;
        }
        void* gx = reinterpret_cast<void*(__cdecl*)(void*, int, int)>(off::TextureGetGxTex)(texture, 1, 0);
        if (gx) {
            const uint32_t flags = textures[index].m_flags;
            reinterpret_cast<void(__cdecl*)(void*, uint32_t, uint32_t)>(off::GxTexSetWrap)(gx, flags & 1, (flags >> 1) & 1);
        }
        return gx;
    }

    bool Install()
    {
        if (!g_setup.Attach("CM2SceneRender::SetupTextures", &SetupTextures)) {
            wxl::Log::Warn("texture matrices: CM2SceneRender::SetupTextures not followed: a batch of three textures writes its third "
                           "texture matrix on the light's rows, as the client does (a green ambient)");
            return false;
        }
        return true;
    }

    void Configure(bool on)
    {
        if (g_told && on == g_on)
            return;
        g_told = true;
        g_on = on;
        wxl::Log::Info("texture matrices: a batch of three textures or more {}",
                       on ? "given the texture matrices of its first two only, the client's programs having two (TwoTextureMatrices)"
                          : "given one texture matrix a texture, its third on the light's rows c10 and c11, as the client does");
    }

    void ConfigureLayers(bool on)
    {
        if (g_layersTold && on == g_layersOn)
            return;
        g_layersTold = true;
        g_layersOn = on;
        wxl::Log::Info("texture matrices: a newer model's effect 3 (Combiners_Opaque_Mod2xNA_Alpha_Add) {}",
                       on ? "given its third texture at stage 2, added after the light by retail's program (ThirdLayers, with "
                            "TwoTextureMatrices on)"
                          : "drawn without its third texture: its added layer left out (ThirdLayers off)");
    }
}
