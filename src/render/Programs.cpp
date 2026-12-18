// SPDX-License-Identifier: GPL-3.0-or-later
// Our model programs, made once a family through the client's ShaderCreate, their code the bytecode compiled at start
// (render/ProgramBuild.hpp). A family that did not compile is refused, and the effects and batches that would use it keep
// the client's own programs.

#include "render/Programs.hpp"

#include "render/ProgramFamilies.hpp"

#include "wxl/Log.hpp"
#include "wxl/game/Mem.hpp"
#include "wxl/offsets/CGxDevice.hpp"
#include "wxl/offsets/CGxShader.hpp"
#include "wxl/offsets/CShaderEffect.hpp"
#include "wxl/offsets/CShaderEffectManager.hpp"
#include "wxl/offsets/free/G.hpp"

#include <cstdio>
#include <cstring>
#include <utility>
#include <vector>

namespace wxl_modern_m2::programs
{
    namespace
    {
        namespace off = ::wxl::offsets;

        constexpr uint32_t kEdgeFamilies = 3;
        constexpr uint32_t kVertexTarget = 0, kPixelTarget = 4; // EGxShTarget
        constexpr int32_t kVertexModel3 = 3, kPixelModel3 = 4;  // the caps' profile numbers: vs_3_0, ps_3_0

        /// A folder under which ShaderCreate finds no container: the code is ours.
        constexpr const char* kNoFolder = "\\wxl-modern-m2-embedded";

        const char* const kNames[kEdgeFamilies] = {"WxlModelEdgeFade_T1", "WxlModelEdgeFade_T1_T2", "WxlModelEdgeFade_T1_ENV"};

        enum class State : uint8_t
        {
            Untried,
            Made,
            Refused
        };

        /// One family of ours on the device: its programs once made.
        struct Made
        {
            State state = State::Untried;
            void* programs[kVertexPermutations] = {};
        };

        Library g_library;
        std::vector<Made> g_made;
        State g_state[kEdgeFamilies];

        void* Device() { return *reinterpret_cast<void**>(off::g_theGxDevicePtr); }

        int32_t ShaderProfile(void* device, uint32_t target)
        {
            return *reinterpret_cast<int32_t*>(static_cast<uint8_t*>(device) + off::CGxDevice::fields::m_caps_m_shaderTargets + 4 * target);
        }

        /// A program's code, as CGxShader::Load reads it from a container: its sampler mask and its bytes, in the client's
        /// own array (from its heap); a program already filled is left.
        void Fill(void* shader, const Blob& blob)
        {
            namespace f = off::CGxShader::fields;
            auto* bytes = static_cast<uint8_t*>(shader);
            auto field = [&](size_t at) -> uint32_t& { return *reinterpret_cast<uint32_t*>(bytes + at); };
            if (field(f::m_code_m_count))
                return;
            const auto size = static_cast<uint32_t>(blob.code.size());
            void* code = ::wxl::game::mem::Alloc(size, "ModelPrograms", 0, 0);
            if (!code)
                return;
            std::memcpy(code, blob.code.data(), size);
            field(0x3C) = 0;
            field(0x40) = 0;
            field(0x44) = blob.samplers; // the low half: the sampler mask; the high half (0x46): 0
            field(f::m_code_m_data) = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(code));
            field(f::m_code_m_count) = size;
            field(f::m_code_m_count - 4) = size; // m_alloc
        }

        /// Our family `index` made whole once through ShaderCreate and given its code; null when it has no program
        /// (`miss` NotEmbedded: none of ours, or it did not compile) or the device cannot have it (`miss` Refused; logged
        /// once with `refusal` when the device made some of it and not all).
        void* const* Make(uint32_t index, bool vertex, FadeMiss& miss, const char* refusal)
        {
            miss = FadeMiss::None;
            if (index >= FamilyCount() || FamilyAt(index).use != Use::Model)
                return miss = FadeMiss::NotEmbedded, nullptr;
            const Family& family = FamilyAt(index);
            if (family.vertex != vertex)
                return miss = FadeMiss::Refused, nullptr;
            if (!g_library.Ready(index))
                return miss = FadeMiss::NotEmbedded, nullptr;
            if (g_made.size() < FamilyCount())
                g_made.resize(FamilyCount());
            Made& made = g_made[index];
            if (made.state != State::Untried)
                return made.state == State::Made ? made.programs : (miss = FadeMiss::Refused, nullptr);
            made.state = State::Refused;
            void* device = Device();
            if (!device)
                return miss = FadeMiss::Refused, nullptr;
            const uint32_t count = Permutations(family);
            // The folder names nothing on disk: ShaderCreate makes the programs and finds no container; the code is ours.
            reinterpret_cast<off::CGxDevice::ShaderCreateFn>(off::CGxDevice::ShaderCreate)(device, nullptr, made.programs,
                                                                                           vertex ? kVertexTarget : kPixelTarget, kNoFolder,
                                                                                           family.name, count);
            const std::vector<uint32_t>& blobs = g_library.blobOf[index];
            bool all = true;
            for (uint32_t k = 0; k < count; ++k) {
                all = all && made.programs[k];
                if (made.programs[k])
                    Fill(made.programs[k], g_library.blobs[blobs[k]]);
            }
            if (!all) {
                if (refusal)
                    wxl::Log::Warn("model programs: the device made no {}: {}", family.name, refusal);
                return miss = FadeMiss::Refused, nullptr;
            }
            made.state = State::Made;
            return made.programs;
        }

        /// A family of ours by its name made whole: true when every permutation exists.
        bool MakeNamed(const char* name, bool vertex)
        {
            FadeMiss ignored;
            return Make(FamilyOf(name), vertex, ignored, nullptr) != nullptr;
        }

        State g_multiState = State::Untried;
        void* g_multiEffect[2] = {};
        State g_layerState = State::Untried;
        State g_addAlphaState = State::Untried;
        State g_opaqueAlphaState = State::Untried;
        State g_firstSetState = State::Untried;
        State g_maskState = State::Untried;
        void* g_maskEffect[3][2] = {};

        /// The decal masks' pixel families, by DecalMask.
        constexpr const char* kMaskPixels[3] = {"WxlProjectedMask_ModMod", "WxlProjectedMask_ModMod_BlendAdd", "WxlProjectedMask_ModAdd"};
    }

    void Adopt(Library&& library)
    {
        g_library = std::move(library);
        Forget();
    }

    const char* VertexName(EdgeFade which) { return kNames[static_cast<uint32_t>(which)]; }

    bool DeviceRunsShaderModel3()
    {
        void* device = Device();
        return device && ShaderProfile(device, kVertexTarget) == kVertexModel3 && ShaderProfile(device, kPixelTarget) == kPixelModel3;
    }

    bool Ensure(EdgeFade which)
    {
        State& state = g_state[static_cast<uint32_t>(which)];
        if (state != State::Untried)
            return state == State::Made;
        const char* name = VertexName(which);
        FadeMiss miss;
        const bool made = Make(FamilyOf(name), true, miss, nullptr) != nullptr;
        state = made ? State::Made : State::Refused;
        if (!made && miss == FadeMiss::NotEmbedded)
            wxl::Log::Warn("model programs: {} has no program: its effects keep the client's programs", name);
        else if (!made)
            wxl::Log::Warn("model programs: the device made no {}: its effects keep the client's programs", name);
        return made;
    }

    void* const* PixelFamily(const char* family, FadeMiss* why, const char* refusal)
    {
        FadeMiss ignored;
        return Make(FamilyOf(family), false, why ? *why : ignored, refusal ? refusal : "its batches keep the client's program");
    }

    void* const* FadePixels(const char* combiner, FadeMiss* why)
    {
        FadeMiss ignored;
        FadeMiss& miss = why ? *why : ignored;
        miss = FadeMiss::None;
        if (!combiner || std::strncmp(combiner, "Combiners_", 10) != 0)
            return miss = FadeMiss::NotCombiner, nullptr;
        char name[96];
        std::snprintf(name, sizeof name, "WxlModelFade_%s", combiner + 10);
        return PixelFamily(name, &miss, "a model fading between levels swaps at once on that combiner");
    }

    bool AddedLayerPixels()
    {
        if (g_layerState == State::Untried) {
            const bool made = DeviceRunsShaderModel3() && MakeNamed(kAddedLayerPixel, false);
            g_layerState = made ? State::Made : State::Refused;
            if (!made)
                wxl::Log::Warn("model programs: the device made no {}: a newer model's effect 3 draws as the client's effect 1, its "
                               "added layer left out", kAddedLayerPixel);
        }
        return g_layerState == State::Made;
    }

    bool AddAlphaPixels()
    {
        if (g_addAlphaState == State::Untried) {
            const bool made = DeviceRunsShaderModel3() && MakeNamed(kAddAlphaPixel, false);
            g_addAlphaState = made ? State::Made : State::Refused;
            if (!made)
                wxl::Log::Warn("model programs: the device made no {}: a newer model's effects 4 and 6 draw with the client's Mod_Add",
                               kAddAlphaPixel);
        }
        return g_addAlphaState == State::Made;
    }

    bool OpaqueAlphaPixels()
    {
        if (g_opaqueAlphaState == State::Untried) {
            const bool made = DeviceRunsShaderModel3() && MakeNamed(kOpaqueAlphaPixel, false);
            g_opaqueAlphaState = made ? State::Made : State::Refused;
            if (!made)
                wxl::Log::Warn("model programs: the device made no {}: a newer model's effect 23 draws with the client's fallback",
                               kOpaqueAlphaPixel);
        }
        return g_opaqueAlphaState == State::Made;
    }

    bool FirstSetTwiceVertices()
    {
        if (g_firstSetState == State::Untried) {
            const bool made = DeviceRunsShaderModel3() && MakeNamed(kFirstSetTwiceVertex, true);
            g_firstSetState = made ? State::Made : State::Refused;
            if (!made)
                wxl::Log::Warn("model programs: the device made no {}: a newer model's effects 5, 6, 10, 14 and 29 draw their second texture on the "
                               "second coordinate set", kFirstSetTwiceVertex);
        }
        return g_firstSetState == State::Made;
    }

    void* MultiTextureEffect(bool ribbon)
    {
        if (g_multiState == State::Untried) {
            const bool made = DeviceRunsShaderModel3() && MakeNamed("WxlParticleMulti", true) && MakeNamed("WxlRibbonMulti", true) &&
                              MakeNamed("WxlParticleMultiPixel", false);
            g_multiState = made ? State::Made : State::Refused;
            if (!made)
                wxl::Log::Warn("model programs: the device made no multi-texture particle programs: such particles and ribbons draw their first texture");
        }
        if (g_multiState != State::Made)
            return nullptr;
        void*& effect = g_multiEffect[ribbon ? 1 : 0];
        if (effect)
            return effect;
        using GetFn = void*(__cdecl*)(const char*);
        using InitFn = void(__fastcall*)(void*, void*, const char*, const char*);
        using PassFn = void(__fastcall*)(void*, void*, const uint32_t*, const uint32_t*, uint32_t);
        const char* vertex = ribbon ? "WxlRibbonMulti" : "WxlParticleMulti";
        const char* pixel = "WxlParticleMultiPixel";
        char name[96];
        std::snprintf(name, sizeof name, "%s%s", vertex, pixel);
        effect = reinterpret_cast<GetFn>(off::CShaderEffectManager::GetEffect)(name);
        if (!effect) {
            effect = reinterpret_cast<GetFn>(off::CShaderEffectManager::CreateEffect)(name);
            if (!effect)
                return nullptr;
            reinterpret_cast<InitFn>(off::CShaderEffect::InitEffect)(effect, nullptr, vertex, pixel);
            // The fixed-function pass of the client's Particle effect (Effects\Particle.wfx): Mod, Mod.
            const uint32_t colorOp = 0, alphaOp = 0;
            reinterpret_cast<PassFn>(off::CShaderEffect::InitFixedFuncPass)(effect, nullptr, &colorOp, &alphaOp, 1);
        }
        return effect;
    }

    void* ProjectedMaskEffect(DecalMask mask, bool lit)
    {
        if (g_maskState == State::Untried) {
            bool made = DeviceRunsShaderModel3();
            for (const char* pixel : kMaskPixels)
                made = made && MakeNamed(pixel, false);
            g_maskState = made ? State::Made : State::Refused;
            if (!made)
                wxl::Log::Warn("model programs: the device made no projected decal mask programs: a newer projected decal of three textures "
                               "draws with the client's pass, its mask lost");
        }
        const auto which = static_cast<uint32_t>(mask);
        if (g_maskState != State::Made || which >= 3)
            return nullptr;
        void*& effect = g_maskEffect[which][lit ? 1 : 0];
        if (effect)
            return effect;
        using GetFn = void*(__cdecl*)(const char*);
        using InitFn = void(__fastcall*)(void*, void*, const char*, const char*);
        using PassFn = void(__fastcall*)(void*, void*, const uint32_t*, const uint32_t*, uint32_t);
        const char* vertex = lit ? "Diffuse_Proj_Proj" : "Color_Proj_Proj";
        const char* pixel = kMaskPixels[which];
        char name[96];
        std::snprintf(name, sizeof name, "%s%s", vertex, pixel);
        effect = reinterpret_cast<GetFn>(off::CShaderEffectManager::GetEffect)(name);
        if (!effect) {
            effect = reinterpret_cast<GetFn>(off::CShaderEffectManager::CreateEffect)(name);
            if (!effect)
                return nullptr;
            reinterpret_cast<InitFn>(off::CShaderEffect::InitEffect)(effect, nullptr, vertex, pixel);
            // The fixed-function pass of the client's projected effects (Effects\Model2.wfx): Mod then Mod (Projected_ModMod),
            // Mod then Add (Projected_ModAdd), colour and alpha alike (EGxTexOp: Mod 0, Add 2).
            const uint32_t second = mask == DecalMask::Add ? 2u : 0u;
            const uint32_t ops[2] = {0, second};
            reinterpret_cast<PassFn>(off::CShaderEffect::InitFixedFuncPass)(effect, nullptr, ops, ops, 2);
        }
        return effect;
    }

    const Blob* PassProgram(const char* name)
    {
        const uint32_t index = FamilyOf(name);
        if (index >= FamilyCount() || FamilyAt(index).use != Use::Pass || !g_library.Ready(index))
            return nullptr;
        return &g_library.blobs[g_library.blobOf[index][0]];
    }

    void Forget()
    {
        g_made.clear();
        for (State& s : g_state)
            s = State::Untried;
        g_multiState = State::Untried;
        g_multiEffect[0] = g_multiEffect[1] = nullptr;
        g_layerState = State::Untried;
        g_addAlphaState = State::Untried;
        g_opaqueAlphaState = State::Untried;
        g_firstSetState = State::Untried;
        g_maskState = State::Untried;
        for (auto& row : g_maskEffect)
            row[0] = row[1] = nullptr;
    }
}
