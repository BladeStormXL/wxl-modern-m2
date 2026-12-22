// SPDX-License-Identifier: GPL-3.0-or-later
// The model programs: the family table, the compiled code's form and the cache on disk; then every family and
// permutation compiled from programs/*.hlsl as the extension compiles them (render/ProgramBuild.hpp) is a whole program
// whose sampler mask is its declarations, runs, and (given the client's own programs) gives the client's outputs
// wherever its edge fade is off and the edge fade's alpha where it is on; the level cross-fade's pixel programs are the
// client's combiners, colour, alpha and discard, in all 16 permutations, and keep the pixels the fade's rule gives their
// level; the projected decals' mask programs are the client's projected combiners where the mask is full, and draw
// nothing where it is empty.
//
//   wxl-modern-m2-programs [<the client's Shaders folder>]   (77: no shader compiler, or no client programs given)

#include "ProgramMachine.hpp"

#include "render/Combiner.hpp"
#include "render/DepthFadeRule.hpp"
#include "render/DrawTag.hpp"
#include "render/ProgramBuild.hpp"
#include "render/ProgramCache.hpp"
#include "render/ProgramCode.hpp"
#include "render/ProgramFamilies.hpp"
#include "lod/Fade.hpp"
#include "lod/FadeAlpha.hpp"

#include "wxl/d3d9/Programs.hpp"

#include <cmath>
#include <cstring>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <system_error>
#include <vector>

using namespace programs;
namespace mp = wxl_modern_m2::programs;

namespace
{
    int g_checks = 0, g_failures = 0;

    void Check(bool ok, const std::string& what)
    {
        ++g_checks;
        if (!ok)
            ++g_failures;
        std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    }

    Container Read(const std::string& path)
    {
        std::ifstream f(path, std::ios::binary);
        const std::vector<uint8_t> bytes = f ? std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {}) : std::vector<uint8_t>{};
        Container c = ReadContainer(bytes);
        if (bytes.empty())
            c.error = "absent";
        return c;
    }

    /// Every family compiled (the tests' families too), made by Compiled().
    mp::Library g_library;

    /// A family of ours as compiled: each permutation's sampler mask and code, as the client's container holds them.
    Container Ours(const std::string& name)
    {
        Container c;
        const uint32_t index = mp::FamilyOf(name.c_str(), true);
        if (!g_library.Ready(index)) {
            c.error = "not compiled";
            return c;
        }
        for (uint32_t blob : g_library.blobOf[index]) {
            const mp::Blob& code = g_library.blobs[blob];
            Container::Program p;
            p.samplers = code.samplers;
            p.code.resize(code.code.size() / 4);
            std::memcpy(p.code.data(), code.code.data(), p.code.size() * 4);
            c.programs.push_back(std::move(p));
        }
        return c;
    }

    /// Every program of a family whole (its kind's version token, an end token last), its sampler mask (which the device
    /// is given) the samplers it declares.
    bool Whole(const Container& c, bool vertex)
    {
        bool whole = !c.programs.empty();
        for (const auto& p : c.programs) {
            Machine m(p.code);
            uint32_t declared = 0;
            for (const auto& sampler : m.Samplers())
                declared |= 1u << sampler.first;
            whole = whole && m.Valid() && m.Pixel() != vertex && !p.code.empty() && p.code.back() == 0x0000FFFFu && p.samplers == declared;
        }
        return whole;
    }

    /// A family the extension makes by that name (render/ProgramFamilies.hpp, not one of the tests').
    bool Named(const char* name) { return mp::FamilyOf(name) < mp::FamilyCount() && mp::FamilyAt(mp::FamilyOf(name)).use == mp::Use::Model; }

    struct Random
    {
        uint64_t s;
        uint32_t Next()
        {
            s ^= s << 13, s ^= s >> 7, s ^= s << 17;
            return static_cast<uint32_t>(s >> 11);
        }
        float Unit() { return static_cast<float>(Next() & 0xFFFFFF) / 16777216.0f; }
        float Range(float a, float b) { return a + (b - a) * Unit(); }
    };

    bool Near(float a, float b) { return std::fabs(a - b) <= 2e-3f * std::fmax(1.0f, std::fabs(a)); }

    struct Family
    {
        const char* ours;
        const char* stock;
    };
    const Family kFamilies[] = {{"WxlModelEdgeFade_T1", "Diffuse_T1"},
                                {"WxlModelEdgeFade_T1_T2", "Diffuse_T1_T2"},
                                {"WxlModelEdgeFade_T1_ENV", "Diffuse_T1_Env"}};

    // The inputs both programs are given, by their semantic: a position, a unit normal, bone weights and indices.
    void Feed(Machine& m, Random rng)
    {
        for (uint32_t usage : {kPosition, kBlendWeight, kBlendIndices, kNormal, kTexcoord})
            for (uint32_t index = 0; index < 2; ++index) {
                const int reg = m.Input(usage, index);
                Vec v{rng.Range(-2, 2), rng.Range(-2, 2), rng.Range(-2, 2), 1.0f};
                if (usage == kNormal) {
                    const float n = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
                    for (int k = 0; k < 3; ++k)
                        v[k] /= n;
                } else if (usage == kBlendWeight) {
                    const float a = rng.Range(0.1f, 1), b = rng.Range(0.1f, 1), c = rng.Range(0.1f, 1), d = rng.Range(0.1f, 1);
                    const float t = a + b + c + d;
                    v = {a / t, b / t, c / t, d / t};
                } else if (usage == kBlendIndices) {
                    v = {float(rng.Next() % 4), float(rng.Next() % 4), float(rng.Next() % 4), float(rng.Next() % 4)};
                }
                if (reg >= 0)
                    m.v[reg] = v;
            }
    }

    // The same constants for both: random rows, the fog row with a positive exponent.
    void Constants(Machine& m, Random rng)
    {
        for (uint32_t k = 0; k < 256; ++k)
            m.c[k] = {rng.Range(-1, 1), rng.Range(-1, 1), rng.Range(-1, 1), rng.Range(0.2f, 1)};
        m.c[30] = {rng.Range(0.01f, 0.1f), rng.Range(0.1f, 1.0f), rng.Range(0.5f, 1.5f), 0};
    }

    void Families(const std::string& stock)
    {
        for (const Family& family : kFamilies) {
            const Container mine = Ours(family.ours);
            Check(mine.error.empty() && mine.programs.size() == 90, std::string(family.ours) + ": 90 permutations compiled");
            if (mine.programs.size() != 90)
                continue;

            Check(Whole(mine, true), std::string(family.ours) + ": every permutation a whole vs_3_0 program, its sampler mask its declarations");

            bool runs = true;
            for (uint32_t k = 0; k < 90; ++k) {
                Machine m(mine.programs[k].code);
                Feed(m, Random{k + 7});
                Constants(m, Random{k + 99});
                runs = runs && m.Valid() && !m.Pixel() && m.Run();
            }
            Check(runs, std::string(family.ours) + ": every permutation runs");

            if (stock.empty())
                continue;
            const Container theirs = Read(stock + "/vertex/vs_3_0/" + family.stock + ".bls");
            Check(theirs.error.empty() && theirs.programs.size() == 90, std::string(family.stock) + ": the client's 90 permutations read");
            if (theirs.programs.size() != 90)
                continue;

            int differing = 0, shown = 0;
            for (uint32_t k = 0; k < 90; ++k) {
                Machine a(theirs.programs[k].code), b(mine.programs[k].code);
                for (uint32_t trial = 0; trial < 6; ++trial) {
                    Feed(a, Random{k * 31 + trial + 1});
                    Feed(b, Random{k * 31 + trial + 1});
                    Constants(a, Random{k * 17 + trial + 5});
                    Constants(b, Random{k * 17 + trial + 5});
                    b.c[240] = {0.2f, 2.0f, 1.3f, 0.0f}; // an edge fade off: the client's alpha
                    if (!a.Run() || !b.Run()) {
                        ++differing;
                        continue;
                    }
                    bool ok = true;
                    for (uint32_t usage : {kPosition, kColor, kTexcoord, kFog})
                        for (uint32_t index = 0; index < 8; ++index) {
                            const int ra = a.Output(usage, index), rb = b.Output(usage, index);
                            if ((ra < 0) != (rb < 0)) {
                                ok = false;
                                continue;
                            }
                            if (ra < 0)
                                continue;
                            for (int c = 0; c < 4; ++c)
                                // A component the client's program leaves unwritten reads zero: compared only where it writes.
                                if (!Near(a.o[ra][c], b.o[rb][c]) && (a.o[ra][c] != 0.0f || usage == kPosition || usage == kColor))
                                    ok = false;
                        }
                    if (!ok && shown++ < 400)
                        std::printf("  %s permutation %u trial %u differs\n", family.ours, k, trial);
                    differing += !ok;
                }
            }
            Check(differing == 0, std::string(family.ours) + ": the client's outputs in all 90 permutations with the fade off");
        }
    }

    // The edge fade: alpha = the client's alpha * pow(saturate((|N.V| - start) * span), exponent), N and V in view space.
    void Fade()
    {
        const Container mine = Ours("WxlModelEdgeFade_T1");
        if (mine.programs.size() != 90)
            return;
        // Permutation 0: no blending, no light, no shadow; the palette's first matrix is the identity.
        bool ok = true;
        for (uint32_t trial = 0; trial < 20; ++trial) {
            Machine off(mine.programs[0].code), on(mine.programs[0].code);
            for (Machine* m : {&off, &on}) {
                Feed(*m, Random{trial + 1});
                Constants(*m, Random{trial + 500});
                m->c[31] = {1, 0, 0, 0}, m->c[32] = {0, 1, 0, 0}, m->c[33] = {0, 0, 1, 0};
            }
            const Vec p = off.v[off.Input(kPosition, 0)], n = off.v[off.Input(kNormal, 0)];
            off.c[240] = {0.2f, 2.0f, 1.3f, 0.0f};
            on.c[240] = {0.2f, 2.0f, 1.3f, 1.0f};
            off.Run(), on.Run();
            const int color = on.Output(kColor, 0);
            const float length = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
            const float x = std::fabs((n[0] * p[0] + n[1] * p[1] + n[2] * p[2]) / length);
            const float t = std::fmin(std::fmax((x - 0.2f) * 2.0f, 0.0f), 1.0f);
            const float expected = off.o[color][3] * std::pow(t, 1.3f);
            ok = ok && Near(on.o[color][3], expected) && Near(on.o[color][0], off.o[color][0]);
        }
        Check(ok, "the edge fade scales the alpha by pow(saturate((|N.V| - start) * span), exponent), the colour alone");
    }
}

#include "ModelProgramsCombiners.inl"
#include "ModelProgramsParticles.inl"
#include "ModelProgramsBuild.inl"
#include "ModelProgramsEffects.inl"

int main(int argc, char** argv)
{
    const std::string stock = argc > 1 ? argv[1] : "";
    Table();
    Code();
    Cache();
    if (!wxl::d3d9::CompilerAvailable()) {
        std::printf("no shader compiler (d3dcompiler_47.dll): the compiled programs are skipped\n%d checks, %d failures\n", g_checks,
                    g_failures);
        return g_failures ? 1 : 77;
    }
    if (Compiled()) {
        Families(stock);
        Fade();
        Combiners(stock);
        Particles(stock);
        AddedLayer(stock);
        ViewPositions(stock);
        Depth();
        FirstSetTwice(stock);
        AddAlpha(stock);
        OpaqueAlpha(stock);
        ProjectedMasks(stock);
    }
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : (stock.empty() ? 77 : 0);
}
