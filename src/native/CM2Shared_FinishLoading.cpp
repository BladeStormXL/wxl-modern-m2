// SPDX-License-Identifier: GPL-3.0-or-later
// CM2Shared::FinishLoading: parses a shared model's MD20 block once read. The client's own models go to the client's
// function. A newer model's arrays are parsed where they lie (its skeleton files' too, its skeleton's parent composed
// in), its streamed sequences named, its physics and particle extras read; what the rest cannot hold is refused with
// its reason.

#include "native/Natives.hpp"
#include "native/Skeletons.hpp"

#include "bind/ModelExtras.hpp"
#include "bind/ModelSide.hpp"
#include "bind/Newer.hpp"
#include "bind/Skeleton.hpp"
#include "bind/SkeletonParent.hpp"
#include "client/Types.hpp"
#include "format/Newer.hpp"
#include "physics/Physics.hpp"
#include "render/LightAttenuation.hpp"

#include "wxl/Log.hpp"
#include "wxl/offsets/CM2Shared.hpp"
#include "wxl/offsets/free/M.hpp"
#include "wxl/offsets/free/S.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <span>

namespace wxl_modern_m2::native
{
    using namespace wxl_modern_m2::client;

    namespace
    {
        namespace off = ::wxl::offsets;
        namespace stock
        {
            inline const auto SMemAlloc = reinterpret_cast<void*(__stdcall*)(size_t, const char*, int32_t, uint32_t)>(off::SMemAlloc);
            inline const auto CM2Shared_Initialize = reinterpret_cast<int32_t(__fastcall*)(CM2Shared*, void*)>(off::CM2Shared::Initialize);
        }

        using Clock = std::chrono::steady_clock;

        /// One of the client's array readers (cdecl): base, size, the header, the array. Non-zero once relocated.
        using Reader = int32_t(__cdecl*)(uint8_t* base, uint32_t size, M2Data* data, void* array);

        constexpr const char* kAllocFile = ".\\M2Shared.cpp";
        constexpr uint32_t kSharedLoaded = 0x1;     ///< CM2Shared::m_flags: parsed and set up
        constexpr uint32_t kModelPhysics = 0x20;    ///< M2Data::m_flags: the model has a physics rig
        constexpr uint32_t kModelClientBits = 0x60; ///< M2Data::m_flags the client's set-up takes for its own
        constexpr uint32_t kSequenceHeld = 0x20;    ///< M2Sequence::m_flags: its keys are in the model's file
        constexpr uint16_t kNoLoop = 0xFFFF;        ///< a track on no global loop
        constexpr uint16_t kPointLight = 1;
        constexpr uint32_t kMaxSetAside = 64;

        /// Skeletons whose parent (SKPD) was set aside, by their first file's FileDataID, for the process's life.
        uint32_t g_setAside[kMaxSetAside];
        uint32_t g_setAsideCount = 0;

        bool IsSetAside(uint32_t fileDataId) { return std::find(g_setAside, g_setAside + g_setAsideCount, fileDataId) != g_setAside + g_setAsideCount; }

        void PutAside(uint32_t fileDataId)
        {
            if (g_setAsideCount < kMaxSetAside)
                g_setAside[g_setAsideCount++] = fileDataId;
        }

        double MillisecondsSince(Clock::time_point start)
        {
            return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        }

        int32_t Refused(const CM2Shared* self, const char* why)
        {
            bind::Refuse(self->m_fileName, why);
            return 0;
        }

        template <class T>
        const T* Pointer(uint32_t offset) { return reinterpret_cast<const T*>(static_cast<uintptr_t>(offset)); }

        /// The sequences whose keys are left to their own files (no kSequenceHeld), once parsed.
        uint32_t StreamedSequences(const M2Data& data)
        {
            const M2Sequence* sequences = Pointer<M2Sequence>(data.m_sequences.m_offset);
            uint32_t n = 0;
            for (uint32_t i = 0; i < data.m_sequences.m_count; ++i)
                n += !(sequences[i].m_flags & kSequenceHeld);
            return n;
        }

        template <class Array>
        bool ReadWith(uintptr_t reader, const bind::ArraySource& source, M2Data& data, Array& array)
        {
            return reinterpret_cast<Reader>(reader)(source.base, source.size, &data, &array) != 0;
        }

        /// A parent skeleton's arrays parsed as the client parses a model's: on a copy of the model's header whose seven
        /// skeleton arrays are emptied, then taken from the parent's file alone, each read from its chunk.
        const char* ParseParent(const M2Data& model, const bind::SkeletonFile& file, bind::ParentArrays& out)
        {
            M2Data copy = model;
            copy.m_loops = {};
            copy.m_sequences = {};
            copy.m_sequenceIdxHashById = {};
            copy.m_bones = {};
            copy.m_boneIndicesById = {};
            copy.m_attachments = {};
            copy.m_attachmentIndicesById = {};
            bind::Skeleton parentAlone{};
            parentAlone.files[0] = file;
            parentAlone.count = 1;
            bind::ArraySources sources{};
            if (const char* why = bind::TakeSkeletonArrays(copy, 0, parentAlone, sources))
                return why;
            if (!copy.m_sequences.m_count || !copy.m_bones.m_count)
                return "the parent skeleton holds no sequence or no bone";
            if (!bind::g_switches.streamedSequences &&
                !format::NewerSequencesEmbedded(copy, sources.sequences.base, sources.sequences.size))
                return "the parent skeleton's sequences stream from key files (.anim), read with StreamedSequences on";
            const bool read = ReadWith(off::M2Init_M2Loop, sources.sequences, copy, copy.m_loops) &&
                              ReadWith(off::M2Init_M2Sequence, sources.sequences, copy, copy.m_sequences) &&
                              ReadWith(off::M2Init_unsigned_short, sources.sequences, copy, copy.m_sequenceIdxHashById) &&
                              ReadWith(off::M2Init_M2CompBone, sources.bones, copy, copy.m_bones) &&
                              (!copy.m_attachments.m_count ||
                               ReadWith(off::M2Init_M2Attachment, sources.attachments, copy, copy.m_attachments));
            if (!read)
                return "the client's readers do not take the parent skeleton's arrays";
            out = bind::ParentArrays{copy.m_loops, copy.m_sequences, copy.m_sequenceIdxHashById, copy.m_bones, copy.m_attachments};
            return nullptr;
        }

        /// Makes the parent's sequences the model's too, or says why not.
        const char* TryParent(const CM2Shared* self, bind::ModelSide& side, uint32_t parentId, bind::ParentUse& use)
        {
            bind::Skeleton& skeleton = *side.skeleton;
            if (skeleton.count == 1)
                if (const char* why = ReadSkeletonFile(self, side, parentId))
                    return why;
            if (skeleton.count < 2 || skeleton.files[1].fileDataId != parentId)
                return "the skeleton's second file is not its parent";
            if (bind::ParentSkeletonId(skeleton.files[1].File()))
                return "the parent skeleton has a parent of its own";
            bind::ParentArrays parent{};
            if (const char* why = ParseParent(*self->m_data, skeleton.files[1], parent))
                return why;
            const std::span<const uint8_t> events = bind::ChunkOf(side, "PEDC");
            const std::span<const uint8_t> bounds = bind::ChunkOf(side, "PSBC");
            // The event times are rewritten where they lie, in the model's own buffer.
            const std::span<uint8_t> eventsInPlace(const_cast<uint8_t*>(events.data()), events.size());
            return bind::ComposeWithParent(*self->m_data, parent, eventsInPlace, bounds, bind::g_switches.skeletonParentPivots,
                                           skeleton, use);
        }

        /// The model's skeleton given its parent's (SKPD) sequences, or the parent set aside for good.
        void ComposeParent(const CM2Shared* self, bind::ModelSide& side)
        {
            bind::Skeleton* skeleton = side.skeleton;
            if (!skeleton || !skeleton->count || skeleton->ownSequences)
                return;
            const uint32_t first = skeleton->files[0].fileDataId;
            const uint32_t parentId = bind::ParentSkeletonId(skeleton->files[0].File());
            if (!parentId || IsSetAside(first))
                return;
            const Clock::time_point start = Clock::now();
            const bool readHere = skeleton->count == 1;
            bind::ParentUse use;
            const char* why = TryParent(self, side, parentId, use);
            g_parentUnused = why;
            if (!why)
            {
                wxl::Log::Info("models: {}: its skeleton's parent (FileDataID {}) gives it its sequences: {} own, {} of the parent "
                               "({} streamed, {} aliases of its own); {} tracks hold both ({} on its global loops, {} on the "
                               "parent's, {} of another interpolation), {} events timed from PEDC ({} left untimed), bounds from "
                               "PSBC {}, attachments {}, {} bytes beside; pivots up to {:.4f} apart ({} bones past 0.001), {} "
                               "bones found at another index",
                               self->m_fileName, parentId, use.own, use.parents, use.parentsStreamed, use.aliasesOfOwn,
                               use.tracks, use.ownLoops, use.parentLoops, use.interpolations, use.events, use.eventsLeft,
                               use.bounds ? "yes" : "no", use.attachments ? "both" : "its own", use.roomBytes, use.pivot,
                               use.pivotsApart, use.moved);
                return;
            }
            wxl::Log::Warn("models: {}: its skeleton's parent (FileDataID {}) not used ({:.1f} ms): {}", self->m_fileName, parentId,
                           MillisecondsSince(start), why);
            if (readHere && skeleton->count == 2)
            {
                FreeA16(skeleton->files[1].bytes);
                skeleton->bytes -= skeleton->files[1].size;
                skeleton->files[1] = bind::SkeletonFile{};
                skeleton->count = 1;
            }
            PutAside(first);
        }

        /// Reads the parents of the last skeleton file while a streamed sequence has no key file named; then a streamed
        /// sequence still named by none whose tracks hold no key is marked as holding them (bind::HoldKeylessSequences),
        /// and one that has keys is told: it will not play.
        void NameStreamedSequences(const CM2Shared* self, bind::ModelSide& side)
        {
            M2Data& data = *self->m_data;
            const std::span<const uint8_t> afid = bind::ChunkOf(side, "AFID");
            uint32_t missing = 0;
            bool named = bind::EveryStreamedSequenceNamed(data, afid, side.skeleton, missing);
            while (!named && side.skeleton && side.skeleton->count && side.skeleton->count < bind::kMaxSkeletons)
            {
                const bind::Skeleton& skeleton = *side.skeleton;
                const uint32_t parentId = bind::ParentSkeletonId(skeleton.files[skeleton.count - 1].File());
                if (!parentId)
                    break;
                if (const char* why = ReadSkeletonFile(self, side, parentId))
                {
                    wxl::Log::Warn("models: {}: the skeleton parent (FileDataID {}) naming its streamed sequences not read: {}",
                                   self->m_fileName, parentId, why);
                    break;
                }
                named = bind::EveryStreamedSequenceNamed(data, afid, side.skeleton, missing);
            }
            if (named)
                return;
            // Cameras and particles are parsed at their newer strides (Records; FinishNewer refuses them without it).
            const uint32_t stride = bind::g_switches.records ? 1u : 0u;
            if (const uint32_t held = bind::HoldKeylessSequences(data, afid, side.skeleton, stride * format::kCameraStride,
                                                                 stride * format::kParticleStride))
            {
                wxl::Log::Info("models: {}: {} streamed sequences name no key file and hold no key: played from the model",
                               self->m_fileName, held);
                named = bind::EveryStreamedSequenceNamed(data, afid, side.skeleton, missing);
            }
            if (named || missing >= data.m_sequences.m_count)
                return;
            const M2Sequence& sequence = Pointer<M2Sequence>(data.m_sequences.m_offset)[missing];
            wxl::Log::Warn("models: {}: streamed sequence {} (id {}, variation {}) has no key file named (AFID): it will not play",
                           self->m_fileName, missing, sequence.m_id, sequence.m_variationIndex);
        }

        void TellSkeleton(const CM2Shared* self, const bind::ModelSide& side, Clock::time_point start)
        {
            const bind::Skeleton* skeleton = side.skeleton;
            if (!skeleton || !skeleton->count)
                return;
            const M2Data& data = *self->m_data;
            const uint32_t lastParent = bind::ParentSkeletonId(skeleton->files[skeleton->count - 1].File());
            char parentNote[96] = "";
            if (lastParent)
                std::snprintf(parentNote, sizeof parentNote, "; the sequences of its last file's parent (FileDataID %u) are not its own",
                              lastParent);
            wxl::Log::Info("models: {}: {} skeleton files ({} bytes, {:.1f} ms): {} bones, {} key bones, {} sequences ({} streamed), "
                           "{} attachments{}",
                           self->m_fileName, skeleton->count, skeleton->bytes, MillisecondsSince(start), data.m_bones.m_count,
                           data.m_boneIndicesById.m_count, data.m_sequences.m_count, StreamedSequences(data),
                           data.m_attachments.m_count, parentNote);
        }

        /// A track's first key in the first sequence, or 0 when it has none there.
        float FirstKey(const M2Track_float& track, const M2Data& data)
        {
            if (!track.m_sequenceKeys.m_count)
                return 0.0f;
            if (track.m_loopIndex == kNoLoop &&
                (!data.m_sequences.m_count || !(Pointer<M2Sequence>(data.m_sequences.m_offset)[0].m_flags & kSequenceHeld)))
                return 0.0f;
            const M2Array_float& keys = Pointer<M2Array_float>(track.m_sequenceKeys.m_offset)[0];
            if (!keys.m_count)
                return 0.0f;
            float v = 0.0f;
            std::memcpy(&v, Pointer<uint8_t>(keys.m_offset), sizeof v);
            return v;
        }

        /// Logs what the model's point lights reach by their file (nothing written).
        void TellLights(const CM2Shared* self)
        {
            const M2Data& data = *self->m_data;
            const M2Light* lights = Pointer<M2Light>(data.m_lights.m_offset);
            uint32_t points = 0, reaching = 0, others = 0;
            float nearestEnd = 0.0f, farthestEnd = 0.0f;
            for (uint32_t i = 0; i < data.m_lights.m_count; ++i)
            {
                if (lights[i].m_type != kPointLight)
                {
                    ++others;
                    continue;
                }
                const float start = FirstKey(lights[i].m_attenuationStart, data);
                const float end = FirstKey(lights[i].m_attenuationEnd, data);
                render::Attenuation terms;
                reaching += render::FileAttenuation(start, end, terms);
                nearestEnd = points ? std::min(nearestEnd, end) : end;
                farthestEnd = points ? std::max(farthestEnd, end) : end;
                ++points;
            }
            wxl::Log::Info("models: {}: {} point lights, {} of a reach their file gives (ends {:.2f} to {:.2f}), {}; {} other lights",
                           self->m_fileName, points, reaching, nearestEnd, farthestEnd,
                           bind::g_switches.newerLightAttenuation ? "drawn with it (NewerLightAttenuation)" : "drawn with the client's terms",
                           others);
        }

        /// The particles' extras, and a note when some gravity pulls sideways.
        void BuildParticleExtras(const CM2Shared* self, bind::ModelSide& side)
        {
            bind::FreeExtras(side.extras); // a parse asked again
            side.extras = bind::BuildExtras(*self->m_data, bind::FileOf(side), format::kParticleStride);
            for (uint32_t i = 0; side.extras && i < side.extras->particles; ++i)
                if (side.extras->particle[i].sidewaysGravity)
                {
                    bind::NoteOnce(side, bind::kNoteGravity, self->m_fileName,
                                   "particles' sideways gravity dropped: the client's emitter pulls along the vertical alone");
                    break;
                }
        }

        /// The end both paths share once parsed: the client's set-up, then room for the streamed sequences' buffers.
        int32_t Complete(CM2Shared* self)
        {
            if (!stock::CM2Shared_Initialize(self, nullptr))
                return 0;
            const uint32_t streamed = StreamedSequences(*self->m_data);
            self->m_lowPrioritySequenceBuffers =
                static_cast<uint8_t**>(stock::SMemAlloc(static_cast<size_t>(streamed) * sizeof(uint8_t*), kAllocFile, 0, 8));
            self->m_lowPrioritySequenceCapacity = streamed;
            self->m_flags |= kSharedLoaded;
            self->m_lowPrioritySequenceCount = 0;
            return 1;
        }

        int32_t FinishNewer(CM2Shared* self, bind::ModelSide& side)
        {
            const Clock::time_point start = Clock::now();
            M2Data& data = *self->m_data;
            uint8_t* block = reinterpret_cast<uint8_t*>(self->m_data);
            const uint32_t size = self->m_fileSize;

            if (!bind::g_switches.records && (data.m_particles.m_count || data.m_cameras.m_count))
                return Refused(self, "its particles and cameras are read with the record readers in (Records)");
            const std::span<const uint8_t> skid = bind::ChunkOf(side, "SKID");
            const bool hasSkeleton = !skid.empty();
            if (hasSkeleton && !bind::g_switches.skeletons)
                return Refused(self, "it has a skeleton file (SKID, .skel), read with Skeletons on");
            if (hasSkeleton && (!side.skeleton || !side.skeleton->count))
                if (const char* why = ReadSkeletonFile(self, side, bind::IdAt(skid, 0)))
                    return Refused(self, why);
            bind::ArraySources sources{};
            if (hasSkeleton)
                if (const char* why = bind::TakeSkeletonArrays(data, size, *side.skeleton, sources))
                    return Refused(self, why);
            const bool sequencesApart = sources.sequences.base != nullptr;
            if (const char* why = bind::NewerSequenceRefusal(data, size, sequencesApart ? sources.sequences.base : block,
                                                             sequencesApart ? sources.sequences.size : size, hasSkeleton))
                return Refused(self, why);
            if (!M2InitNewer(block, size, data, true, sources, nullptr))
                return Refused(self, hasSkeleton ? "its MD20 block or its skeleton's chunks lie outside what this load reads "
                                                   "(versions 272 to 274, every array inside)"
                                                 : "its MD20 block lies outside what this load reads (versions 272 to 274, every "
                                                   "array inside)");

            if (hasSkeleton && bind::g_switches.skeletonParents)
                ComposeParent(self, side);
            NameStreamedSequences(self, side);
            if (hasSkeleton)
                TellSkeleton(self, side, start);
            if (data.m_flags & kModelPhysics)
                physics::Load(self, side);
            if (data.m_lights.m_count)
                TellLights(self);
            data.m_flags &= ~kModelClientBits;
            if (data.m_particles.m_count)
                BuildParticleExtras(self, side);
            return Complete(self);
        }
    }

    // CM2Shared::FinishLoading, Wow.exe 0x0083CF00 (thiscall).
    int32_t __fastcall CM2Shared_FinishLoading(CM2Shared* self, void* /* edx */)
    {
        if (self->m_flags & kSharedLoaded)
            return 1;
        bind::ModelSide* side = bind::Newer(self);
        if (!side)
            return g_original.finishLoading(self, nullptr);
        return FinishNewer(self, *side);
    }
}
