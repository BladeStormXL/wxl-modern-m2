// SPDX-License-Identifier: GPL-3.0-or-later
// The model programs test's build: the family table, the container's form of a compiled program, the cache on disk, and
// every family compiled through the SDK's helper as the extension compiles them.

#pragma once

namespace
{
    namespace fs = std::filesystem;

    /// The families: their names, their count by kind, the names the extension asks for, the distinct programs a family
    /// holds. Device-free.
    void Table()
    {
        const uint32_t count = mp::FamilyCount();
        std::set<std::string> names;
        uint32_t vertex = 0, pixel = 0, tests = 0, passes = 0, programs = 0, testPrograms = 0;
        for (uint32_t i = 0; i < count; ++i) {
            const mp::Family& family = mp::FamilyAt(i);
            names.insert(family.name);
            const uint32_t permutations = mp::Permutations(family);
            if (family.use == mp::Use::Test) {
                ++tests;
                testPrograms += permutations;
                continue;
            }
            programs += permutations;
            if (family.use == mp::Use::Pass)
                ++passes;
            else
                ++(family.vertex ? vertex : pixel);
        }
        Check(names.size() == count, "every family has its own name");
        Check(vertex == 6 && pixel == 75 && passes == 2 && tests == 28 && programs == 540 + 1200 + 2 && testPrograms == 448,
              "6 vertex and 75 pixel families of the client's permutations (540 and 1200 programs), the ground conform pass's 2, "
              "the tests' 28 copies of the client's combiners (448)");

        // The names the extension asks for: the edge fade's, the particles' and the decal masks' (render/Programs.cpp), a cross-fade program
        // for each combiner (lod/Effects.cpp), the depth fade's for each combiner and coordinate sets (DepthFadeRule.hpp).
        bool asked = true;
        for (const char* name : {"WxlModelEdgeFade_T1", "WxlModelEdgeFade_T1_T2", "WxlModelEdgeFade_T1_ENV", "WxlModelDiffuse_T1_T1",
                                 "WxlParticleMulti", "WxlRibbonMulti", "WxlParticleMultiPixel", "Combiners_Opaque_Mod2xNA_Alpha_Add",
                                 "Combiners_Mod_AddAlpha", "Combiners_Opaque_Alpha", "WxlProjectedMask_ModMod",
                                 "WxlProjectedMask_ModMod_BlendAdd", "WxlProjectedMask_ModAdd"})
            asked = asked && Named(name);
        std::vector<std::string> combiners(std::begin(kCombiners), std::end(kCombiners));
        combiners.insert(combiners.end(), {"Opaque_Mod2xNA_Alpha_Add", "Mod_AddAlpha", "Opaque_Alpha"});
        for (const std::string& name : combiners) {
            asked = asked && Named(("WxlModelFade_" + name).c_str()) && mp::FamilyOf(("WxlModelCombiner_" + name).c_str()) == count;
            for (uint32_t sets : {1u, 2u}) {
                char family[96];
                if (wxl_modern_m2::render::depthfade::FamilyFor(("Combiners_" + name).c_str(), sets, family))
                    asked = asked && Named(family);
            }
        }
        bool plain = true;
        for (const char* name : kCombiners)
            plain = plain && mp::FamilyOf((std::string("WxlModelCombiner_") + name).c_str(), true) < count;
        Check(asked && plain, "each name the extension asks for is a family of its own; the tests' copies are the tests' alone");

        // The permutations: a model vertex family 54 programs (the unlit ones without local lights), a particle's 6, a
        // ribbon's 1, a combiner's 14 (the filtering only where a shadow map is read), the particles' pixel 2.
        bool distinct = true;
        for (uint32_t i = 0; i < count; ++i) {
            const mp::Family& family = mp::FamilyAt(i);
            std::set<std::string> macros;
            for (uint32_t p = 0; p < mp::Permutations(family); ++p)
                macros.insert(mp::Macros(family, p));
            const size_t expected = family.source == mp::Source::ModelFade        ? 54
                                    : family.source == mp::Source::ParticleVertex ? (family.kind ? 1 : 6)
                                    : family.source == mp::Source::ModelPixel     ? 14
                                    : family.source == mp::Source::ParticlePixel  ? 2
                                                                                  : 1;
            distinct = distinct && macros.size() == expected;
        }
        Check(distinct, "the distinct programs of a family: 54 a model vertex family, 6 and 1 the particles' and ribbons', 14 a combiner");
    }

    void Code()
    {
        // A small ps_3_0 program: a comment, a sampler declaration (s3), a projected read, the end.
        const uint32_t words[] = {
            0xFFFF0300u,
            0x0000FFFEu | (2u << 16), 0x11111111u, 0x22222222u,
            31u | (2u << 24), 0x90000000u, 0xA0000803u,
            66u | (1u << 16) | (3u << 24), 0x80000000u, 0x90E40000u, 0xA0E40003u,
            0x0000FFFFu,
        };
        mp::Blob blob;
        const bool done = mp::Finish(words, sizeof words / sizeof words[0], blob);
        uint32_t read[16] = {};
        if (blob.code.size() <= sizeof read)
            std::memcpy(read, blob.code.data(), blob.code.size());
        Check(done && mp::Valid(blob) && blob.code.size() == 9 * 4 && read[0] == 0xFFFF0300u && read[1] == (31u | (2u << 24)) &&
                  read[4] == (95u | (3u << 24)) && read[8] == 0x0000FFFFu && blob.samplers == (1u << 3),
              "the container's form: the comment dropped, the projected read an explicit level read, the declared samplers the mask");
        mp::Blob cut;
        uint32_t wrong[] = {0xFFFF0200u, 0x0000FFFFu};
        Check(!mp::Finish(words, 6, cut) && !mp::Valid(cut) && !mp::Finish(wrong, 2, cut),
              "a program cut short, or of a version other than 3.0, is refused");
    }

    void Cache()
    {
        std::error_code error;
        const fs::path folder = fs::temp_directory_path() / "wxl-modern-m2-programs-test-cache";
        fs::remove_all(folder, error);
        mp::Blob blob, back;
        blob.code.assign({0x00, 0x03, 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x00});
        blob.samplers = 0x2007;
        Check(mp::cache::Store(folder, 0x1234567890ABCDEFull, blob) && mp::cache::Load(folder, 0x1234567890ABCDEFull, back) &&
                  back.code == blob.code && back.samplers == blob.samplers && !mp::cache::Load(folder, 0x1111111111111111ull, back),
              "a program kept in the cache reads back as it was, another key is a miss");
        // A damaged file is a miss, and goes.
        const fs::path file = folder / "1234567890abcdef.mpc";
        if (std::FILE* f = _wfopen(file.c_str(), L"r+b")) {
            std::fseek(f, 30, SEEK_SET);
            std::fputc(0x55, f);
            std::fclose(f);
        }
        Check(!mp::cache::Load(folder, 0x1234567890ABCDEFull, back) && !fs::exists(file, error), "a damaged file is a miss and is deleted");
        mp::cache::Store(folder, 1, blob);
        mp::cache::Store(folder, 2, blob);
        Check(mp::cache::Prune(folder, {1}) == 1 && mp::cache::Load(folder, 1, back) && !mp::cache::Load(folder, 2, back),
              "the files whose program is no longer wanted are pruned");
        fs::remove_all(folder, error);
    }

    /// The first cache file of a folder, damaged.
    bool Damage(const fs::path& folder)
    {
        std::error_code error;
        for (const fs::directory_entry& entry : fs::directory_iterator(folder, error))
            if (entry.path().extension() == ".mpc") {
                std::FILE* f = _wfopen(entry.path().c_str(), L"r+b");
                if (!f)
                    return false;
                std::fseek(f, 0, SEEK_END);
                const long size = std::ftell(f);
                std::fseek(f, size - 12, SEEK_SET);
                std::fputc(0x7F, f);
                std::fclose(f);
                return true;
            }
        return false;
    }

    /// Every family compiled (its cache in the system's temporary folder, kept between runs: the keys name the source),
    /// into g_library; read back from the cache; a damaged file compiled again. False when some family did not compile.
    bool Compiled()
    {
        Check(!wxl::d3d9::CompileProgram("float4 main( : COLOR { return 0; }", "main", "ps_3_0", {}, "broken"),
              "a program that does not compile is refused by the helper");
        mp::Options options;
        options.folder = fs::temp_directory_path() / "wxl-modern-m2-programs-test";
        options.progress = false;
        options.tests = true;
        mp::BuildStats first;
        g_library = mp::Build(options, &first);
        const bool whole = first.failed == 0 && first.familiesReady == first.families && first.families == mp::FamilyCount();
        Check(whole, "every program of every family compiles (" + std::to_string(first.programs) + " distinct, " +
                         std::to_string(first.compiled) + " compiled now)");

        mp::BuildStats second;
        const mp::Library again = mp::Build(options, &second);
        bool same = second.compiled == 0 && second.cached == first.programs && again.blobs.size() == g_library.blobs.size();
        for (size_t k = 0; same && k < again.blobs.size(); ++k)
            same = again.blobs[k].code == g_library.blobs[k].code && again.blobs[k].samplers == g_library.blobs[k].samplers;
        Check(same, "a second start reads every program from the cache, as compiled, and compiles none");
        mp::BuildStats third;
        const bool damaged = Damage(options.folder);
        mp::Build(options, &third);
        Check(damaged && third.compiled == 1 && third.cached + 1 == first.programs && third.failed == 0,
              "a damaged cache file is compiled again, the others are read");
        return whole;
    }
}
