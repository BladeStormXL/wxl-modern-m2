// SPDX-License-Identifier: GPL-3.0-or-later
// The bone emitter (a newer record's emitter kind 4), which the client lacks: a plane emitter built in the model's
// block, followed by the model that owns it and its record's index (kBoneSize in all), whose virtual table is the
// plane's with its particle maker replaced. That maker lets the plane's make the particle (age, seeds, the spread of
// the record's width and length, the velocity of its speed, latitude and longitude, projection, inherited velocity),
// then moves it by where the bone generator puts it (render/particles/BoneGenerator.hpp): a bone of the model the
// owner is attached to, or of the owner when it is attached to none, the owner's emitter bone and record position
// taken out, so the particle lands on that bone in whatever space the emitter keeps its particles. Without a usable
// skeleton (no bones, no matrices, an emitter bone of no inverse) the particle stays where the plane put it.
//
// A model particle (CParticle2_Model) goes through the same maker: the client's makes it by calling slot 2 first.
// A copy the client clones from such an emitter (Clone, slot 4) is the plane's own: it emits as a plane.

#include "native/CM2Model_InitializeLoaded.hpp"

#include "client/Types.hpp"
#include "format/Records.hpp"
#include "render/particles/BoneGenerator.hpp"

#include "wxl/Log.hpp"
#include "wxl/offsets/CRandom.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace wxl_modern_m2::native::loaded
{
    namespace
    {
        using namespace client;
        namespace bones = render::particles::bones;

        /// What follows the plane emitter in the block.
        struct BoneExtra
        {
            CM2Model* owner;
            uint32_t index; ///< the owner's particle record
        };
        static_assert(kPlaneSize + sizeof(BoneExtra) == kBoneSize);

        /// The head of a CParticle2 (and of a CParticle2_Model, which starts with one).
        struct ParticleHead
        {
            float age;
            C3Vector position;
            C3Vector velocity;
        };
        static_assert(offsetof(ParticleHead, position) == 0x4);

        /// CParticleEmitter2::m_flags: particles kept in the emitter's space; particles snapped to the ground.
        constexpr uint32_t kLocalSpace = 0x200, kProject = 0x40000;

        /// The virtual table's entries (CParticleEmitter2 has eleven, MSVC's run-time type entry before them) and the
        /// slot of CreateParticle(CParticle2&, float, const C44Matrix&): MSVC lays an overload set out in reverse,
        /// so the CParticle2_Model one is slot 1 (0x009799C0, which calls slot 2 first).
        constexpr uint32_t kSlots = 11, kCreateSlot = 2;

        using CreateFn = void(__fastcall*)(CParticleEmitter2*, void*, ParticleHead*, float, const C44Matrix*);
        const auto Random = reinterpret_cast<uint32_t(__cdecl*)(CRndSeed*)>(::wxl::offsets::CRandom::uint32);
        const auto ProjectParticle = reinterpret_cast<void(__fastcall*)(CParticleEmitter2*, void*, ParticleHead*)>(off::CParticleEmitter2::ProjectParticle);

        BoneExtra& ExtraOf(CParticleEmitter2* e) { return *reinterpret_cast<BoneExtra*>(reinterpret_cast<uint8_t*>(e) + kPlaneSize); }

        void __fastcall CreateOnBones(CParticleEmitter2* e, void*, ParticleHead* particle, float time, const C44Matrix* transform);

        /// The plane's table with the maker replaced, made from the first plane emitter seen.
        struct Table
        {
            void* const* from = nullptr;
            void* entries[kSlots + 1] = {};

            explicit Table(void* const* plane) : from(plane)
            {
                for (uint32_t k = 0; k <= kSlots; ++k)
                    entries[k] = plane[static_cast<int32_t>(k) - 1];
                entries[1 + kCreateSlot] = reinterpret_cast<void*>(&CreateOnBones);
            }
            void* const* Vtable() const { return entries + 1; }
            CreateFn PlaneCreate() const { return reinterpret_cast<CreateFn>(from[kCreateSlot]); }
        };

        const Table& TableFor(void* const* plane)
        {
            static const Table table(plane);
            return table;
        }

        /// The skeleton the particles are born on: the owner's parent's when it has one in the same scene that is
        /// loaded, else the owner's own.
        bones::Skeleton SkeletonOf(const CM2Model* owner)
        {
            auto of = [](const CM2Model* m) {
                bones::Skeleton s;
                if (!m || !(m->m_fFlags & kInitialized) || !m->m_boneMatrices || !m->m_shared || !m->m_shared->m_data)
                    return s;
                const M2Data& d = *m->m_shared->m_data;
                s.matrices = m->m_boneMatrices;
                s.bones = reinterpret_cast<const M2CompBone*>(static_cast<uintptr_t>(d.m_bones.m_offset));
                s.count = s.bones ? d.m_bones.m_count : 0;
                return s;
            };
            const CM2Model* parent = owner->m_attachParent;
            if (parent && parent->m_scene == owner->m_scene)
                if (const bones::Skeleton s = of(parent); s.count)
                    return s;
            return of(owner);
        }

        void __fastcall CreateOnBones(CParticleEmitter2* e, void*, ParticleHead* particle, float time, const C44Matrix* transform)
        {
            const Table& table = TableFor(nullptr);
            table.PlaneCreate()(e, nullptr, particle, time, transform);

            const BoneExtra& extra = ExtraOf(e);
            CM2Model* owner = extra.owner;
            if (!owner || !owner->m_boneMatrices || !owner->m_shared || !owner->m_shared->m_data)
                return;
            M2Data& d = *owner->m_shared->m_data;
            if (extra.index >= d.m_particles.m_count)
                return;
            const M2Particle& record = format::ParticleAt(&d.m_particles, extra.index);
            if (record.m_boneIndex >= d.m_bones.m_count)
                return;
            const bones::Skeleton skeleton = SkeletonOf(owner);
            if (!skeleton.count)
                return;

            const uint32_t bone = bones::Pick(Random(&e->m_random), skeleton.count);
            const float t = bones::Unit(Random(&e->m_random));
            const C3Vector view = bones::PointOf(skeleton, bone, record.m_flags & bones::kAlongBones, t);
            C3Vector local;
            if (!bones::InEmitter(owner->m_boneMatrices[record.m_boneIndex], record.m_position, view, local))
                return;

            C3Vector& at = particle->position;
            if (e->m_flags & kLocalSpace)
            {
                at.x += local.x, at.y += local.y, at.z += local.z;
                return;
            }
            const C3Vector moved = bones::Turn(*transform, local);
            at.x += moved.x, at.y += moved.y, at.z += moved.z;
            if (e->m_flags & kProject)
                ProjectParticle(e, nullptr, particle);
        }

        std::atomic<bool> g_toldBones{false}, g_toldTable{false};
    }

    bool MakeBoneEmitter(CM2Model* self, CParticleEmitter2* e, uint32_t index)
    {
        const Table& table = TableFor(e->vftable);
        if (table.from != e->vftable)
        {
            if (!g_toldTable.exchange(true))
                wxl::Log::Warn("models: {}: a bone particle emitter built on another plane table than the first: drawn as a plane emitter",
                               self->m_shared->m_fileName);
            return false;
        }
        e->vftable = table.Vtable();
        ExtraOf(e) = {self, index};
        if (!g_toldBones.exchange(true))
            wxl::Log::Info("models: {}: bone particle emitters (kind 4) emit from the bones of the model they are attached to (logged once)",
                           self->m_shared->m_fileName);
        return true;
    }
}
