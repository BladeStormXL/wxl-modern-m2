// SPDX-License-Identifier: GPL-3.0-or-later
// The ribbons and particles of a model's block, as CM2Model_InitializeLoaded fills them after its other zones.
//
// Ribbons: each state zeroed field by field (its padding left), the emitter pointers zeroed, then each emitter built in
// the block and initialized from the client's three shared arrays (textures, materials, texture types: made once,
// their end registered with the C runtime) resized to the ribbon's passes; a material blend past the client's seven
// takes blend::StateOf. A newer ribbon's passes, rate and life come from bind::.
//
// Particles: each state built, the emitter pointers zeroed, then each emitter built in the block by its kind and set
// from its record: first keys, flags, material, texture, tracks, replacement colours of the source model, twinkle,
// tumble, spin, wind, follow, spline and models. A newer particle reads its gravity, source height, blend, texture and
// models (by FileDataID) through bind::. A record of kind 4 (retail's bone emitter) gets a plane emitter made a bone
// emitter (BoneParticleEmitter.cpp). One of a kind past 1..4, which the client leaves without an emitter and then
// writes through, gets a plane emitter, the first such record logged.

#include "native/CM2Model_InitializeLoaded.hpp"

#include "bind/FileNames.hpp"
#include "bind/Newer.hpp"
#include "bind/Records.hpp"
#include "client/Types.hpp"
#include "format/Records.hpp"
#include "render/BlendModes.hpp"

#include "wxl/Log.hpp"

#include <atomic>
#include <bit>
#include <cstdint>
#include <cstring>

namespace wxl_modern_m2::native::loaded
{
    namespace
    {
        using namespace client;

        template <class T>
        T* ArrayOf(uint32_t offset)
        {
            return reinterpret_cast<T*>(static_cast<uintptr_t>(offset));
        }

        // ---- ribbons ----

        /// The step past which a resized array's room grows by 64 items.
        constexpr uint32_t kChunkMax = 64;
        /// CM2Model::s_ribbonStaticsBuilt: the shared textures, materials and texture types made.
        constexpr uint8_t kTexturesBuilt = 1, kMaterialsBuilt = 2, kTypesBuilt = 4;

        /// One of the shared arrays made at its first use: its bit set, its four words zeroed, its end registered.
        template <class Array>
        Array& Shared(uintptr_t array, uint8_t bit, uintptr_t atExit)
        {
            auto& built = *reinterpret_cast<uint8_t*>(off::CM2Model::s_ribbonStaticsBuilt);
            auto& a = *reinterpret_cast<Array*>(array);
            if (!(built & bit))
            {
                built = static_cast<uint8_t>(built | bit);
                std::memset(&a, 0, sizeof a);
                stock::AtExit(reinterpret_cast<void(__cdecl*)()>(atExit));
            }
            return a;
        }

        /// The array's count made `n`: past both its count and its room, its room grown first by the client's ReallocData
        /// to `n` rounded up to its step (m_chunk; else 64 from 64 items on, kept in m_chunk; else the largest power of
        /// two not above `n`). No item is built or destroyed.
        template <class Array, class Realloc>
        void Resize(Array& a, uint32_t n, Realloc realloc)
        {
            if (n > a.m_count && n > a.m_alloc)
            {
                uint32_t chunk = a.m_chunk;
                if (!chunk)
                {
                    if (n >= kChunkMax)
                        chunk = a.m_chunk = kChunkMax;
                    else
                        chunk = std::bit_floor(n); // n > m_alloc: at least 1
                }
                const uint32_t rest = n % chunk;
                realloc(&a, nullptr, rest ? n + (chunk - rest) : n);
            }
            a.m_count = n;
        }

        /// A ribbon material's switches from its record's flags (lit, fogged, depth test, depth write, cull: each the
        /// absence of its flag); the word's other bits kept.
        void SetSwitches(CRibbonMat& mat, uint16_t flags)
        {
            uint32_t word;
            std::memcpy(&word, &mat, sizeof word);
            word &= ~0x1Fu;
            word |= (flags & 0x1 ? 0u : 0x1u) | (flags & 0x2 ? 0u : 0x2u) | (flags & 0x8 ? 0u : 0x4u) | (flags & 0x10 ? 0u : 0x8u) |
                    (flags & 0x4 ? 0u : 0x10u);
            std::memcpy(&mat, &word, sizeof word);
        }

        void ZeroRibbon(M2ModelRibbon& r)
        {
            r.m_colorTrack.m_currentKey = r.m_colorTrack.m_secondaryKey = 0;
            r.m_colorTrack.m_currentValue = C3Vector{};
            for (M2ModelTrack_float* t : {&r.m_alphaTrack, &r.m_heightAboveTrack, &r.m_heightBelowTrack})
            {
                t->m_currentKey = t->m_secondaryKey = 0;
                t->m_currentValue = 0.0f;
            }
            r.m_textureSlotTrack.m_currentKey = r.m_textureSlotTrack.m_secondaryKey = 0;
            r.m_textureSlotTrack.m_currentValue = 0;
            r.m_visibilityTrack.m_currentKey = r.m_visibilityTrack.m_secondaryKey = 0;
            r.m_visibilityTrack.m_currentValue = 0;
        }

        void BuildRibbon(CM2Model* self, uint32_t i, CRibbonEmitter* emitter)
        {
            CM2Shared* shared = self->m_shared;
            const M2Data& d = *shared->m_data;
            const M2Ribbon& r = ArrayOf<const M2Ribbon>(d.m_ribbons.m_offset)[i];
            stock::RibbonCtor(emitter, nullptr);
            self->m_ribbonEmitters[i] = emitter;

            auto& textures = Shared<TSGrowableArray_CTexture_ptr>(off::CM2Model::s_ribbonTextures, kTexturesBuilt,
                                                                  off::CM2Model::s_ribbonTextures_atexit);
            auto& materials = Shared<TSGrowableArray_CRibbonMat>(off::CM2Model::s_ribbonMaterials, kMaterialsBuilt,
                                                                 off::CM2Model::s_ribbonMaterials_atexit);
            auto& types = Shared<TSGrowableArray_unsignedint>(off::CM2Model::s_ribbonTextureTypes, kTypesBuilt,
                                                              off::CM2Model::s_ribbonTextureTypes_atexit);

            const uint32_t passes = bind::RibbonLayers(shared, r);
            Resize(textures, passes, stock::TexturesRealloc);
            stock::RibbonMatSetCount(&materials, nullptr, passes);
            Resize(types, passes, stock::TypesRealloc);

            const auto* textureIndices = ArrayOf<const uint16_t>(r.m_textureIndices.m_offset);
            const auto* materialIndices = ArrayOf<const uint16_t>(r.m_materialIndices.m_offset);
            const auto* textureRecords = ArrayOf<const M2Texture>(d.m_textures.m_offset);
            const auto* materialRecords = ArrayOf<const M2Material>(d.m_materials.m_offset);
            const auto* blendStates = reinterpret_cast<const uint32_t*>(off::s_ribbonBlendModes);
            for (uint32_t j = 0; j < passes; ++j)
            {
                const uint16_t t = textureIndices[j];
                textures.m_data[j] = shared->m_textures[t];
                types.m_data[j] = textureRecords[t].m_type;
                const M2Material& m = materialRecords[materialIndices[j]];
                SetSwitches(materials.m_data[j], m.m_flags);
                materials.m_data[j].m_blendMode = m.m_blendMode < blend::kStockColumns ? blendStates[m.m_blendMode]
                                                                                       : blend::StateOf(m.m_blendMode, blend::g_premultipliedState);
            }

            const CImVector white = std::bit_cast<CImVector>(0xFFFFFFFFu);
            const CAaRect whole{0.0f, 0.0f, 1.0f, 1.0f};
            float rate = bind::RibbonEdgesPerSecond(shared, r), life;
            CopyFloat(life, &r.m_edgeLifetime);
            stock::RibbonInitialize(emitter, nullptr, rate, life, &white, &textures, &materials, &types, &whole, r.m_textureRows,
                                    r.m_textureCols);
            bind::RibbonLifetime(shared, r, *emitter);
            float gravity;
            CopyFloat(gravity, &r.m_gravity);
            stock::RibbonSetGravity(emitter, nullptr, gravity);
            stock::RibbonSetDataEnabled(emitter, nullptr, 0);
            self->m_ribbons[i].m_alphaTrack.m_currentValue = 1.0f;
            self->m_ribbons[i].m_visibilityTrack.m_currentValue = 1;
        }

        // ---- particles ----

        /// The first key of a track's first key array (read whatever the number of arrays), when that array has one.
        bool FirstKey(const M2Track_float& track, float& out)
        {
            const M2Array_float& keys = ArrayOf<const M2Array_float>(track.m_sequenceKeys.m_offset)[0];
            if (!keys.m_count)
                return false;
            CopyFloat(out, ArrayOf<const float>(keys.m_offset));
            return true;
        }

        /// A float field copied from a record as the client copies it, through the x87 stack: bit for bit, but a signalling
        /// NaN turns quiet (its quiet bit set, sign and payload kept).
        void Copy(float& to, const float& from)
        {
            uint32_t bits;
            std::memcpy(&bits, &from, sizeof bits);
            if ((bits & 0x7F800000u) == 0x7F800000u && (bits & 0x007FFFFFu) != 0)
                bits |= 0x00400000u;
            std::memcpy(&to, &bits, sizeof to);
        }

        /// A record of a kind neither the client nor retail knows, built as a plane emitter: the first one logged.
        void UnknownKind(const CM2Model* self, uint8_t kind)
        {
            static std::atomic<bool> told{false};
            if (!told.exchange(true))
                wxl::Log::Warn("models: {}: a particle emitter of unknown kind {} drawn as a plane emitter (logged once)",
                               self->m_shared->m_fileName, unsigned{kind});
        }

        /// The emitter's setter in slot `slot` of its virtual table (thiscall, one float).
        void Virtual(CParticleEmitter2* e, uint32_t slot, float value)
        {
            reinterpret_cast<void(__fastcall*)(CParticleEmitter2*, void*, float)>(e->vftable[slot])(e, nullptr, value);
        }
        constexpr uint32_t kSetWidth = 6, kSetLength = 7, kSetLatitude = 8, kSetLongitude = 9, kSetEmissionRate = 10;

        void FirstValues(CM2Shared* shared, CParticleEmitter2* e, M2Particle& p, uint32_t i)
        {
            float v;
            if (FirstKey(p.m_emissionRateTrack, v))
                Virtual(e, kSetEmissionRate, v);
            Copy(e->m_params.m_emissionRateVariation, p.m_emissionRateVariation);
            if (FirstKey(p.m_speedTrack, v))
                Copy(e->m_params.m_speed, v);
            if (FirstKey(p.m_variationTrack, v))
                Copy(e->m_params.m_variation, v);
            if (FirstKey(p.m_latitudeTrack, v))
                Virtual(e, kSetLatitude, v);
            if (FirstKey(p.m_longitudeTrack, v))
                Virtual(e, kSetLongitude, v);
            if (FirstKey(bind::GravityTrack(shared, i, p), v))
                Copy(e->m_params.m_gravity, v);
            if (FirstKey(p.m_lifeTrack, v))
                Copy(e->m_params.m_life, v);
            Copy(e->m_params.m_lifeVariation, p.m_lifeVariation);
            if (FirstKey(p.m_widthTrack, v))
                Virtual(e, kSetWidth, v);
            if (FirstKey(p.m_lengthTrack, v))
                Virtual(e, kSetLength, v);
            const bind::ParticleExtra* extra = bind::ExtraOf(shared, i);
            if (extra && extra->hasZSource)
            {
                Copy(v, extra->zSource);
                stock::SetZsource(e, nullptr, v);
            }
            else if (FirstKey(p.m_zsourceTrack, v))
                stock::SetZsource(e, nullptr, v);
        }

        void SetFlags(CParticleEmitter2* e, const M2Particle& p, uint8_t kind)
        {
            const uint32_t f = p.m_flags;
            uint32_t& out = e->m_flags;
            out = f & 0x10 ? out | 0x200 : out & ~0x200u;
            struct Pair { uint32_t from, to; };
            for (const Pair& b : {Pair{0x40, 0x800}, Pair{0x20, 0x400}, Pair{0x800, 0x2000}, Pair{0x1000, 0x4000}})
                if (f & b.from)
                    out |= b.to;
            if (kind == kSphere)
            {
                if (f & 0x80)
                    out |= 0x1000;
                if (f & 0x100)
                    out |= 0x8000;
            }
            for (const Pair& b : {Pair{0x200, 0x10000}, Pair{0x2000, 0x40000}, Pair{0x4000, 0x80000}})
                if (f & b.from)
                    out |= b.to;
            if (f & 0x8000)
                out &= ~0x1u;
            if (f & 0x80000)
                out |= 0x800000;
            float tail;
            CopyFloat(tail, &p.m_tailLength);
            stock::SetParticleStyle(e, nullptr, f & 0x20000, f & 0x40000, tail, f & 0x400);
            if (f & 0x2)
                e->m_flags |= 0x20;
            if (f & 0x4)
                e->m_flags |= 0x200000;
        }

        /// The emitter's material: its device blend state from the record's blend (read through bind::ParticleBlend),
        /// depth write (flag 0x4) for blends 0, 1 and the unknown ones, lit (0x1) without the record's 0x1, fogged
        /// (0x2) without its 0x8; no other bit.
        CParticleMat MaterialOf(const CM2Shared* shared, const M2Particle& p)
        {
            static constexpr uint32_t kStates[8] = {0, 1, 2, 10, 3, 4, 5, blend::kParticleStateBlendAdd};
            const uint8_t mode = bind::ParticleBlend(shared, p.m_blendMode);
            CParticleMat mat{};
            mat.m_blendMode = mode < 8 ? kStates[mode] : 0;
            const bool depthWrite = mode < 2 || mode > 7;
            mat.m_flags = (depthWrite ? 0x4u : 0u) | (p.m_flags & 0x1 ? 0u : 0x1u) | (p.m_flags & 0x8 ? 0u : 0x2u);
            return mat;
        }

        /// A model name of the record's (its address and first character not null), or null.
        const char* NameOf(const M2Array_char& name)
        {
            const char* s = ArrayOf<const char>(name.m_offset);
            return s && *s ? s : nullptr;
        }

        void SetUp(CM2Model* self, CParticleEmitter2* e, M2Particle& p, uint32_t i, uint8_t kind)
        {
            CM2Shared* shared = self->m_shared;
            FirstValues(shared, e, p, i);
            SetFlags(e, p, kind);

            const CParticleMat mat = MaterialOf(shared, p);
            stock::SetTextureDimensions(e, nullptr, p.m_rows, p.m_cols);
            if (p.m_flags & 0x10000)
                stock::SetChooseRandomTexture(e, nullptr, 1);
            stock::SetMaterial(e, nullptr, &mat, shared->m_textures[bind::ParticleTexture(shared, p)]);
            if (bind::ModelSide* side = bind::Newer(shared); side && bind::RefractionParticle(p))
                bind::NoteOnce(*side, bind::kNoteRefraction, shared->m_fileName,
                               bind::g_switches.refractionParticles ? "refraction particles drawn as plain particles (RefractionParticles)"
                                                                    : "refraction particles not emitted (RefractionParticles off)");

            CParticleEmitter2_Params& params = e->m_params;
            params.m_colorTrack = &p.m_colorTrack;
            params.m_alphaTrack = &p.m_alphaTrack;
            params.m_scaleTrack = &p.m_scaleTrack;
            params.m_headCellTrack = &p.m_headCellTrack;
            params.m_tailCellTrack = &p.m_tailCellTrack;
            Copy(params.m_scaleVariationX, p.m_scaleVariation.x);
            Copy(params.m_scaleVariationY, p.m_scaleVariation.y);
            if (CM2Model* source = self->m_model30)
                if (CParticleEmitter2* from = source->m_particleEmitters[i]; from->m_flags & 0x10)
                {
                    CImVector colors[3] = {};
                    stock::GetReplacementColors(from, nullptr, &colors[0], &colors[1], &colors[2]);
                    stock::SetParticleColors(e, nullptr, &colors[0], &colors[1], &colors[2]);
                }

            Copy(e->m_twinkleFPS, p.m_twinkleFPS);
            Copy(e->m_twinkleOnOff, p.m_twinkleOnOff);
            stock::SetTwinkleScale(e, nullptr, &p.m_twinkleScale);
            Copy(e->m_ivelScale, p.m_ivelScale);
            const CAaBox& tumble = p.m_tumble;
            Copy(e->m_tumbleBaseX, tumble.b.x);
            Copy(e->m_tumbleBaseY, tumble.b.y);
            Copy(e->m_tumbleBaseZ, tumble.b.z);
            e->m_tumbleSpanX = tumble.t.x - tumble.b.x;
            e->m_tumbleSpanY = tumble.t.y - tumble.b.y;
            e->m_tumbleSpanZ = tumble.t.z - tumble.b.z;
            Copy(e->m_drag, p.m_drag);
            Copy(params.m_initialSpin, p.m_initialSpin);
            Copy(params.m_initialSpinVariation, p.m_initialSpinVariation);
            Copy(params.m_spin, p.m_spin);
            Copy(params.m_spinVariation, p.m_spinVariation);
            Copy(e->m_windVectorX, p.m_windVector.x);
            Copy(e->m_windVectorY, p.m_windVector.y);
            Copy(e->m_windVectorZ, p.m_windVector.z);
            Copy(e->m_windTime, p.m_windTime);
            float speed1, scale1, speed2, scale2;
            CopyFloat(speed1, &p.m_followSpeed1);
            CopyFloat(scale1, &p.m_followScale1);
            CopyFloat(speed2, &p.m_followSpeed2);
            CopyFloat(scale2, &p.m_followScale2);
            stock::SetFollowParams(e, nullptr, speed1, scale1, speed2, scale2);
            e->m_priorityPlane = static_cast<uint32_t>(static_cast<int32_t>(p.m_priorityPlane));

            if (kind == kSpline)
                stock::SetSpline(e, nullptr, ArrayOf<const C3Vector>(p.m_spline.m_offset), p.m_spline.m_count);
            if (const char* name = NameOf(p.m_geometryMdl))
                stock::SetModel(e, nullptr, self->m_scene, name);
            if (const char* name = NameOf(p.m_recursionMdl))
                stock::CreateChildEmitters(e, nullptr, self->m_scene, name);
            char byId[bind::kNameSize];
            if (const char* name = bind::ParticleModel(shared, "GPID", i, byId))
                stock::SetModel(e, nullptr, self->m_scene, name);
            if (const char* name = bind::ParticleModel(shared, "RPID", i, byId))
                stock::CreateChildEmitters(e, nullptr, self->m_scene, name);
            stock::DetermineIfSimple(e, nullptr);
            self->m_particles[i].m_visibilityTrack.m_currentValue = 1;
        }
    }

    void FillRibbons(CM2Model* self, uint8_t* room)
    {
        const uint32_t count = self->m_shared->m_data->m_ribbons.m_count;
        if (!count)
            return;
        for (uint32_t i = 0; i < count; ++i)
            ZeroRibbon(self->m_ribbons[i]);
        std::memset(self->m_ribbonEmitters, 0, static_cast<size_t>(count) * 4);
        const uintptr_t base = reinterpret_cast<uintptr_t>(room);
        for (uint32_t i = 0; i < count; ++i)
            BuildRibbon(self, i, reinterpret_cast<CRibbonEmitter*>(base + i * kRibbonEmitterSize));
    }

    void FillParticles(CM2Model* self, uint8_t* room)
    {
        M2Data& d = *self->m_shared->m_data;
        const uint32_t count = d.m_particles.m_count;
        if (!count)
            return;
        for (uint32_t i = 0; i < count; ++i)
            stock::ParticleCtor(&self->m_particles[i], nullptr);
        std::memset(self->m_particleEmitters, 0, static_cast<size_t>(count) * 4);
        const uintptr_t base = reinterpret_cast<uintptr_t>(room);
        uint32_t used = 0;
        for (uint32_t i = 0; i < count; ++i)
        {
            M2Particle& p = format::ParticleAt(&d.m_particles, i);
            const uint8_t kind = p.m_emitterType;
            auto* e = reinterpret_cast<CParticleEmitter2*>(base + used);
            used += EmitterSize(kind);
            (kind == kSphere ? stock::SphereCtor : kind == kSpline ? stock::SplineCtor : stock::PlaneCtor)(e, nullptr);
            if (kind == kBone)
                MakeBoneEmitter(self, e, i);
            else if (kind != kPlane && kind != kSphere && kind != kSpline)
                UnknownKind(self, kind);
            self->m_particleEmitters[i] = e;
            e->m_flags &= ~0x1u;
            SetUp(self, e, p, i, kind);
        }
    }
}
