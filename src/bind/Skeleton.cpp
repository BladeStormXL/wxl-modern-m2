// SPDX-License-Identifier: GPL-3.0-or-later
// A newer model's skeleton files and its streamed sequences' chunks (bind/Skeleton.hpp).

#include "bind/Skeleton.hpp"

#include "wxl/formats/Chunks.hpp"

#include <cstring>
#include <vector>

namespace wxl_modern_m2::bind
{
    namespace
    {
        uint32_t U32(std::span<const uint8_t> b, size_t at)
        {
            uint32_t v = 0;
            if (at + 4 <= b.size())
                std::memcpy(&v, b.data() + at, 4);
            return v;
        }

        uint32_t& Field(client::M2Data& block, uint32_t at) { return *reinterpret_cast<uint32_t*>(reinterpret_cast<uint8_t*>(&block) + at); }

        /// One array the skeleton chunks hold: its offset in the chunk's header and in the MD20 header.
        struct Moved
        {
            uint32_t inChunk, inBlock;
        };
        /// SKS1 (the .skel file): global loops, sequences, sequence lookups. SKB1: bones, key bone lookup.
        /// SKA1: attachments, attachment lookup. MD20 (gen M2Data): 0x14, 0x1C, 0x24; 0x2C, 0x34; 0xF0, 0xF8.
        constexpr Moved kSequences[] = {{0, 0x14}, {8, 0x1C}, {16, 0x24}};
        constexpr Moved kBones[] = {{0, 0x2C}, {8, 0x34}};
        constexpr Moved kAttachments[] = {{0, 0xF0}, {8, 0xF8}};

        template <size_t N>
        const char* Take(client::M2Data& block, const Skeleton& skeleton, const char (&tag)[5], const Moved (&moved)[N],
                         ArraySource& source)
        {
            for (uint32_t f = 0; f < skeleton.count; ++f)
            {
                const std::span<const uint8_t> chunk = SkeletonChunk(skeleton.files[f].File(), tag);
                if (chunk.empty())
                    continue;
                if (chunk.size() < moved[N - 1].inChunk + 8)
                    return "a skeleton chunk is shorter than its header";
                for (const Moved& m : moved)
                    if (Field(block, m.inBlock))
                        return "its MD20 block holds bones, sequences or attachments its skeleton file holds too";
                for (const Moved& m : moved)
                {
                    Field(block, m.inBlock) = U32(chunk, m.inChunk);
                    Field(block, m.inBlock + 4) = U32(chunk, m.inChunk + 4);
                }
                source = {const_cast<uint8_t*>(chunk.data()), static_cast<uint32_t>(chunk.size()), true};
                return nullptr;
            }
            return nullptr; // no skeleton holds it: the block's own (empty or not)
        }

        const uint32_t* Afid(std::span<const uint8_t> afid, uint16_t id, uint16_t variation, uint32_t& out)
        {
            for (size_t at = 0; at + 8 <= afid.size(); at += 8)
            {
                uint16_t i, v;
                std::memcpy(&i, afid.data() + at, 2);
                std::memcpy(&v, afid.data() + at + 2, 2);
                if (i == id && v == variation)
                {
                    std::memcpy(&out, afid.data() + at + 4, 4);
                    return &out;
                }
            }
            return nullptr;
        }

        /// The per-sequence arrays of one track for sequence `index` (times, then keys of `keySize` bytes, or no keys).
        bool TrackFits(const uint8_t* track, uint32_t index, std::span<const uint8_t> chunk, uint32_t keySize)
        {
            // A track of a global loop is the client's to relocate (M2ModelHeader::FixupAnimationBlockOffsets).
            uint16_t loop;
            std::memcpy(&loop, track + 2, 2);
            if (loop != 0xFFFF)
                return true;
            auto fits = [&](uint32_t arrayAt, uint32_t element) {
                uint32_t count, pointer;
                std::memcpy(&count, track + arrayAt, 4);
                std::memcpy(&pointer, track + arrayAt + 4, 4);
                if (index >= count)
                    return true;
                const auto* entry = reinterpret_cast<const uint32_t*>(static_cast<uintptr_t>(pointer)) + 2 * index;
                const uint64_t n = entry[0], at = entry[1];
                return !n || at + n * element <= chunk.size();
            };
            return fits(4, 4) && (!keySize || fits(12, keySize));
        }

        /// The records of one array of the parsed block: each record's tracks at their offsets and key sizes.
        struct Tracks
        {
            uint32_t header, stride;
            uint32_t at[4], keySize[4];
            uint32_t count;
        };
    }

    std::span<const uint8_t> SkeletonChunk(std::span<const uint8_t> file, const char (&tag)[5])
    {
        wxl::formats::Chunk c;
        if (wxl::formats::Chunks(file).Find(wxl::formats::Tag(tag, wxl::formats::TagOrder::AsRead), c))
            return c.data;
        return {};
    }

    uint32_t ParentSkeletonId(std::span<const uint8_t> file)
    {
        const std::span<const uint8_t> pd = SkeletonChunk(file, "SKPD"); // SKPD: parent at +8
        return pd.size() >= 12 ? U32(pd, 8) : 0;
    }

    const char* TakeSkeletonArrays(client::M2Data& block, uint32_t, const Skeleton& skeleton, ArraySources& sources)
    {
        if (const char* why = Take(block, skeleton, "SKS1", kSequences, sources.sequences))
            return why;
        if (const char* why = Take(block, skeleton, "SKB1", kBones, sources.bones))
            return why;
        return Take(block, skeleton, "SKA1", kAttachments, sources.attachments);
    }

    uint32_t AnimFileId(std::span<const uint8_t> modelAfid, const Skeleton* skeleton, uint16_t id, uint16_t variation,
                        bool parents)
    {
        uint32_t fdid = 0;
        if (!parents && Afid(modelAfid, id, variation, fdid) && fdid)
            return fdid;
        for (uint32_t f = parents ? 1 : 0; skeleton && f < skeleton->count; ++f)
            if (Afid(SkeletonChunk(skeleton->files[f].File(), "AFID"), id, variation, fdid) && fdid)
                return fdid;
        return 0;
    }

    namespace
    {
        /// The sequence whose keys sequence i plays: i, or for an alias (0x40) its source, followed as
        /// CM2Shared::LoadLowPrioritySequence (0x0083DA10) follows m_aliasNext.
        uint32_t KeySource(const client::M2Sequence* sequences, uint32_t count, uint32_t i)
        {
            uint32_t source = i;
            for (uint32_t guard = 0; (sequences[source].m_flags & 0x40) && guard < count; ++guard)
                source = sequences[source].m_aliasNext < count ? sequences[source].m_aliasNext : source;
            return source;
        }

        /// Whether a key file is named for sequence `source` (a parent's sequence in its parent's files).
        bool KeyFileNamed(const client::M2Sequence* sequences, uint32_t count, std::span<const uint8_t> modelAfid,
                          const Skeleton* skeleton, uint32_t source)
        {
            const bool parents = skeleton && skeleton->ownSequences && source >= skeleton->ownSequences && source < count;
            return AnimFileId(modelAfid, skeleton, sequences[source].m_id, sequences[source].m_variationIndex, parents) != 0;
        }

        /// Whether one track holds keys for sequence `index`: on no global loop, its times (or keys, `tables` 2) have
        /// an entry for that sequence that counts one. No size check of its own: the track's tables are those the
        /// parse (native/M2InitNewer.cpp, the client's readers) already relocated and bounded within the block.
        bool TrackKeys(const uint8_t* track, uint32_t index, uint32_t tables)
        {
            uint16_t loop;
            std::memcpy(&loop, track + 2, 2);
            if (loop != 0xFFFF)
                return false;
            for (uint32_t a = 0; a < tables; ++a)
            {
                uint32_t count, pointer;
                std::memcpy(&count, track + 4 + 8 * a, 4);
                std::memcpy(&pointer, track + 8 + 8 * a, 4);
                if (index < count && pointer &&
                    reinterpret_cast<const uint32_t*>(static_cast<uintptr_t>(pointer))[2 * index] != 0)
                    return true;
            }
            return false;
        }
    }

    bool EveryStreamedSequenceNamed(const client::M2Data& data, std::span<const uint8_t> modelAfid, const Skeleton* skeleton,
                                    uint32_t& firstMissing)
    {
        const auto* sequences = reinterpret_cast<const client::M2Sequence*>(static_cast<uintptr_t>(data.m_sequences.m_offset));
        const uint32_t count = data.m_sequences.m_count;
        for (uint32_t i = 0; i < count; ++i)
        {
            if (sequences[i].m_flags & 0x20)
                continue;
            if (!KeyFileNamed(sequences, count, modelAfid, skeleton, KeySource(sequences, count, i)))
            {
                firstMissing = i;
                return false;
            }
        }
        return true;
    }

    bool SequenceHasKeys(const client::M2Data& data, uint32_t index, uint32_t cameraStride, uint32_t particleStride)
    {
        // Track offsets in each record (gen Types: M2CompBone 0x10/0x24/0x38; M2Attachment 0x14; M2Event 0x18, times
        // only; M2Color 0/0x14; M2TextureWeight 0; M2TextureTransform 0/0x14/0x28; M2Light 0x10 to 0x88; M2Ribbon
        // 0x24/0x38/0x4C/0x60/0x84/0x98; M2Particle's M2Track ones 0x34 to 0xF0 and 0x1C8, its M2PartTrack ones
        // being on the particle's age, not on a sequence; the newer M2Camera 0x0C/0x2C/0x4C/0x60, format/Newer.hpp).
        // No size check of its own: `data` is parsed (native/M2InitNewer.cpp), its record arrays and their tracks'
        // tables already relocated and bounded within the block by that parse; this only reads what it made pointers.
        struct Kind
        {
            uint32_t header, stride, tables;
            uint32_t at[11];
            uint32_t count;
        };
        const Kind kinds[] = {
            {0x2C, 0x58, 2, {0x10, 0x24, 0x38}, 3},
            {0xF0, 0x28, 2, {0x14}, 1},
            {0x100, 0x24, 1, {0x18}, 1},
            {0x48, 0x28, 2, {0, 0x14}, 2},
            {0x58, 0x14, 2, {0}, 1},
            {0x60, 0x3C, 2, {0, 0x14, 0x28}, 3},
            {0x108, 0x9C, 2, {0x10, 0x24, 0x38, 0x4C, 0x60, 0x74, 0x88}, 7},
            {0x120, 0xB0, 2, {0x24, 0x38, 0x4C, 0x60, 0x84, 0x98}, 6},
            {0x110, cameraStride, 2, {0x0C, 0x2C, 0x4C, 0x60}, 4},
            {0x128, particleStride, 2, {0x34, 0x48, 0x5C, 0x70, 0x84, 0x98, 0xB0, 0xC8, 0xDC, 0xF0, 0x1C8}, 11},
        };
        const auto* block = reinterpret_cast<const uint8_t*>(&data);
        for (const Kind& k : kinds)
        {
            uint32_t count, pointer;
            std::memcpy(&count, block + k.header, 4);
            std::memcpy(&pointer, block + k.header + 4, 4);
            if (!count)
                continue;
            if (!k.stride || !pointer)
                return true; // records whose layout is not known here: taken as keyed
            const auto* records = reinterpret_cast<const uint8_t*>(static_cast<uintptr_t>(pointer));
            for (uint32_t r = 0; r < count; ++r)
                for (uint32_t t = 0; t < k.count; ++t)
                    if (TrackKeys(records + static_cast<size_t>(r) * k.stride + k.at[t], index, k.tables))
                        return true;
        }
        return false;
    }

    uint32_t HoldKeylessSequences(client::M2Data& data, std::span<const uint8_t> modelAfid, const Skeleton* skeleton,
                                  uint32_t cameraStride, uint32_t particleStride)
    {
        auto* sequences = reinterpret_cast<client::M2Sequence*>(static_cast<uintptr_t>(data.m_sequences.m_offset));
        const uint32_t count = data.m_sequences.m_count;
        uint32_t held = 0;
        // Decided for every sequence before any is marked: an alias's source must still read as streamed.
        std::vector<uint8_t> hold(count, 0);
        for (uint32_t i = 0; i < count; ++i)
        {
            if (sequences[i].m_flags & 0x20)
                continue;
            const uint32_t source = KeySource(sequences, count, i);
            // An alias is held only if neither its source nor its own index has a key: which of the two the client's
            // evaluators index when the alias plays is not read here.
            hold[i] = !KeyFileNamed(sequences, count, modelAfid, skeleton, source) &&
                      !SequenceHasKeys(data, source, cameraStride, particleStride) &&
                      (source == i || !SequenceHasKeys(data, i, cameraStride, particleStride));
        }
        for (uint32_t i = 0; i < count; ++i)
            if (hold[i])
            {
                sequences[i].m_flags |= 0x20;
                ++held;
            }
        return held;
    }

    AnimChunks SplitAnim(std::span<uint8_t> file)
    {
        AnimChunks out{file, file, file, false};
        const uint32_t afm2 = wxl::formats::Tag("AFM2", wxl::formats::TagOrder::AsRead);
        const uint32_t afsb = wxl::formats::Tag("AFSB", wxl::formats::TagOrder::AsRead);
        const uint32_t afsa = wxl::formats::Tag("AFSA", wxl::formats::TagOrder::AsRead);
        // A raw file (the client's) starts with key data, never with one of these tags (a .anim file is
        // chunked either when the M2 header's 0x200000 flag is set or when the M2 has a .skel file).
        const uint32_t first = U32(file, 0);
        if (first != afm2 && first != afsb && first != afsa)
            return out;
        out.chunked = true;
        out.model = out.bones = out.attachments = {};
        for (const wxl::formats::Chunk& c : wxl::formats::Chunks(std::span<const uint8_t>(file)))
        {
            std::span<uint8_t> data(const_cast<uint8_t*>(c.data.data()), c.data.size());
            if (c.tag == afm2)
                out.model = data;
            else if (c.tag == afsb)
                out.bones = data;
            else if (c.tag == afsa)
                out.attachments = data;
        }
        if (out.bones.empty())
            out.bones = out.model;
        if (out.attachments.empty())
            out.attachments = out.model;
        return out;
    }

    const char* AnimProblem(const client::M2Data& data, uint32_t index, const AnimChunks& chunks, uint32_t cameraStride,
                            bool skeletonOnly)
    {
        // Track offsets in each record (gen Types: M2CompBone 0x10/0x24/0x38; M2Attachment 0x14; M2Event 0x18, times
        // only; M2Color 0/0x14; M2TextureWeight 0; M2TextureTransform 0/0x14/0x28; the newer M2Camera 0x0C/0x2C/
        // 0x4C/0x60, format/Newer.hpp kCameraTracks), the keys' sizes (C3Vector 12, M2CompQuat 8, uint8 1, fixed16 2,
        // C4Quaternion 16, M2SplineKey<C3Vector> 36, M2SplineKey<float> 12).
        const Tracks bones{0x2C, 0x58, {0x10, 0x24, 0x38}, {12, 8, 12}, 3};
        const Tracks attachments{0xF0, 0x28, {0x14}, {1}, 1};
        const Tracks events{0x100, 0x24, {0x18}, {0}, 1};
        const Tracks colors{0x48, 0x28, {0, 0x14}, {12, 2}, 2};
        const Tracks weights{0x58, 0x14, {0}, {2}, 1};
        const Tracks transforms{0x60, 0x3C, {0, 0x14, 0x28}, {12, 16, 12}, 3};
        const Tracks cameras{0x110, cameraStride, {0x0C, 0x2C, 0x4C, 0x60}, {36, 36, 12, 12}, 4};
        struct Kind
        {
            const Tracks* tracks;
            std::span<uint8_t> chunk;
            const char* what;
        };
        const Kind kinds[] = {
            {&bones, chunks.bones, "a bone's keys lie past their chunk"},
            {&attachments, chunks.attachments, "an attachment's keys lie past their chunk"},
            {&events, chunks.model, "an event's times lie past their chunk"},
            {&colors, chunks.model, "a colour's keys lie past their chunk"},
            {&weights, chunks.model, "a texture weight's keys lie past their chunk"},
            {&transforms, chunks.model, "a texture transform's keys lie past their chunk"},
            {&cameras, chunks.model, "a camera's keys lie past their chunk"},
        };
        const auto* block = reinterpret_cast<const uint8_t*>(&data);
        for (const Kind& k : kinds)
        {
            if (!k.tracks->stride || (skeletonOnly && k.tracks != &bones && k.tracks != &attachments))
                continue;
            uint32_t count, pointer;
            std::memcpy(&count, block + k.tracks->header, 4);
            std::memcpy(&pointer, block + k.tracks->header + 4, 4);
            const auto* records = reinterpret_cast<const uint8_t*>(static_cast<uintptr_t>(pointer));
            for (uint32_t r = 0; r < count; ++r)
                for (uint32_t t = 0; t < k.tracks->count; ++t)
                    if (!TrackFits(records + static_cast<size_t>(r) * k.tracks->stride + k.tracks->at[t], index, k.chunk,
                                   k.tracks->keySize[t]))
                        return k.what;
        }
        return nullptr;
    }

    void FreeSkeleton(Skeleton* skeleton, void(__cdecl* freeA16)(void*))
    {
        if (!skeleton)
            return;
        for (uint32_t f = 0; f < skeleton->count; ++f)
            if (skeleton->files[f].bytes)
                freeA16(skeleton->files[f].bytes);
        delete[] skeleton->room;
        delete skeleton;
    }
}
