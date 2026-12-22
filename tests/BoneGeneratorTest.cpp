// SPDX-License-Identifier: GPL-3.0-or-later
// The bone generator without the client (render/particles/BoneGenerator.hpp): an affine inverse that undoes its matrix
// and refuses a flat one, a joint at its bone's pivot, a point along a bone from its pivot to its parent's (a root's at
// its pivot), bones drawn over the whole skeleton, and a bone's point taken into an emitter's frame that the emitter's
// own matrix (quarter turn, record position, bone) puts back where it was.

#include "Check.hpp"
#include "render/particles/BoneGenerator.hpp"

#include <cmath>
#include <cstdio>

namespace
{
    namespace bones = wxl_modern_m2::render::particles::bones;
    using wxl_modern_m2::client::C3Vector;
    using wxl_modern_m2::client::C44Matrix;
    using wxl_modern_m2::client::M2CompBone;

    C44Matrix Identity()
    {
        C44Matrix m{};
        m.a0 = m.b1 = m.c2 = m.d3 = 1.0f;
        return m;
    }

    /// A turn of `angle` about z, scaled by `scale`, then moved by `at`.
    C44Matrix Placed(float angle, float scale, C3Vector at)
    {
        C44Matrix m = Identity();
        m.a0 = std::cos(angle) * scale, m.a1 = std::sin(angle) * scale;
        m.b0 = -std::sin(angle) * scale, m.b1 = std::cos(angle) * scale;
        m.c2 = scale;
        m.d0 = at.x, m.d1 = at.y, m.d2 = at.z;
        return m;
    }

    /// a * b, row vectors (a first).
    C44Matrix Times(const C44Matrix& a, const C44Matrix& b)
    {
        const float* x = &a.a0;
        const float* y = &b.a0;
        C44Matrix out{};
        float* o = &out.a0;
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 4; ++c)
                for (int k = 0; k < 4; ++k)
                    o[r * 4 + c] += x[r * 4 + k] * y[k * 4 + c];
        return out;
    }

    bool Near(const C3Vector& a, const C3Vector& b, float eps = 1e-4f)
    {
        return std::fabs(a.x - b.x) < eps && std::fabs(a.y - b.y) < eps && std::fabs(a.z - b.z) < eps;
    }
}

int main()
{
    // The inverse undoes its matrix; a flat matrix and a NaN have none.
    {
        C44Matrix m = Placed(0.7f, 2.5f, {3.0f, -4.0f, 5.0f});
        m.b2 = 0.25f; // a shear too
        C44Matrix inverse;
        CHECK(bones::Invert(m, inverse));
        const C3Vector p{1.5f, -2.0f, 0.75f};
        CHECK(Near(bones::Apply(inverse, bones::Apply(m, p)), p));
        C44Matrix flat = m;
        flat.c0 = flat.c1 = flat.c2 = 0.0f;
        CHECK(!bones::Invert(flat, inverse));
        C44Matrix nan = m;
        nan.a0 = std::nanf("");
        CHECK(!bones::Invert(nan, inverse));
    }

    // A skeleton of three bones: a root, its child, and a bone whose parent lies past the skeleton.
    M2CompBone records[3] = {};
    records[0].m_parentIndex = bones::kNoParent, records[0].m_pivot = {0.0f, 0.0f, 1.0f};
    records[1].m_parentIndex = 0, records[1].m_pivot = {0.0f, 0.0f, 2.0f};
    records[2].m_parentIndex = 7, records[2].m_pivot = {1.0f, 0.0f, 0.0f};
    C44Matrix matrices[3] = {Identity(), Placed(0.0f, 1.0f, {10.0f, 0.0f, 0.0f}), Identity()};
    const bones::Skeleton skeleton{matrices, records, 3};

    // Joints at their pivots, where their matrices put them.
    CHECK(Near(bones::JointOf(skeleton, 0), {0.0f, 0.0f, 1.0f}));
    CHECK(Near(bones::JointOf(skeleton, 1), {10.0f, 0.0f, 2.0f}));
    CHECK(Near(bones::PointOf(skeleton, 1, false, 0.5f), {10.0f, 0.0f, 2.0f}));
    // Along a bone: from its pivot (t 0) to its parent's (t 1); a root, or a parent past the skeleton, at its pivot.
    CHECK(Near(bones::PointOf(skeleton, 1, true, 0.0f), {10.0f, 0.0f, 2.0f}));
    CHECK(Near(bones::PointOf(skeleton, 1, true, 0.5f), {5.0f, 0.0f, 1.5f}));
    CHECK(Near(bones::PointOf(skeleton, 1, true, 1.0f), {0.0f, 0.0f, 1.0f}));
    CHECK(Near(bones::PointOf(skeleton, 0, true, 0.5f), {0.0f, 0.0f, 1.0f}));
    CHECK(Near(bones::PointOf(skeleton, 2, true, 0.5f), {1.0f, 0.0f, 0.0f}));

    // Every bone drawn, none past the skeleton; fractions in [0, 1).
    {
        bool seen[3] = {};
        for (uint32_t r = 0; r < 64; ++r)
        {
            const uint32_t b = bones::Pick(r * 2654435761u, 3);
            CHECK(b < 3);
            if (b < 3)
                seen[b] = true;
        }
        CHECK(seen[0] && seen[1] && seen[2]);
        CHECK(bones::Pick(12345u, 0) == 0);
        CHECK(bones::Unit(0) == 0.0f);
        CHECK(bones::Unit(0xFFFFFFFFu) < 1.0f && bones::Unit(0xFFFFFFFFu) > 0.999f);
    }

    // A point taken into the emitter's frame comes back through the emitter's matrix: a quarter turn about z, times the
    // record's position, times its bone's matrix.
    {
        const C44Matrix bone = Placed(1.1f, 1.75f, {-2.0f, 6.0f, 0.5f});
        const C3Vector position{0.25f, -0.5f, 0.995f};
        C44Matrix quarter{};
        quarter.a1 = 1.0f, quarter.b0 = -1.0f, quarter.c2 = 1.0f, quarter.d3 = 1.0f;
        C44Matrix moved = Identity();
        moved.d0 = position.x, moved.d1 = position.y, moved.d2 = position.z;
        const C44Matrix emitter = Times(Times(quarter, moved), bone);
        const C3Vector view = bones::JointOf(skeleton, 1);
        C3Vector local;
        CHECK(bones::InEmitter(bone, position, view, local));
        CHECK(Near(bones::Apply(emitter, local), view));
        // A further matrix (the inverse view, a frame of reference) after the emitter's keeps the point on the bone.
        const C44Matrix world = Placed(-0.4f, 1.0f, {100.0f, 200.0f, 30.0f});
        CHECK(Near(bones::Apply(Times(emitter, world), local), bones::Apply(world, view), 1e-3f));
        // An emitter bone scaled to nothing: no frame.
        CHECK(!bones::InEmitter(Placed(0.0f, 0.0f, {}), position, view, local));
    }

    if (g_failures)
        return 1;
    std::printf("bone generator: ok\n");
    return 0;
}
