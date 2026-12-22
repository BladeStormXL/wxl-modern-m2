// SPDX-License-Identifier: GPL-3.0-or-later
// The native stock test's CM2Model::InitializeLoaded cases (the callees' recorders: NativeStockInitLoaded.inl): an
// invented client model built in an arena, run by Wow.exe's function and by the native from the same bytes, and the
// matrix of shapes the two must give alike (records of each kind, copies, attachments, the still model, deferred calls,
// failed allocations, cameras at the edges of their range and NaN, the client's ribbon arrays made or grown).

#pragma once

    // ---- the invented model ----

    struct LoadedShape
    {
        uint32_t bones = 0, sequences = 1, loops = 0, sections = 0, colors = 0, textures = 0, weights = 0, transforms = 0, attachments = 0,
                 lights = 0, cameras = 0, ribbons = 0, particles = 0, events = 0;
        uint32_t sharedFlags = 3, maxInstances = 1, flags = 0x12, boneFlags = 0xFFFF0278u;
        bool copy = false, sequenceCallback = false, eventCallback = false;
        uint32_t sourceRefs = 1, sourceFlags = 0x1;
        std::vector<std::pair<uint32_t, uint32_t>> children; // attachment id, flags
        std::vector<uint32_t> calls;                          // deferred call kinds
        uint32_t fov = 0x3F333333, nearClip = 0x3F000000, farClip = 0x42C80000; // camera 0's, as bits (0.7, 0.5, 100)
        uint32_t passes = 2;                                  // ribbon 0's (ribbon r has r + 1 more)
        uint8_t blends[3] = {0, 1, 2}, kinds[3] = {1, 2, 3};  // particle i's (cycled)
    };

    struct LoadedRig
    {
        Arena arena{0x40000};
        M2Data* data = nullptr;
        CM2Shared* shared = nullptr;
        CM2Model* model = nullptr;

        template <class T>
        uint32_t Array(uint32_t n, T** out = nullptr)
        {
            T* p = arena.New<T>(n + 1);
            if (out)
                *out = p;
            return AddressOf(p);
        }
        /// A float track's first key array (its one key `v`, or none).
        void Key(M2Track_float& t, float v, bool none = false)
        {
            auto* arrays = arena.New<M2Array_float>(1);
            float* key = arena.New<float>(1);
            *key = v;
            *arrays = {none ? 0u : 1u, AddressOf(key)};
            t.m_sequenceKeys = {1, AddressOf(arrays)};
        }
        const char* Text(const char* s)
        {
            char* p = arena.New<char>(uint32_t(std::strlen(s) + 1));
            std::memcpy(p, s, std::strlen(s) + 1);
            return p;
        }

        explicit LoadedRig(const LoadedShape& s)
        {
            data = arena.New<M2Data>();
            data->m_magic = 0x3032444D, data->m_version = 264;
            M2CompBone* bones;
            data->m_bones = {s.bones, Array<M2CompBone>(s.bones, &bones)};
            for (uint32_t i = 0; i < s.bones; ++i)
                bones[i].m_flags = s.boneFlags + i;
            M2Sequence* sequences;
            data->m_sequences = {s.sequences, Array<M2Sequence>(s.sequences, &sequences)};
            sequences[0].m_id = 0x0123;
            data->m_loops = {s.loops, Array<M2Loop>(s.loops)};
            data->m_colors = {s.colors, Array<M2Color>(s.colors)};
            data->m_textureWeights = {s.weights, Array<M2TextureWeight>(s.weights)};
            data->m_textureTransforms = {s.transforms, Array<uint8_t>(s.transforms * 0x3C)};
            data->m_events = {s.events, Array<uint8_t>(4)};
            M2Texture* textures;
            data->m_textures = {s.textures, Array<M2Texture>(s.textures, &textures)};
            for (uint32_t i = 0; i < s.textures; ++i)
                textures[i].m_type = 10 + i;
            data->m_attachments = {s.attachments, Array<uint8_t>(s.attachments * 0x28)};
            uint16_t* byId;
            data->m_attachmentIndicesById = {4, Array<uint16_t>(4, &byId)};
            byId[0] = 0, byId[1] = 0xFFFF, byId[2] = 1, byId[3] = 0x8001;
            M2Light* lights;
            data->m_lights = {s.lights, Array<M2Light>(s.lights, &lights)};
            for (uint32_t i = 0; i < s.lights; ++i)
                lights[i].m_type = uint16_t(i);
            M2Camera* cameras;
            data->m_cameras = {s.cameras, Array<M2Camera>(s.cameras, &cameras)};
            for (uint32_t i = 0; i < s.cameras; ++i)
            {
                const uint32_t bits[3] = {i ? 0x3F4CCCCDu : s.fov, i ? 0x42480000u : s.farClip, i ? 0x3F800000u : s.nearClip};
                std::memcpy(&cameras[i].m_fieldOfView, bits, sizeof bits); // field of view, far, near (0.8, 50, 1 past camera 0)
            }
            M2Material* materials;
            data->m_materials = {7, Array<M2Material>(7, &materials)};
            for (uint16_t i = 0; i < 7; ++i)
                materials[i] = {uint16_t(i * 5 & 0x1F), i};
            M2Ribbon* ribbons;
            data->m_ribbons = {s.ribbons, Array<M2Ribbon>(s.ribbons, &ribbons)};
            for (uint32_t r = 0; r < s.ribbons; ++r)
            {
                const uint32_t n = s.passes + r;
                uint16_t *t, *m;
                ribbons[r].m_textureIndices = {n, Array<uint16_t>(n, &t)};
                ribbons[r].m_materialIndices = {n, Array<uint16_t>(n, &m)};
                for (uint32_t j = 0; j < n; ++j)
                    t[j] = uint16_t((j + r) % (s.textures ? s.textures : 1)), m[j] = uint16_t((j + 2 * r) % 7);
                ribbons[r].m_edgesPerSecond = 30.0f + r, ribbons[r].m_edgeLifetime = 0.5f, ribbons[r].m_gravity = -1.5f;
                ribbons[r].m_textureRows = 1, ribbons[r].m_textureCols = uint16_t(2 + r);
            }
            uint8_t* records;
            data->m_particles = {s.particles, Array<uint8_t>(s.particles * 0x1DC, &records)};
            for (uint32_t i = 0; i < s.particles; ++i)
                Particle(*reinterpret_cast<M2Particle*>(records + 0x1DC * i), i, s);

            auto* skin = arena.New<M2SkinProfile>();
            skin->m_skinSections.m_count = s.sections;
            shared = arena.New<CM2Shared>();
            shared->m_flags = s.sharedFlags, shared->m_data = data, shared->m_skinData = skin, shared->m_maxInstances = s.maxInstances;
            shared->m_textures = arena.New<CTexture*>(s.textures + 1);
            for (uint32_t i = 0; i < s.textures; ++i)
                shared->m_textures[i] = i % 3 == 1 ? nullptr : reinterpret_cast<CTexture*>(uintptr_t{0x7100} + 0x10 * i);
            model = New(s.flags);
            model->m_sequenceCallback = s.sequenceCallback ? reinterpret_cast<void*>(0x5150) : nullptr;
            model->m_eventCallback = s.eventCallback ? reinterpret_cast<void*>(0x5160) : nullptr;
            // A zone of count 0 leaves its pointer as it was.
            void** marked[] = {reinterpret_cast<void**>(&model->m_bones), reinterpret_cast<void**>(&model->m_loops),
                               reinterpret_cast<void**>(&model->m_skinSections), reinterpret_cast<void**>(&model->m_colors),
                               reinterpret_cast<void**>(&model->m_textures), reinterpret_cast<void**>(&model->m_textureWeights),
                               reinterpret_cast<void**>(&model->m_textureTransforms), reinterpret_cast<void**>(&model->m_attachments),
                               reinterpret_cast<void**>(&model->m_lights), reinterpret_cast<void**>(&model->m_cameras),
                               reinterpret_cast<void**>(&model->m_ribbons), reinterpret_cast<void**>(&model->m_ribbonEmitters),
                               reinterpret_cast<void**>(&model->m_particles), reinterpret_cast<void**>(&model->m_particleEmitters),
                               reinterpret_cast<void**>(&model->m_boneMatrices), reinterpret_cast<void**>(&model->m_textureMatrices)};
            for (uint32_t k = 0; k < std::size(marked); ++k)
                *marked[k] = reinterpret_cast<void*>(uintptr_t{0xDEAD0000} + 4 * k);
            if (s.copy)
                Source(s);
            CM2Model** link = &model->m_attachList;
            for (const auto& [id, flags] : s.children)
            {
                CM2Model* c = New(flags);
                c->m_attachmentId = id, c->m_attachmentIndex = 0x55, c->m_attachParent = model, c->m_attachPrev = link;
                *link = c;
                link = &c->m_attachNext;
            }
            for (uint32_t k = 0; k < s.calls.size(); ++k)
            {
                auto* call = arena.New<CM2ModelCall>();
                call->m_type = s.calls[k], call->m_time = 500 + k;
                for (uint32_t a = 0; a < 17; ++a)
                    call->m_args[a] = 0x100 * call->m_type + a;
                if (call->m_type == 5)
                    call->m_args[4] = 0x7FA00001; // a signalling NaN as the speed
                if (call->m_type == 8)
                    call->m_args[1] = 0x3FC00000;
                if (call->m_type == 0 && k % 2)
                    call->m_args[1] = 0;
                *model->m_modelCallTail = call;
                model->m_modelCallTail = &call->m_next;
            }
        }
        CM2Model* New(uint32_t flags)
        {
            auto* m = arena.New<CM2Model>();
            m->m_refCount = 1, m->m_fFlags = flags, m->m_shared = shared, m->m_handle = 0x4242;
            m->m_scene = model ? model->m_scene : arena.New<CM2Scene>();
            m->m_scene->m_time = 1000;
            m->m_modelCallTail = &m->m_modelCallList;
            return m;
        }
        void Source(const LoadedShape& s)
        {
            CM2Model* src = New(s.sourceFlags);
            src->m_refCount = s.sourceRefs;
            src->m_skinSections = arena.New<uint32_t>(s.sections + 1);
            for (uint32_t i = 0; i < s.sections; ++i)
                src->m_skinSections[i] = i % 3 == 0 ? 0 : i % 3 == 1 ? 5 : 1;
            src->m_textures = arena.New<CTexture*>(s.textures + 1);
            for (uint32_t i = 0; i < s.textures; ++i)
                src->m_textures[i] = i % 2 ? nullptr : reinterpret_cast<CTexture*>(uintptr_t{0x7800} + 0x10 * i);
            src->m_particleEmitters = arena.New<CParticleEmitter2*>(s.particles + 1);
            for (uint32_t i = 0; i < s.particles; ++i)
                (src->m_particleEmitters[i] = arena.New<CParticleEmitter2>())->m_flags = i % 2 ? 0 : 0x10;
            model->m_model30 = src;
        }
        void Particle(M2Particle& p, uint32_t i, const LoadedShape& s)
        {
            // Tail length to the follow scales (0x15C to 0x1BC): distinct values, a signalling NaN as the drag.
            for (uint32_t at = 0x15C; at <= 0x1BC; at += 4)
            {
                const float v = 0.25f * float((at - 0x15C) / 4 + 1) + float(i);
                std::memcpy(reinterpret_cast<uint8_t*>(&p) + at, &v, 4);
            }
            std::memcpy(&p.m_drag, "\x01\x00\xA0\x7F", 4);
            p.m_flags = i % 3 == 0 ? 0xFFFFFFFFu : i % 3 == 1 ? 0u : 0x000A5A5Au;
            p.m_blendMode = s.blends[i % 3], p.m_emitterType = s.kinds[i % 3];
            p.m_textureIndex = uint16_t(i % (s.textures ? s.textures : 1));
            p.m_rows = 2, p.m_cols = 4, p.m_priorityPlane = int16_t(-3 + int(i));
            p.m_emissionRateVariation = 0.125f, p.m_lifeVariation = 0.375f, p.m_scaleVariation = {1.5f, 2.5f};
            M2Track_float* tracks[] = {&p.m_speedTrack, &p.m_variationTrack, &p.m_latitudeTrack, &p.m_longitudeTrack, &p.m_gravityTrack,
                                       &p.m_lifeTrack, &p.m_emissionRateTrack, &p.m_widthTrack, &p.m_lengthTrack, &p.m_zsourceTrack};
            for (uint32_t k = 0; k < 10; ++k)
                Key(*tracks[k], 10.0f * float(i) + float(k), (i + k) % 4 == 3);
            if (i % 3 == 0)
                p.m_geometryMdl = {8, AddressOf(Text("geo.mdx"))}, p.m_recursionMdl = {8, AddressOf(Text("rec.mdx"))};
            else if (i % 3 == 1)
                p.m_geometryMdl = {1, AddressOf(Text(""))};
            p.m_spline = {2, Array<C3Vector>(2)};
        }
    };

    // ---- one run, Wow.exe's or the native's ----

    struct LoadedRun
    {
        int32_t result = 0;
        std::vector<std::string> calls;
        std::vector<uint8_t> rig, heap, statics;
        bool operator==(const LoadedRun&) const = default;
    };

    /// The client's ribbon arrays and their flag (4 bytes at s_ribbonStaticsBuilt), the model pool pointer: saved, set
    /// and put back around the runs.
    struct LoadedImage
    {
        static constexpr uintptr_t kAt[5] = {off::CM2Model::s_ribbonStaticsBuilt, off::CM2Model::s_ribbonTextures, off::CM2Model::s_ribbonMaterials,
                                             off::CM2Model::s_ribbonTextureTypes, off::g_modelPool};
        static constexpr uint32_t kSize[5] = {4, 16, 16, 16, 4};
        std::vector<uint8_t> Save() const
        {
            std::vector<uint8_t> out;
            for (int k = 0; k < 5; ++k)
                out.insert(out.end(), reinterpret_cast<const uint8_t*>(kAt[k]), reinterpret_cast<const uint8_t*>(kAt[k]) + kSize[k]);
            return out;
        }
        void Restore(const std::vector<uint8_t>& saved) const
        {
            for (size_t k = 0, at = 0; k < 5; at += kSize[k++])
                std::memcpy(reinterpret_cast<void*>(kAt[k]), saved.data() + at, kSize[k]);
        }
    };

    LoadedRun RunLoaded(LoadedRig& r, const std::vector<uint8_t>& start, const std::vector<uint8_t>& image, bool native)
    {
        r.arena.Restore(start);
        LoadedImage{}.Restore(image);
        std::memset(g_loadedHeap.Base(), 0xA5, g_loadedHeap.size);
        g_loadedHeapUsed = 0, g_loadedAllocs = 0, g_loadedCameras = 0;
        g_partCalls.clear();
        LoadedRun out;
        if (native)
            stock::Stub(off::CM2Model::InitializeLoaded, reinterpret_cast<const void*>(&wxl_modern_m2::native::CM2Model_InitializeLoaded));
        out.result = reinterpret_cast<int32_t(__fastcall*)(CM2Model*, void*)>(off::CM2Model::InitializeLoaded)(r.model, nullptr);
        if (native)
            stock::Unstub(off::CM2Model::InitializeLoaded);
        out.calls = g_partCalls;
        out.rig = r.arena.Save();
        out.heap.assign(g_loadedHeap.Base(), g_loadedHeap.Base() + g_loadedHeapUsed);
        out.statics = LoadedImage{}.Save();
        // The padding of ribbon and attachment states is not written by either: masked.
        auto mask = [&](const void* zone, uint32_t count, uint32_t size, std::initializer_list<uint32_t> bytes) {
            if (!g_loadedHeap.Holds(zone))
                return;
            const size_t at = static_cast<const uint8_t*>(zone) - g_loadedHeap.Base();
            for (uint32_t i = 0; i < count; ++i)
                for (uint32_t b : bytes)
                    if (at + i * size + b < out.heap.size())
                        out.heap[at + i * size + b] = 0;
        };
        mask(r.model->m_ribbons, r.data->m_ribbons.m_count, 0x50, {0x42, 0x43, 0x4D, 0x4E, 0x4F});
        mask(r.model->m_attachments, r.data->m_attachments.m_count, 0xC, {9, 10, 11});
        return out;
    }

    /// The first place two runs differ.
    void TellLoaded(const char* what, const LoadedRun& a, const LoadedRun& b)
    {
        std::printf("  InitializeLoaded %s: Wow.exe %d, native %d\n", what, a.result, b.result);
        for (size_t i = 0; i < std::max(a.calls.size(), b.calls.size()); ++i)
            if (i >= a.calls.size() || i >= b.calls.size() || a.calls[i] != b.calls[i])
            {
                std::printf("    call %zu: %s | %s\n", i, i < a.calls.size() ? a.calls[i].c_str() : "-", i < b.calls.size() ? b.calls[i].c_str() : "-");
                break;
            }
        auto bytes = [](const char* name, const std::vector<uint8_t>& x, const std::vector<uint8_t>& y) {
            for (size_t i = 0; i < std::max(x.size(), y.size()); ++i)
                if (i >= x.size() || i >= y.size() || x[i] != y[i])
                    return void(std::printf("    %s byte 0x%zX of 0x%zX / 0x%zX\n", name, i, x.size(), y.size()));
        };
        bytes("model arena", a.rig, b.rig), bytes("block", a.heap, b.heap), bytes("ribbon arrays", a.statics, b.statics);
    }

    // ---- the cases ----

    uint32_t g_loadedOld[3][8] = {}; // the shared ribbon arrays' items when a test makes them already built

    void InitializeLoadedTests()
    {
        namespace face = wxl_modern_m2::character::face;
        for (const Native& n : kLoadedCallees)
            stock::Stub(n.at, n.with);
        g_loadedTable[6] = reinterpret_cast<void*>(&LoadedVirtual<6>), g_loadedTable[7] = reinterpret_cast<void*>(&LoadedVirtual<7>);
        g_loadedTable[8] = reinterpret_cast<void*>(&LoadedVirtual<8>), g_loadedTable[9] = reinterpret_cast<void*>(&LoadedVirtual<9>);
        g_loadedTable[10] = reinterpret_cast<void*>(&LoadedVirtual<10>);
        const bool copies = face::CopiesOn();
        face::ConfigureCopies(false);
        const std::vector<uint8_t> original = LoadedImage{}.Save();
        static CM2ModelHeap pool{0x77};
        CM2ModelHeap* poolAt = &pool;
        std::memcpy(reinterpret_cast<void*>(off::g_modelPool), &poolAt, sizeof poolAt);
        *reinterpret_cast<uint8_t*>(off::CM2Model::s_ribbonStaticsBuilt) &= uint8_t(~7u); // the ribbon arrays not made yet
        const std::vector<uint8_t> fresh = LoadedImage{}.Save();

        int same = 0, cases = 0;
        auto alike = [&](const LoadedShape& s, const char* what, int failAt = -1, const std::vector<uint8_t>& image = {}) {
            LoadedRig r(s);
            const std::vector<uint8_t> start = r.arena.Save();
            g_loadedFailAt = failAt;
            const LoadedRun a = RunLoaded(r, start, image.empty() ? fresh : image, false);
            const LoadedRun b = RunLoaded(r, start, image.empty() ? fresh : image, true);
            g_loadedFailAt = -1;
            ++cases;
            same += a == b;
            if (!(a == b))
                TellLoaded(what, a, b);
        };

        LoadedShape none;
        for (uint32_t f : {0u, 1u, 2u})
        {
            LoadedShape s;
            s.sharedFlags = f, s.bones = 2, s.calls = {1};
            alike(s, "of a shared model not ready");
        }
        alike(none, "without records");
        using Field = uint32_t LoadedShape::*;
        const std::pair<Field, const char*> kinds[] = {
            {&LoadedShape::bones, "bones"}, {&LoadedShape::loops, "loops"}, {&LoadedShape::sections, "skin sections"},
            {&LoadedShape::colors, "colours"}, {&LoadedShape::textures, "textures"}, {&LoadedShape::weights, "texture weights"},
            {&LoadedShape::transforms, "texture transforms"}, {&LoadedShape::attachments, "attachments"}, {&LoadedShape::lights, "lights"},
            {&LoadedShape::cameras, "cameras"}, {&LoadedShape::ribbons, "ribbons"}, {&LoadedShape::particles, "particles"}};
        LoadedShape all;
        for (const auto& [field, what] : kinds)
        {
            LoadedShape s;
            s.*field = 3;
            alike(s, what);
            all.*field = 4;
        }
        all.events = 1, all.calls = {0, 1, 11};
        alike(all, "of every record");
        for (uint32_t refs : {1u, 2u})
            for (uint32_t flags : {0x1u, 0x11u})
                for (uint32_t instances : {1u, 2u})
                {
                    LoadedShape s = all;
                    s.copy = true, s.sourceRefs = refs, s.sourceFlags = flags, s.maxInstances = instances;
                    alike(s, "of a copy");
                }
        for (uint32_t instances : {0u, 2u, 3u})
        {
            LoadedShape s;
            s.maxInstances = instances;
            alike(s, "of instances");
        }
        LoadedShape children;
        children.children = {{0, 0}, {1, 0}, {2, 0x40000}, {1, 0x40000}, {9, 0}, {3, 0x12}, {1, 0}};
        alike(children, "of attached children in and past the table, kept or not");

        LoadedShape still;
        still.bones = 1, still.boneFlags = 0x100;
        alike(still, "of a still model");
        for (uint32_t flag : {0x8u, 0x10u, 0x20u, 0x40u, 0x80u, 0x200u, 0x10000u})
        {
            LoadedShape s = still;
            s.boneFlags = flag;
            alike(s, "of a bone flag");
        }
        const std::pair<Field, const char*> moving[] = {{&LoadedShape::bones, "two bones"}, {&LoadedShape::sequences, "two sequences"},
                                                        {&LoadedShape::lights, "a light"},  {&LoadedShape::cameras, "a camera"},
                                                        {&LoadedShape::ribbons, "a ribbon"}, {&LoadedShape::particles, "a particle"},
                                                        {&LoadedShape::colors, "a colour"}};
        for (const auto& [field, what] : moving)
        {
            LoadedShape s = still;
            s.*field = field == &LoadedShape::bones || field == &LoadedShape::sequences ? 2 : 1;
            alike(s, what);
        }
        for (int k = 0; k < 4; ++k)
        {
            LoadedShape s = still;
            s.sequenceCallback = k == 0, s.eventCallback = k >= 2, s.events = k == 3 ? 1 : 0;
            alike(s, "of the sequence and event callbacks");
        }
        for (int32_t has : {0, 1})
        {
            g_loadedHas = has;
            alike(still, "of the rest sequence");
        }
        g_loadedHas = 1;

        LoadedShape calls;
        for (uint32_t k = 0; k <= 15; ++k)
            calls.calls.push_back(k);
        calls.calls.push_back(0);
        alike(calls, "of every deferred call and a kind 15");
        for (int fail : {0, 1, 2})
            alike(all, "of a failed allocation", fail);

        // Fields of view: 0, the least above, pi as a float, the one below, negative, a quiet and a signalling NaN.
        const uint32_t nan = 0x7FC00000, signalling = 0x7FA00000;
        for (uint32_t fov : {0u, 1u, 0x40490FDBu, 0x40490FDAu, 0xBF000000u, nan, signalling})
        {
            LoadedShape s;
            s.cameras = 3, s.fov = fov;
            alike(s, "of a camera's field of view");
        }
        const uint32_t one = 0x3F800000, two = 0x40000000, three = 0x40400000;
        for (const auto& [nearClip, farClip] : {std::pair{two, two}, std::pair{three, two}, std::pair{nan, two}, std::pair{one, nan},
                                                std::pair{signalling, two}, std::pair{one, signalling}})
        {
            LoadedShape s;
            s.cameras = 2, s.nearClip = nearClip, s.farClip = farClip;
            alike(s, "of a camera's planes (equal, crossed, NaN)");
        }

        const uint8_t blendSets[2][3] = {{3, 4, 5}, {6, 8, 255}}; // 7 is ours (blend::kParticleStateBlendAdd)
        for (const auto& blends : blendSets)
        {
            LoadedShape s;
            s.particles = 3, s.textures = 2;
            std::copy(blends, blends + 3, s.blends);
            alike(s, "of particle blends");
        }
        LoadedShape kinds312;
        kinds312.particles = 4, kinds312.kinds[0] = 3, kinds312.kinds[1] = 1, kinds312.kinds[2] = 2;
        alike(kinds312, "of emitter kinds in another order");

        // The client's ribbon arrays already made: kept, grown by powers of two, by their step, by 64.
        for (const auto& [chunk, passes] : {std::pair{0u, 2u}, std::pair{0u, 5u}, std::pair{3u, 5u}, std::pair{0u, 70u}})
        {
            *reinterpret_cast<uint8_t*>(off::CM2Model::s_ribbonStaticsBuilt) |= 7;
            for (int k = 0; k < 3; ++k)
            {
                const uint32_t header[4] = {4, 3, AddressOf(g_loadedOld[k]), chunk};
                std::memcpy(reinterpret_cast<void*>(LoadedImage::kAt[k + 1]), header, sizeof header);
            }
            const std::vector<uint8_t> built = LoadedImage{}.Save();
            LoadedImage{}.Restore(fresh);
            LoadedShape s;
            s.ribbons = 2, s.textures = 3, s.passes = passes;
            alike(s, "of ribbon arrays already made", -1, built);
        }
        Check(same == cases, "CM2Model::InitializeLoaded: Wow.exe's result, calls, model, block, matrices and ribbon arrays, in every case");

        // A ribbon material's blend past the client's seven: blend::StateOf (the client reads past its table).
        {
            LoadedShape s;
            s.ribbons = 1, s.passes = 1;
            LoadedRig r(s);
            reinterpret_cast<M2Material*>(static_cast<uintptr_t>(r.data->m_materials.m_offset))[0].m_blendMode = 7;
            const LoadedRun ours = RunLoaded(r, r.arena.Save(), fresh, true);
            bool found = false;
            for (const std::string& line : ours.calls)
            {
                unsigned pass = 0, texture = 0, word = 0, blend = 0, type = 0;
                if (std::sscanf(line.c_str(), "  pass %u %X %X %u %u", &pass, &texture, &word, &blend, &type) == 5 && pass == 0)
                    found = blend == wxl_modern_m2::blend::StateOf(7, wxl_modern_m2::blend::g_premultipliedState);
            }
            Check(found, "a ribbon material of blend 7 takes blend::StateOf");
        }

        // Emitter kinds the client lacks (Wow.exe gives them no emitter and faults): retail's bone emitter (4) and kinds
        // no one knows (0, 9) each built as a plane emitter, packed by their own sizes; the bone one given the plane's
        // table but for its particle maker, its owner and record index after the plane.
        {
            LoadedShape s;
            s.particles = 6, s.bones = 1, s.kinds[0] = 4, s.kinds[1] = 9, s.kinds[2] = 0;
            LoadedRig r(s);
            const LoadedRun ours = RunLoaded(r, r.arena.Save(), fresh, true);
            namespace ld = wxl_modern_m2::native::loaded;
            bool built = ours.result == 1, planes = true, packed = true, bone = true;
            uint32_t ctors = 0;
            for (const std::string& line : ours.calls)
                ctors += line.rfind("emitter 1 ", 0) == 0;
            CParticleEmitter2* const* emitters = r.model->m_particleEmitters;
            for (uint32_t i = 0; built && i < s.particles; ++i)
            {
                CParticleEmitter2* e = emitters[i];
                built = e != nullptr;
                if (!built)
                    break;
                if (i + 1 < s.particles)
                    packed &= AddressOf(emitters[i + 1]) - AddressOf(e) == (i % 3 == 0 ? ld::kBoneSize : ld::kPlaneSize);
                if (i % 3 != 0)
                    planes &= e->vftable == g_loadedTable;
                else
                {
                    const auto* extra = reinterpret_cast<const uint32_t*>(reinterpret_cast<const uint8_t*>(e) + ld::kPlaneSize);
                    bone &= e->vftable != g_loadedTable && e->vftable[2] != g_loadedTable[2] && extra[0] == AddressOf(r.model) && extra[1] == i;
                    for (uint32_t k : {0u, 1u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 10u})
                        bone &= e->vftable[k] == g_loadedTable[k];
                }
            }
            Check(built && ctors == s.particles, "kinds 4, 9 and 0: every particle given a plane emitter, none left null");
            Check(packed, "kinds 4, 9 and 0: the bone emitter takes kBoneSize, the others a plane's");
            Check(planes && bone, "kind 4: the plane's table but for slot 2, its owner and index after the plane; kinds 9 and 0: planes");

            // Its particle maker: the plane's first (here a recorder that puts the particle at the emitter's origin), then
            // the particle moved onto the bone of the model the owner is attached to, or the owner's own without one,
            // in the emitter's space (local) or through its matrix.
            namespace bg = wxl_modern_m2::render::particles::bones;
            g_loadedTable[2] = reinterpret_cast<void*>(&LoadedCreate);
            CParticleEmitter2* e = built ? emitters[0] : nullptr;
            M2Particle& record = wxl_modern_m2::format::ParticleAt(&r.data->m_particles, 0);
            record.m_position = {0.25f, -0.5f, 0.995f}, record.m_boneIndex = 0;
            auto* ownBones = reinterpret_cast<M2CompBone*>(static_cast<uintptr_t>(r.data->m_bones.m_offset));
            ownBones[0].m_pivot = {1.0f, 2.0f, 3.0f};
            C44Matrix emitterBone{};
            emitterBone.a0 = emitterBone.b1 = emitterBone.c2 = 2.0f, emitterBone.d3 = 1.0f;
            emitterBone.d0 = 5.0f, emitterBone.d1 = -1.0f, emitterBone.d2 = 0.5f;
            r.model->m_boneMatrices[0] = emitterBone;
            r.model->m_fFlags |= 0x1;

            // The parent: one bone, its pivot moved by its matrix, in the owner's scene.
            M2Data* parentData = r.arena.New<M2Data>();
            M2CompBone* parentBones = r.arena.New<M2CompBone>(1);
            parentBones[0].m_parentIndex = bg::kNoParent, parentBones[0].m_pivot = {0.0f, 0.0f, 1.5f};
            parentData->m_bones = {1, AddressOf(parentBones)};
            CM2Shared* parentShared = r.arena.New<CM2Shared>();
            parentShared->m_data = parentData;
            CM2Model* parent = r.arena.New<CM2Model>();
            C44Matrix* parentMatrix = r.arena.New<C44Matrix>(1);
            parentMatrix->a0 = parentMatrix->b1 = parentMatrix->c2 = parentMatrix->d3 = 1.0f;
            parentMatrix->d0 = 40.0f, parentMatrix->d1 = 50.0f, parentMatrix->d2 = 60.0f;
            parent->m_fFlags = 0x1, parent->m_scene = r.model->m_scene, parent->m_shared = parentShared, parent->m_boneMatrices = parentMatrix;

            C44Matrix through{};
            through.a1 = 1.0f, through.b0 = -1.0f, through.c2 = 3.0f, through.d3 = 1.0f; // a turn and a stretch
            through.d0 = 7.0f, through.d1 = 8.0f, through.d2 = 9.0f;
            using Create = void(__fastcall*)(CParticleEmitter2*, void*, float*, float, const C44Matrix*);
            auto make = [&](CM2Model* attachedTo, bool local) {
                float particle[8] = {};
                r.model->m_attachParent = attachedTo;
                e->m_flags = local ? e->m_flags | 0x200u : e->m_flags & ~0x200u;
                e->m_flags &= ~0x40000u; // no ground projection
                reinterpret_cast<Create>(e->vftable[2])(e, nullptr, particle, 0.5f, &through);
                return C3Vector{particle[1], particle[2], particle[3]};
            };
            auto expected = [&](const C3Vector& view, bool local) {
                C3Vector at{};
                bg::InEmitter(emitterBone, record.m_position, view, at);
                if (local)
                    return at;
                const C3Vector turned = bg::Turn(through, at);
                return C3Vector{through.d0 + turned.x, through.d1 + turned.y, through.d2 + turned.z};
            };
            auto near = [](const C3Vector& a, const C3Vector& b) {
                return std::fabs(a.x - b.x) < 1e-3f && std::fabs(a.y - b.y) < 1e-3f && std::fabs(a.z - b.z) < 1e-3f;
            };
            const C3Vector parentJoint{40.0f, 50.0f, 61.5f};
            const C3Vector ownJoint = bg::Apply(emitterBone, ownBones[0].m_pivot);
            bool placed = e != nullptr;
            if (placed)
            {
                placed &= near(make(parent, true), expected(parentJoint, true));
                placed &= near(make(parent, false), expected(parentJoint, false));
                placed &= near(make(nullptr, false), expected(ownJoint, false));
                C44Matrix quarter{};
                quarter.a1 = 1.0f, quarter.b0 = -1.0f, quarter.c2 = 1.0f, quarter.d3 = 1.0f;
                const C3Vector turned = bg::Apply(quarter, expected(parentJoint, true));
                const C3Vector inBone{turned.x + record.m_position.x, turned.y + record.m_position.y, turned.z + record.m_position.z};
                placed &= near(bg::Apply(emitterBone, inBone), parentJoint); // the emitter's own matrix puts it back on the joint
            }
            r.model->m_attachParent = nullptr;
            g_loadedTable[2] = nullptr;
            Check(placed, "kind 4: a particle made by the plane, then moved onto the parent's bone, or the owner's own, in either space");
        }

        for (const Native& n : kLoadedCallees)
            n.standIn ? stock::Stub(n.at, n.standIn) : stock::Unstub(n.at);
        LoadedImage{}.Restore(original);
        face::ConfigureCopies(copies);
    }
