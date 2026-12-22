// SPDX-License-Identifier: GPL-3.0-or-later
// The native stock test's CM2Model::InitializeLoaded beside Wow.exe's, on invented models through Wow.exe's entry point
// (its own function, then the native laid over it), from the same memory: every client function it calls is a recorder
// (the allocators hand out a fixed pattern, the constructors write one and give the object back as the client's do),
// so both runs see the same world. Compared: the result, every call with its arguments bit for bit (scene time and
// model flags at each deferred call), the bytes of the model's arena, of the block and matrices, and the client's
// three shared ribbon arrays. The padding of ribbon and attachment states is masked, and so are the bits 3 and up of
// a particle's material (expected to differ).

#pragma once

    // ---- the callees recorded ----

    Arena g_loadedHeap{0x40000};  // what SMemAlloc and AllocA16 hand out (a fixed pattern before each run)
    uint32_t g_loadedHeapUsed = 0, g_loadedCameras = 0;
    int g_loadedAllocs = 0, g_loadedFailAt = -1;  // the allocation refused: 0 the block, 1 and 2 the matrix arrays
    uint16_t g_loadedFallback = 0x0011;
    int32_t g_loadedHas = 1;
    void* g_loadedTable[16] = {};  // the emitters' virtual table (setters 6 to 10 recorded)

    uint8_t* LoadedTake(uint32_t size)
    {
        const uint32_t at = (g_loadedHeapUsed + 15) & ~15u;
        g_loadedHeapUsed = at + size;
        if (g_loadedHeapUsed > g_loadedHeap.size)
        {
            std::printf("FAIL the InitializeLoaded heap is too small\n");
            std::abort();
        }
        return g_loadedHeap.Base() + at;
    }
    void* LoadedAllocate(uint32_t size) { return g_loadedAllocs++ == g_loadedFailAt ? nullptr : LoadedTake(size); }

    void LoadedCall(const char* what, const void* self, std::initializer_list<uint32_t> args)
    {
        std::string line = std::string(what) + " " + std::to_string(AddressOf(self));
        for (uint32_t a : args)
            line += " " + std::to_string(a);
        g_partCalls.push_back(line);
    }
    /// A deferred call's target: the model, its scene's time and flags then, the arguments.
    void LoadedTarget(const char* what, CM2Model* m, std::initializer_list<uint32_t> args)
    {
        Note("%s time %u flags %08X", what, m->m_scene->m_time, m->m_fFlags);
        LoadedCall(what, m, args);
    }

    void* __stdcall LoadedAlloc(size_t n, const char* f, int32_t line, uint32_t flags) { return Note("alloc %u %s %d %u", unsigned(n), f, line, flags), LoadedAllocate(uint32_t(n)); }
    int32_t __stdcall LoadedFree(void* p, const char* f, int32_t line, uint32_t flags) { return Note("free %08X %s %d %u", AddressOf(p), f, line, flags), 1; }
    void* __cdecl LoadedA16(uint32_t n, const char* f, int32_t line) { return Note("a16 %u %s %d", n, f, line), LoadedAllocate(n); }
    CTexture* __cdecl LoadedDuplicate(CTexture* t) { return Note("duplicate %08X", AddressOf(t)), reinterpret_cast<CTexture*>(uintptr_t(t) + 0x10); }
    void __cdecl LoadedClose(HOBJECT__* h) { Note("close %08X", AddressOf(h)); }
    void __cdecl LoadedObjectFree(uint32_t heap, uint32_t handle) { Note("objectfree %08X %08X", heap, handle); }
    void __fastcall LoadedDtor(CM2Model* m, void*) { Note("dtor %08X", AddressOf(m)), m->m_handle ^= 0x10000; } // shows a handle read before
    void __fastcall LoadedDetach(CM2Model* c, void*)
    {
        Note("detach %08X", AddressOf(c));
        *c->m_attachPrev = c->m_attachNext;
        if (c->m_attachNext)
            c->m_attachNext->m_attachPrev = c->m_attachPrev;
        c->m_attachParent = nullptr, c->m_attachPrev = nullptr, c->m_attachNext = nullptr;
    }
    M2SequenceFallback* __fastcall LoadedFallback(CM2Model* m, void*, M2SequenceFallback* out, uint32_t id)
    {
        LoadedCall("fallback", m, {id});
        *out = {g_loadedFallback, 0x7777};
        return out;
    }
    int32_t __fastcall LoadedHas(CM2Model* m, void*, M2Data* d, uint32_t id) { return LoadedCall("has", m, {AddressOf(d), id}), g_loadedHas; }
    void __fastcall LoadedUpdate(CM2Model* m, void*) { LoadedTarget("updateloaded", m, {}); }

    // The deferred calls' targets (and the rest sequence's).
    void __fastcall LoadedTexture(CM2Model* m, void*, uint32_t a, CTexture* t) { LoadedTarget("replacetexture", m, {a, AddressOf(t)}); }
    void __fastcall LoadedGeometry(CM2Model* m, void*, uint32_t a, uint32_t b, int32_t c) { LoadedTarget("geometry", m, {a, b, uint32_t(c)}); }
    void __fastcall LoadedRange(CM2Model* m, void*, uint32_t a, uint32_t b, uint32_t c) { LoadedTarget("range", m, {a, b, c}); }
    void __fastcall LoadedOptimize(CM2Model* m, void*) { LoadedTarget("optimize", m, {}); }
    void __fastcall LoadedBoneFlags(CM2Model* m, void*, uint32_t a, uint32_t b, uint32_t c) { LoadedTarget("boneflags", m, {a, b, c}); }
    void __fastcall LoadedSequence(CM2Model* m, void*, uint32_t a, uint32_t b, uint32_t c, uint32_t d, float e, uint32_t f, uint32_t g)
    {
        LoadedTarget("sequence", m, {a, b, c, d, Bits(e), f, g});
    }
    void __fastcall LoadedUnset(CM2Model* m, void*, uint32_t a, uint32_t b, uint32_t c) { LoadedTarget("unset", m, {a, b, c}); }
    void __fastcall LoadedTime(CM2Model* m, void*, uint32_t a, uint32_t b) { LoadedTarget("time", m, {a, b}); }
    void __fastcall LoadedSpeed(CM2Model* m, void*, uint32_t a, float b) { LoadedTarget("speed", m, {a, Bits(b)}); }
    void __fastcall LoadedProcedural(CM2Model* m, void*, uint32_t a, const C44Matrix* x)
    {
        uint32_t w[16];
        std::memcpy(w, x, sizeof w);
        LoadedTarget("procedural", m, {a, AddressOf(x), w[0], w[5], w[10], w[15], w[3], w[12]});
    }
    void __fastcall LoadedLight(CM2Model* m, void*, uint32_t a, uint32_t b) { LoadedTarget("lightenabled", m, {a, b}); }
    void __fastcall LoadedColors(CM2Model* m, void*, uint32_t a, CImVector b, CImVector c, CImVector d) { LoadedTarget("colors", m, {a, Bits(b), Bits(c), Bits(d)}); }
    void __fastcall LoadedEmitters(CM2Model* m, void*, uint32_t a) { LoadedTarget("emitters", m, {a}); }
    void __fastcall LoadedRibbons(CM2Model* m, void*, uint32_t a) { LoadedTarget("ribbons", m, {a}); }
    void __fastcall LoadedLoadSequence(CM2Model* m, void*, uint32_t a) { LoadedTarget("loadsequence", m, {a}); }

    // Bones, lights, cameras.
    M2ModelBone* __fastcall LoadedBoneCtor(M2ModelBone* b, void*) { Note("bone %08X", AddressOf(b)), std::memset(b, 0x3C, sizeof *b); return b; }
    M2ModelLight* __fastcall LoadedLightCtor(M2ModelLight* l, void*) { Note("light %08X", AddressOf(l)), std::memset(l, 0x4D, sizeof *l); return l; }
    void __fastcall LoadedLightInit(CM2Light* l, void*, CM2Scene* s) { LoadedCall("lightinit", l, {AddressOf(s)}); }
    void __fastcall LoadedLightType(CM2Light* l, void*, uint32_t t) { LoadedCall("lighttype", l, {t}); }
    CCamera* __cdecl LoadedCameraCreate() { return Note("cameracreate"), reinterpret_cast<CCamera*>(uintptr_t{0xCA000000} + 0x10 * ++g_loadedCameras); }
    void __cdecl LoadedCameraFloat(CCamera* c, int32_t field, float v) { Note("camerafloat %08X %d %08X", AddressOf(c), field, Bits(v)); }

    // Ribbons: the shared arrays grown in the heap as their ReallocData would.
    template <class A>
    void LoadedGrow(const char* what, A& a, uint32_t n)
    {
        Note("%s %u (%u %u %u)", what, n, a.m_alloc, a.m_count, a.m_chunk);
        if (n <= a.m_alloc)
            return;
        auto* p = reinterpret_cast<decltype(a.m_data)>(LoadedTake(n * uint32_t{sizeof *a.m_data}));
        if (a.m_data)
            std::memcpy(p, a.m_data, a.m_count * sizeof *a.m_data);
        a.m_data = p, a.m_alloc = n;
    }
    void __fastcall LoadedMatCount(TSGrowableArray_CRibbonMat* a, void*, uint32_t n) { LoadedGrow("matcount", *a, n), a->m_count = n; }
    void __fastcall LoadedTexRealloc(TSGrowableArray_CTexture_ptr* a, void*, uint32_t n) { LoadedGrow("texrealloc", *a, n); }
    void __fastcall LoadedTypeRealloc(TSGrowableArray_unsignedint* a, void*, uint32_t n) { LoadedGrow("typerealloc", *a, n); }
    int32_t __cdecl LoadedAtExit(void (*f)()) { return Note("atexit %08X", AddressOf(reinterpret_cast<const void*>(f))), 0; }
    CRibbonEmitter* __fastcall LoadedRibbonCtor(CRibbonEmitter* e, void*) { Note("ribbon %08X", AddressOf(e)), std::memset(e, 0x5E, sizeof *e); return e; }
    void __fastcall LoadedRibbonInit(CRibbonEmitter* e, void*, float rate, float life, const CImVector* color, TSGrowableArray_CTexture_ptr* t,
                                     TSGrowableArray_CRibbonMat* m, TSGrowableArray_unsignedint* types, const CAaRect* r, uint32_t rows, uint32_t cols)
    {
        LoadedCall("ribboninit", e, {Bits(rate), Bits(life), Bits(*color), AddressOf(t), AddressOf(m), AddressOf(types), Bits(r->minX), Bits(r->minY),
                                     Bits(r->maxX), Bits(r->maxY), rows, cols, t->m_count, m->m_count, types->m_count});
        for (uint32_t j = 0; j < t->m_count && j < m->m_count && j < types->m_count; ++j)
        {
            uint32_t word;
            std::memcpy(&word, &m->m_data[j], 4);
            Note("  pass %u %08X %08X %u %u", j, AddressOf(t->m_data[j]), word, m->m_data[j].m_blendMode, types->m_data[j]);
        }
    }
    void __fastcall LoadedRibbonGravity(CRibbonEmitter* e, void*, float g) { LoadedCall("ribbongravity", e, {Bits(g)}); }
    void __fastcall LoadedRibbonData(CRibbonEmitter* e, void*, int32_t on) { LoadedCall("ribbondata", e, {uint32_t(on)}); }

    // Particles.
    M2ModelParticle* __fastcall LoadedParticleCtor(M2ModelParticle* p, void*) { Note("particle %08X", AddressOf(p)), std::memset(p, 0x6F, sizeof *p); return p; }
    template <uint32_t Kind, uint32_t Size>
    CParticleEmitter2* __fastcall LoadedEmitterCtor(CParticleEmitter2* e, void*)
    {
        Note("emitter %u %08X", Kind, AddressOf(e));
        std::memset(e, int(0x70 + Kind), Size);
        e->vftable = g_loadedTable;
        return e;
    }
    template <int Slot>
    void __fastcall LoadedVirtual(CParticleEmitter2* e, void*, float v) { LoadedCall("virtual", e, {uint32_t(Slot), Bits(v)}); }
    /// The plane's particle maker (slot 2), as a plane of no width makes it: at the emitter's origin, in its space.
    void __fastcall LoadedCreate(CParticleEmitter2* e, void*, float* particle, float time, const C44Matrix* t)
    {
        LoadedCall("create", e, {Bits(time)});
        const bool local = e->m_flags & 0x200; // kept in the emitter's space: not through its matrix
        particle[1] = local ? 0.0f : t->d0, particle[2] = local ? 0.0f : t->d1, particle[3] = local ? 0.0f : t->d2;
    }
    void __fastcall LoadedZsource(CParticleEmitter2* e, void*, float v) { LoadedCall("zsource", e, {Bits(v)}); }
    void __fastcall LoadedStyle(CParticleEmitter2* e, void*, uint32_t a, uint32_t b, float c, uint32_t d) { LoadedCall("style", e, {a, b, Bits(c), d, e->m_flags}); }
    void __fastcall LoadedDimensions(CParticleEmitter2* e, void*, uint32_t a, uint32_t b) { LoadedCall("dimensions", e, {a, b}); }
    void __fastcall LoadedRandom(CParticleEmitter2* e, void*, uint32_t a) { LoadedCall("random", e, {a}); }
    void __fastcall LoadedMaterial(CParticleEmitter2* e, void*, const CParticleMat* m, CTexture* t) { LoadedCall("material", e, {m->m_blendMode, m->m_flags & 7, AddressOf(t)}); }
    void __fastcall LoadedGetColors(CParticleEmitter2* e, void*, CImVector* a, CImVector* b, CImVector* c)
    {
        LoadedCall("getcolors", e, {Bits(*a), Bits(*b), Bits(*c)});
        *a = {1, 2, 3, 4}, *b = {5, 6, 7, 8}, *c = {9, 10, 11, 12};
    }
    void __fastcall LoadedSetColors(CParticleEmitter2* e, void*, const CImVector* a, const CImVector* b, const CImVector* c) { LoadedCall("setcolors", e, {Bits(*a), Bits(*b), Bits(*c)}); }
    void __fastcall LoadedTwinkle(CParticleEmitter2* e, void*, const CRange* r) { LoadedCall("twinkle", e, {AddressOf(r), Bits(r->m_l), Bits(r->m_h)}); }
    void __fastcall LoadedFollow(CParticleEmitter2* e, void*, float a, float b, float c, float d) { LoadedCall("follow", e, {Bits(a), Bits(b), Bits(c), Bits(d)}); }
    void __fastcall LoadedSetModel(CParticleEmitter2* e, void*, CM2Scene* s, const char* n) { Note("setmodel %08X %08X %s", AddressOf(e), AddressOf(s), n); }
    void __fastcall LoadedChildren(CParticleEmitter2* e, void*, CM2Scene* s, const char* n) { Note("children %08X %08X %s", AddressOf(e), AddressOf(s), n); }
    void __fastcall LoadedSimple(CParticleEmitter2* e, void*) { LoadedCall("simple", e, {e->m_flags}); }
    void __fastcall LoadedSpline(CParticleEmitter2* e, void*, const C3Vector* p, uint32_t n) { LoadedCall("spline", e, {AddressOf(p), n}); }

    const Native kLoadedCallees[] = {
        {off::SMemAlloc, reinterpret_cast<const void*>(&LoadedAlloc), reinterpret_cast<const void*>(&SMemAllocStub)},
        {off::SMemFree, reinterpret_cast<const void*>(&LoadedFree), reinterpret_cast<const void*>(&SMemFreeStub)},
        {off::SIMD::AllocA16, reinterpret_cast<const void*>(&LoadedA16), reinterpret_cast<const void*>(&AllocA16)},
        {off::HandleDuplicate, reinterpret_cast<const void*>(&LoadedDuplicate)},
        {off::HandleClose, reinterpret_cast<const void*>(&LoadedClose), reinterpret_cast<const void*>(&NoClose)},
        {off::ObjectFree, reinterpret_cast<const void*>(&LoadedObjectFree)},
        {off::CM2Model::dtor, reinterpret_cast<const void*>(&LoadedDtor)},
        {off::CM2Model::DetachFromParent, reinterpret_cast<const void*>(&LoadedDetach)},
        {off::CM2Model::SequenceFallbackById, reinterpret_cast<const void*>(&LoadedFallback)},
        {off::CM2Model::HasSequence, reinterpret_cast<const void*>(&LoadedHas)},
        {off::CM2Model::UpdateLoaded, reinterpret_cast<const void*>(&LoadedUpdate)},
        {off::CM2Model::ReplaceTexture, reinterpret_cast<const void*>(&LoadedTexture)},
        {off::CM2Model::SetGeometryVisible, reinterpret_cast<const void*>(&LoadedGeometry)},
        {off::CM2Model::SetGeosetVisibilityRange, reinterpret_cast<const void*>(&LoadedRange)},
        {off::CM2Model::OptimizeVisibleGeometry, reinterpret_cast<const void*>(&LoadedOptimize)},
        {off::CM2Model::SetBoneFlags, reinterpret_cast<const void*>(&LoadedBoneFlags)},
        {off::CM2Model::SetBoneSequence, reinterpret_cast<const void*>(&LoadedSequence)},
        {off::CM2Model::UnsetBoneSequence, reinterpret_cast<const void*>(&LoadedUnset)},
        {off::CM2Model::SetBoneSequenceTime, reinterpret_cast<const void*>(&LoadedTime)},
        {off::CM2Model::SetBoneSequenceSpeed, reinterpret_cast<const void*>(&LoadedSpeed)},
        {off::CM2Model::SetBoneProceduralTransform, reinterpret_cast<const void*>(&LoadedProcedural)},
        {off::CM2Model::SetLightEnabled, reinterpret_cast<const void*>(&LoadedLight)},
        {off::CM2Model::ReplaceParticleColor, reinterpret_cast<const void*>(&LoadedColors)},
        {off::CM2Model::SetEmittersEnabled, reinterpret_cast<const void*>(&LoadedEmitters)},
        {off::CM2Model::SetRibbonsEnabled, reinterpret_cast<const void*>(&LoadedRibbons)},
        {off::CM2Model::LoadSequence, reinterpret_cast<const void*>(&LoadedLoadSequence)},
        {off::M2ModelBone::ctor, reinterpret_cast<const void*>(&LoadedBoneCtor)},
        {off::M2ModelLight::ctor, reinterpret_cast<const void*>(&LoadedLightCtor)},
        {off::CM2Light::Initialize, reinterpret_cast<const void*>(&LoadedLightInit)},
        {off::CM2Light::SetLightType, reinterpret_cast<const void*>(&LoadedLightType)},
        {off::CameraCreate, reinterpret_cast<const void*>(&LoadedCameraCreate)},
        {off::CameraSetFloat, reinterpret_cast<const void*>(&LoadedCameraFloat)},
        {off::TSGrowableArray_CRibbonMat::SetCount, reinterpret_cast<const void*>(&LoadedMatCount)},
        {off::TSFixedArray_T::ReallocData_6169A0, reinterpret_cast<const void*>(&LoadedTexRealloc)},
        {off::TSFixedArray_unsigned_int::ReallocData, reinterpret_cast<const void*>(&LoadedTypeRealloc)},
        {off::crt::atexit, reinterpret_cast<const void*>(&LoadedAtExit)},
        {off::CRibbonEmitter::ctor, reinterpret_cast<const void*>(&LoadedRibbonCtor)},
        {off::CRibbonEmitter::Initialize, reinterpret_cast<const void*>(&LoadedRibbonInit)},
        {off::CRibbonEmitter::SetGravity, reinterpret_cast<const void*>(&LoadedRibbonGravity)},
        {off::CRibbonEmitter::SetDataEnabled, reinterpret_cast<const void*>(&LoadedRibbonData)},
        {off::M2ModelParticle::ctor, reinterpret_cast<const void*>(&LoadedParticleCtor)},
        {off::CPlaneParticleEmitter::ctor, reinterpret_cast<const void*>(&LoadedEmitterCtor<1, 0x244>)},
        {off::CSphereParticleEmitter::ctor, reinterpret_cast<const void*>(&LoadedEmitterCtor<2, 0x248>)},
        {off::CSplineParticleEmitter::ctor, reinterpret_cast<const void*>(&LoadedEmitterCtor<3, 0x40C>)},
        {off::CSplineParticleEmitter::SetSpline, reinterpret_cast<const void*>(&LoadedSpline)},
        {off::CParticleEmitter2::SetZsource, reinterpret_cast<const void*>(&LoadedZsource)},
        {off::CParticleEmitter2::SetParticleStyle, reinterpret_cast<const void*>(&LoadedStyle)},
        {off::CParticleEmitter2::SetTextureDimensions, reinterpret_cast<const void*>(&LoadedDimensions)},
        {off::CParticleEmitter2::SetChooseRandomTexture, reinterpret_cast<const void*>(&LoadedRandom)},
        {off::CParticleEmitter2::SetMaterial, reinterpret_cast<const void*>(&LoadedMaterial)},
        {off::CParticleEmitter2::GetReplacementColors, reinterpret_cast<const void*>(&LoadedGetColors)},
        {off::CParticleEmitter2::SetParticleColors, reinterpret_cast<const void*>(&LoadedSetColors)},
        {off::CParticleEmitter2::SetTwinkleScale, reinterpret_cast<const void*>(&LoadedTwinkle)},
        {off::CParticleEmitter2::SetFollowParams, reinterpret_cast<const void*>(&LoadedFollow)},
        {off::CParticleEmitter2::SetModel, reinterpret_cast<const void*>(&LoadedSetModel)},
        {off::CParticleEmitter2::CreateChildEmittersFromModel, reinterpret_cast<const void*>(&LoadedChildren)},
        {off::CParticleEmitter2::DetermineIfSimple, reinterpret_cast<const void*>(&LoadedSimple)},
    };
