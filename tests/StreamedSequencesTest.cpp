// SPDX-License-Identifier: GPL-3.0-or-later
// A newer model's streamed sequences that no key file names (bind/Skeleton.hpp), device-free, on made-up arrays: which
// hold keys (a table of each kind of track; not a global loop's), and those that hold none marked as held (0x20), an
// alias with its source unless its own index is keyed, the others left streamed; an alias cycle ends.

#include "Check.hpp"

#include "bind/Skeleton.hpp"

#include <cstring>
#include <vector>

namespace
{
    using namespace wxl_modern_m2::client;
    namespace bind = wxl_modern_m2::bind;

    struct Entry
    {
        uint32_t count, at;
    };

    uint32_t Pointer(const void* p) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p)); }

    M2Sequence Sequence(uint16_t id, uint32_t flags, uint16_t alias)
    {
        M2Sequence s;
        std::memset(&s, 0, sizeof s);
        s.m_id = id;
        s.m_flags = flags;
        s.m_variationNext = 0xFFFF;
        s.m_aliasNext = alias;
        return s;
    }

    /// A track's fields in a record: interpolation, global loop, the times' table, the keys' table (none for an event).
    void Track(uint8_t* record, uint32_t at, uint16_t loop, std::vector<Entry>& times, std::vector<Entry>* keys)
    {
        uint8_t* t = record + at;
        const uint16_t type = 1;
        std::memcpy(t, &type, 2);
        std::memcpy(t + 2, &loop, 2);
        const uint32_t fields[4] = {static_cast<uint32_t>(times.size()), Pointer(times.data()),
                                    keys ? static_cast<uint32_t>(keys->size()) : 0, keys ? Pointer(keys->data()) : 0};
        std::memcpy(t + 4, fields, keys ? 16 : 8);
    }

    /// A model of four sequences, Stand in the file (0x20), two streamed emotes (EmoteBow 66, EmoteWave 67) and an
    /// alias (0x40) of the first, and one bone whose three tracks are per sequence and empty for the emotes.
    struct Made
    {
        M2Data model{};
        std::vector<M2Sequence> sequences{Sequence(0, 0x20, 0), Sequence(66, 0x81, 1), Sequence(67, 0x81, 2),
                                          Sequence(208, 0xC1, 1)};
        std::vector<uint8_t> bone = std::vector<uint8_t>(0x58);
        std::vector<Entry> times{{2, 0x100}, {0, 0}, {0, 0}, {0, 0}};
        std::vector<Entry> keys{{2, 0x200}, {0, 0}, {0, 0}, {0, 0}};

        Made()
        {
            for (uint32_t t : {0x10u, 0x24u, 0x38u})
                Track(bone.data(), t, 0xFFFF, times, &keys);
            model.m_sequences.m_count = static_cast<uint32_t>(sequences.size());
            model.m_sequences.m_offset = Pointer(sequences.data());
            model.m_bones.m_count = 1;
            model.m_bones.m_offset = Pointer(bone.data());
        }

        uint32_t Hold(std::span<const uint8_t> afid = {}, uint32_t particleStride = 0x1EC)
        {
            return bind::HoldKeylessSequences(model, afid, nullptr, 0x74, particleStride);
        }

        bool Held(uint32_t i) const { return (sequences[i].m_flags & 0x20) != 0; }
    };

    /// One record of a kind (its array at `header` in the MD20 header, `stride` bytes), whose track at `at` keys
    /// sequence `index` alone (times and keys); the made model holds it.
    struct Keyed
    {
        std::vector<uint8_t> record;
        std::vector<Entry> table{{0, 0}, {0, 0}, {0, 0}, {0, 0}};

        Keyed(Made& m, uint32_t header, uint32_t stride, uint32_t at, uint32_t index) : record(stride)
        {
            table[index] = {2, 0x700};
            Track(record.data(), at, 0xFFFF, table, &table);
            const uint32_t fields[2] = {1, Pointer(record.data())};
            std::memcpy(reinterpret_cast<uint8_t*>(&m.model) + header, fields, 8);
        }
    };
}

int main()
{
    {
        // No track keys the emotes and no file names them: both held, the alias with them; Stand untouched.
        Made m;
        CHECK(bind::SequenceHasKeys(m.model, 0, 0x74, 0x1EC) && !bind::SequenceHasKeys(m.model, 1, 0x74, 0x1EC));
        CHECK(m.Hold() == 3 && m.Held(0) && m.Held(1) && m.Held(2) && m.Held(3));
        CHECK(m.sequences[1].m_flags == 0xA1 && m.sequences[3].m_flags == 0xE1 && m.sequences[0].m_flags == 0x20);
        uint32_t missing = 99;
        CHECK(bind::EveryStreamedSequenceNamed(m.model, {}, nullptr, missing) && missing == 99);
    }
    {
        // A bone's keys for EmoteBow: it and its alias stay streamed (told missing), EmoteWave is held.
        Made m;
        m.times[1] = {3, 0x300};
        m.keys[1] = {3, 0x400};
        CHECK(m.Hold() == 1 && !m.Held(1) && m.Held(2) && !m.Held(3));
        uint32_t missing = 99;
        CHECK(!bind::EveryStreamedSequenceNamed(m.model, {}, nullptr, missing) && missing == 1);
    }
    {
        // The same keys on a global loop are no sequence's: held.
        Made m;
        m.times[1] = {3, 0x300};
        m.keys[1] = {3, 0x400};
        for (uint32_t t : {0x10u, 0x24u, 0x38u})
            Track(m.bone.data(), t, 0, m.times, &m.keys);
        CHECK(m.Hold() == 3);
    }
    {
        // A key file named for EmoteBow (AFID: id, variation, FileDataID): only EmoteWave is held.
        Made m;
        const uint8_t afid[8] = {66, 0, 0, 0, 0x39, 0x30, 0, 0};
        CHECK(m.Hold(std::span<const uint8_t>(afid, 8)) == 1 && !m.Held(1) && m.Held(2) && !m.Held(3));
    }
    {
        // An event's times (a track of times alone) key EmoteWave.
        Made m;
        std::vector<uint8_t> event(0x24);
        std::vector<Entry> eventTimes{{0, 0}, {0, 0}, {1, 0x500}, {0, 0}};
        Track(event.data(), 0x18, 0xFFFF, eventTimes, nullptr);
        m.model.m_events.m_count = 1;
        m.model.m_events.m_offset = Pointer(event.data());
        CHECK(bind::SequenceHasKeys(m.model, 2, 0x74, 0x1EC) && !bind::SequenceHasKeys(m.model, 1, 0x74, 0x1EC));
        CHECK(m.Hold() == 2 && m.Held(1) && !m.Held(2) && m.Held(3));
    }
    {
        // A particle's visibility (0x1C8 of a newer 0x1EC record) keys EmoteBow; particles of no known stride key all.
        Made m;
        std::vector<uint8_t> particle(0x1EC);
        std::vector<Entry> visibility{{1, 0x10}, {1, 0x600}, {0, 0}, {0, 0}};
        Track(particle.data(), 0x1C8, 0xFFFF, visibility, &visibility);
        m.model.m_particles.m_count = 1;
        m.model.m_particles.m_offset = Pointer(particle.data());
        CHECK(bind::SequenceHasKeys(m.model, 1, 0x74, 0x1EC) && !bind::SequenceHasKeys(m.model, 2, 0x74, 0x1EC));
        CHECK(bind::SequenceHasKeys(m.model, 2, 0x74, 0));
        Made n;
        n.model.m_particles = m.model.m_particles;
        CHECK(n.Hold({}, 0) == 0 && !n.Held(1) && !n.Held(2));
        CHECK(m.Hold() == 1 && !m.Held(1) && m.Held(2) && !m.Held(3));
    }

    {
        // One keyed entry for EmoteBow in each track of each kind leaves it and its alias streamed, EmoteWave held.
        struct Kind
        {
            const char* name;
            uint32_t header, stride;
            std::vector<uint32_t> tracks;
        };
        const Kind kinds[] = {
            {"attachment", 0xF0, 0x28, {0x14}},
            {"colour", 0x48, 0x28, {0, 0x14}},
            {"texture weight", 0x58, 0x14, {0}},
            {"texture transform", 0x60, 0x3C, {0, 0x14, 0x28}},
            {"light", 0x108, 0x9C, {0x10, 0x24, 0x38, 0x4C, 0x60, 0x74, 0x88}},
            {"ribbon", 0x120, 0xB0, {0x24, 0x38, 0x4C, 0x60, 0x84, 0x98}},
            {"camera", 0x110, 0x74, {0x0C, 0x2C, 0x4C, 0x60}},
        };
        for (const Kind& k : kinds)
            for (uint32_t at : k.tracks)
            {
                Made m;
                Keyed keyed(m, k.header, k.stride, at, 1);
                const bool ok = bind::SequenceHasKeys(m.model, 1, 0x74, 0x1EC) && !bind::SequenceHasKeys(m.model, 2, 0x74, 0x1EC) &&
                                m.Hold() == 1 && !m.Held(1) && m.Held(2) && !m.Held(3);
                if (!ok)
                    std::printf("  %s track 0x%X\n", k.name, at);
                CHECK(ok);
            }
    }
    {
        // An alias keyed at its own index (not its source's): the source and EmoteWave held, the alias left streamed
        // and told missing.
        Made m;
        m.times[3] = {1, 0x800};
        m.keys[3] = {1, 0x900};
        CHECK(m.Hold() == 2 && m.Held(1) && m.Held(2) && !m.Held(3));
        uint32_t missing = 99;
        CHECK(!bind::EveryStreamedSequenceNamed(m.model, {}, nullptr, missing) && missing == 3);
    }
    {
        // Two aliases of each other (a cycle with no source) and one past the sequences: the walk ends, nothing keyed,
        // all held.
        Made m;
        m.sequences[3].m_aliasNext = 4;
        m.sequences.push_back(Sequence(209, 0xC1, 3));
        m.sequences.push_back(Sequence(210, 0xC1, 77));
        m.model.m_sequences.m_count = static_cast<uint32_t>(m.sequences.size());
        m.model.m_sequences.m_offset = Pointer(m.sequences.data());
        for (std::vector<Entry>* t : {&m.times, &m.keys})
            t->resize(6, Entry{0, 0});
        for (uint32_t at : {0x10u, 0x24u, 0x38u})
            Track(m.bone.data(), at, 0xFFFF, m.times, &m.keys);
        uint32_t missing = 99;
        CHECK(!bind::EveryStreamedSequenceNamed(m.model, {}, nullptr, missing) && missing == 1);
        CHECK(m.Hold() == 5 && m.Held(3) && m.Held(4) && m.Held(5));
    }

    std::printf("%s (%d failure(s))\n", g_failures ? "FAILED" : "ok", g_failures);
    return g_failures ? 1 : 0;
}
