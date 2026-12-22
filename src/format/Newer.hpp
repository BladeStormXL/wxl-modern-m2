// SPDX-License-Identifier: GPL-3.0-or-later
// What a newer model's file lays out otherwise than the client's, and the rules that follow from it, read from the data
// alone: the versions of its MD20 block, its records' strides and the offsets of their tracks, and which batches are
// which effect. No state: nothing here knows the model's side or the settings.

#pragma once

#include "client/Types.hpp"

#include "wxl/formats/Chunks.hpp"

#include <cstdint>
#include <cstring>

namespace wxl_modern_m2::format
{
    /// The versions of a chunked model's MD20 block this load reads.
    inline constexpr uint32_t kFirstNewer = 272, kLastNewer = 274;
    inline constexpr uint32_t kClientVersion = 264;

    inline constexpr uint32_t kTagMD21 = wxl::formats::Tag("MD21", wxl::formats::TagOrder::AsRead);

    /// Newer records' strides and the offsets of their tracks.
    inline constexpr uint32_t kParticleStride = 0x1EC;   ///< the client's 0x1DC record, then 16 bytes
    inline constexpr uint32_t kCameraStride = 0x74;      ///< fov became a track at the end
    inline constexpr uint32_t kCameraTracks[] = {0x0C, 0x2C, 0x4C}; ///< positions, target, roll
    inline constexpr uint32_t kCameraFovTrack = 0x60;

    /// The first version whose batches' geosetIndex is their second flags (BfA's files): before it the field holds
    /// geoset numbers (0, 1, 2, 3...), so its 0x2 says nothing there.
    inline constexpr uint32_t kFirstSecondFlags = 274;

    /// Whether a batch is a projected decal: a model of version 274 on whose batch has flag 0x2 of its second flags
    /// (the documented skin layout: flags2 0x2, projected). In the deployment every such batch is a decal's quad: ground
    /// decals, blood pools, caustics.
    inline bool ProjectedDecal(const client::M2Data& data, const client::M2Batch& batch)
    {
        return data.m_version >= kFirstSecondFlags && (batch.m_geosetIndex & 0x2);
    }

    /// Whether a batch is the client's mark of a layer merged into the batch before it (shader 0x8000, left out of
    /// every draw). A newer model's 0x8000 is its file's effect 0, drawn.
    inline bool MergedLayer(const client::M2Data& data, uint16_t shader) { return shader == 0x8000 && data.m_version < kFirstNewer; }

    /// Whether a newer batch's effect is an edge fade or a depth fade (retail 19, 21, 25, 33, 34, 35), whose
    /// programs the client does not have (render/EdgeFade.hpp: ours for 19, 21, 25 and 33).
    inline bool FadeEffect(uint16_t shader)
    {
        if (!(shader & 0x8000))
            return false;
        switch (shader & 0x7FFF)
        {
        case 19: case 21: case 25: case 33: case 34: case 35: return true;
        default: return false;
        }
    }

    /// Whether a batch is a newer model's fade effect.
    inline bool NewerFade(const client::M2Data& data, uint16_t shader) { return data.m_version >= kFirstNewer && FadeEffect(shader); }

    /// The program a newer effect the client lacks is drawn with: the nearest one the client ships, its added layer
    /// as the client's AddAlpha or Mod_Add (an effect of both texture coordinates on the first set draws its second
    /// texture on the second set, but for FirstSetEffect's), an environment-mapped one as the client's 0x8001. False for
    /// an effect left to the fallback.
    struct StandIn
    {
        const char* vertex;
        const char* pixel;
        uint32_t colorOp, alphaOp; ///< the fixed-function pass
    };
    inline bool StandInFor(uint32_t effect, StandIn& out)
    {
        switch (effect)
        {
        case 5: case 10: case 15: case 16: case 29: out = {"Diffuse_T1_T2", "Combiners_Opaque_AddAlpha", 0, 3}; return true;
        case 4: case 7: case 11: out = {"Diffuse_T1_Env", "Combiners_Mod_Add", 0, 0}; return true;
        case 13: out = {"Diffuse_T1_Env", "Combiners_Mod_Add", 0, 3}; return true;
        case 6: out = {"Diffuse_T1_T2", "Combiners_Mod_Add", 0, 0}; return true;
        // An environment-mapped one (its second texture on the sphere map) as the client's own 0x8001.
        case 8: case 12: case 17: case 20: case 24: out = {"Diffuse_T1_Env", "Combiners_Opaque_Mod2xNA_Alpha", 0, 3}; return true;
        case 14: out = {"Diffuse_T1_T2", "Combiners_Mod_Add", 0, 3}; return true;
        default: return false;
        }
    }

    /// Whether a newer effect drawn by its stand-in (StandInFor) has retail's VS_Diffuse_T1_T1, both textures on the
    /// first coordinate set (the documented skin layout, s_modelShaderEffect, 8.0.1: 5 Opaque_AddAlpha, 10
    /// Opaque_AddAlpha_Wgt, 14 Mod_AddAlpha_Wgt, 29 Illum), drawn with our vertex program of retail's (FirstSetEffects)
    /// in place of the stand-in's Diffuse_T1_T2: the files leave the second set at zero for such batches, so the
    /// stand-in read the second texture at its corner, one colour over the whole batch. The glow maps' corner is often
    /// grey (signpost01glow 0.47, moonglow 0.46): added after the light by Opaque_AddAlpha, the batch
    /// drew washed out, near white (Kul Tiras signposts, a pool whose glow map is moonglow). Effects 6 and
    /// 23 have their own (AddAlphaEffect, OpaqueAlphaEffect).
    inline bool FirstSetEffect(uint32_t effect)
    {
        switch (effect)
        {
        case 5: case 10: case 14: case 29: return true;
        default: return false;
        }
    }

    /// Whether a newer effect is retail's Combiners_Mod_AddAlpha (the documented skin layout, s_modelShaderEffect: 4
    /// with VS_Diffuse_T1_Env, 6 with VS_Diffuse_T1_T1), drawn with our programs of retail's (AddAlphaEffects);
    /// `firstSetTwice`: its second texture on the first coordinate set (VS_Diffuse_T1_T1).
    inline bool AddAlphaEffect(uint32_t effect, bool& firstSetTwice)
    {
        switch (effect)
        {
        case 4: firstSetTwice = false; return true;
        case 6: firstSetTwice = true; return true;
        default: return false;
        }
    }

    /// Whether a newer effect is retail's Combiners_Opaque_Alpha with VS_Diffuse_T1_T1 (effect 23: lerp(t0, t1, t1.a),
    /// both textures on the first coordinate set), drawn with our programs of retail's (OpaqueAlphaEffects). The
    /// program is retail's (12.1.7 combiners_uber_2_2, case 29); the effect's number (the documented skin layout,
    /// s_modelShaderEffect) is borne out by knife_1h_stratholme_d_03.m2: its one batch of effect 23 (textures 0 and 1,
    /// its second coordinate set all zero) is in the 3.3.5 file two batches on the first set, texture 0 opaque then
    /// texture 1 alpha-blended.
    inline bool OpaqueAlphaEffect(uint32_t effect) { return effect == 23; }

    /// Whether every sequence of a newer model holds its keys (flag 0x20): none streams from a file. The sequences lie
    /// at their array's offset from `base` (the block, or the skeleton's SKS1 data), `size` bytes; the arrays are still
    /// offsets (the model is not parsed yet); sequences outside are left to the parse.
    inline bool NewerSequencesEmbedded(const client::M2Data& data, const uint8_t* base, uint32_t size)
    {
        const uint32_t count = data.m_sequences.m_count, at = data.m_sequences.m_offset;
        if (at > size || (size - at) / 0x40 < count)
            return true;
        for (uint32_t i = 0; i < count; ++i)
        {
            uint32_t flags = 0;
            std::memcpy(&flags, base + at + 0x40 * i + 0x0C, 4);
            if (!(flags & 0x20))
                return false;
        }
        return true;
    }

    /// Whether a track of the block's texture weights, colours or texture transforms has more per-sequence arrays than the
    /// model has sequences. The client's readers of those arrays (M2Init's, e.g. M2ModelHeader::ReadTransparency, Wow.exe
    /// 0x008382A0) look at the flags of sequence i for each array i: past the sequences they read what lies there, and
    /// with no sequence at all (the array's pointer null) they fault. The block's arrays are still offsets; the
    /// sequences' count is the skeleton's when it holds them (already taken into the block).
    inline bool NewerTracksPastSequences(const client::M2Data& data, uint32_t size)
    {
        const auto* block = reinterpret_cast<const uint8_t*>(&data);
        auto u32 = [&](uint32_t at) {
            uint32_t v = 0;
            if (at <= size && size - at >= 4)
                std::memcpy(&v, block + at, 4);
            return v;
        };
        const uint32_t sequences = data.m_sequences.m_count;
        // (array's offset in the header, record stride, the offsets of its tracks in a record); a track's per-sequence
        // timestamps count is 4 bytes in (M2Track: interpolation, global sequence, timestamps, values).
        struct Records
        {
            uint32_t header, stride, tracks[3], count;
        };
        const Records kinds[] = {{0x58, 0x14, {0, 0, 0}, 1}, {0x48, 0x28, {0, 0x14, 0}, 2}, {0x60, 0x3C, {0, 0x14, 0x28}, 3}};
        for (const Records& r : kinds) {
            const uint32_t count = u32(r.header), at = u32(r.header + 4);
            if (!count || at > size || (size - at) / r.stride < count)
                continue;   // left to the parse, which refuses an array outside the block
            for (uint32_t i = 0; i < count; ++i)
                for (uint32_t t = 0; t < r.count; ++t)
                    if (u32(at + r.stride * i + r.tracks[t] + 4) > sequences)
                        return true;
        }
        return false;
    }
}
