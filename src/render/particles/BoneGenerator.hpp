// SPDX-License-Identifier: GPL-3.0-or-later
// The bone generator's arithmetic (native/BoneParticleEmitter.cpp): where a particle of a bone emitter (a newer
// record's emitter kind 4) is born, device-free and client-free.
//
// What retail is known to do (wowdev.wiki M2, "M2ParticleOld" and "Particle Flags"): kind 4 is the Bone emitter, and
// the record's flag 0x1000000 picks its generator, CBoneGeneratorBone when set, CBoneGeneratorJoint when clear. How
// either picks its point is not documented. The approximation kept here: the bones are those of the model the
// emitter's model is attached to (the spell effects that carry such emitters, the "_bone_state" models, are attached
// to a creature and have no skeleton of their own to speak of: leishen_lightning_bone_state's three bones share one
// pivot), or the model's own when it is attached to none; each particle takes one bone at random, uniformly; the
// joint generator puts it at the bone's pivot, the bone generator at a point drawn uniformly along the segment from
// the bone's pivot to its parent's (a root bone's pivot alone). The record's width and length still spread it around
// that point and its speed, latitude and longitude still give its velocity, as a plane emitter's do.
//
// Matrices are the client's row-vector ones (C44Matrix: rows a, b and c the linear part, d the translation): a point
// is v * M. A model's bone matrices are in view space; the emitter's own matrix is a quarter turn about z, times the
// record's position in its bone, times that bone's matrix (CM2Model_AnimateParticleST), the view's inverse and the
// frame of reference coming after it, so a point taken back through the first three is the same in every space.

#pragma once

#include "client/Types.hpp"

#include <cmath>
#include <cstdint>

namespace wxl_modern_m2::render::particles::bones
{
    /// M2Particle::m_flags: the bone generator (a point along each bone) instead of the joint one (each bone's pivot).
    inline constexpr uint32_t kAlongBones = 0x1000000;
    /// M2CompBone::m_parentIndex of a root bone.
    inline constexpr uint16_t kNoParent = 0xFFFF;
    /// Below this, a bone matrix's determinant leaves it with no inverse (a bone scaled to nothing).
    inline constexpr float kMinDeterminant = 1e-12f;

    /// A skeleton read as it lies in a model: each bone's matrix and record, `count` of each.
    struct Skeleton
    {
        const client::C44Matrix* matrices = nullptr;
        const client::M2CompBone* bones = nullptr;
        uint32_t count = 0;
    };

    /// The point v * m.
    inline client::C3Vector Apply(const client::C44Matrix& m, const client::C3Vector& v)
    {
        return {v.x * m.a0 + v.y * m.b0 + v.z * m.c0 + m.d0, v.x * m.a1 + v.y * m.b1 + v.z * m.c1 + m.d1,
                v.x * m.a2 + v.y * m.b2 + v.z * m.c2 + m.d2};
    }

    /// The direction v * m (the linear part alone).
    inline client::C3Vector Turn(const client::C44Matrix& m, const client::C3Vector& v)
    {
        return {v.x * m.a0 + v.y * m.b0 + v.z * m.c0, v.x * m.a1 + v.y * m.b1 + v.z * m.c1, v.x * m.a2 + v.y * m.b2 + v.z * m.c2};
    }

    /// The inverse of an affine matrix (its fourth column taken as 0, 0, 0, 1); false when it has none.
    inline bool Invert(const client::C44Matrix& m, client::C44Matrix& out)
    {
        const float c00 = m.b1 * m.c2 - m.b2 * m.c1, c01 = m.a2 * m.c1 - m.a1 * m.c2, c02 = m.a1 * m.b2 - m.a2 * m.b1;
        const float c10 = m.b2 * m.c0 - m.b0 * m.c2, c11 = m.a0 * m.c2 - m.a2 * m.c0, c12 = m.a2 * m.b0 - m.a0 * m.b2;
        const float c20 = m.b0 * m.c1 - m.b1 * m.c0, c21 = m.a1 * m.c0 - m.a0 * m.c1, c22 = m.a0 * m.b1 - m.a1 * m.b0;
        const float det = m.a0 * c00 + m.a1 * c10 + m.a2 * c20;
        if (!std::isfinite(det) || std::fabs(det) < kMinDeterminant)
            return false;
        const float k = 1.0f / det;
        out = {};
        out.a0 = c00 * k, out.a1 = c01 * k, out.a2 = c02 * k;
        out.b0 = c10 * k, out.b1 = c11 * k, out.b2 = c12 * k;
        out.c0 = c20 * k, out.c1 = c21 * k, out.c2 = c22 * k;
        const client::C3Vector d = Turn(out, {m.d0, m.d1, m.d2});
        out.d0 = -d.x, out.d1 = -d.y, out.d2 = -d.z;
        out.d3 = 1.0f;
        return true;
    }

    /// Bone i's pivot where its matrix puts it.
    inline client::C3Vector JointOf(const Skeleton& s, uint32_t i) { return Apply(s.matrices[i], s.bones[i].m_pivot); }

    /// The point of bone i a particle is born at: its pivot (joint generator), or the point `t` (0 to 1) of the way
    /// from its pivot to its parent's (bone generator; a root bone, or one whose parent lies outside the skeleton,
    /// gives its pivot).
    inline client::C3Vector PointOf(const Skeleton& s, uint32_t i, bool alongBones, float t)
    {
        const client::C3Vector joint = JointOf(s, i);
        const uint16_t parent = s.bones[i].m_parentIndex;
        if (!alongBones || parent == kNoParent || parent >= s.count || parent == i)
            return joint;
        const client::C3Vector up = JointOf(s, parent);
        return {joint.x + (up.x - joint.x) * t, joint.y + (up.y - joint.y) * t, joint.z + (up.z - joint.z) * t};
    }

    /// A bone drawn from a random number: uniform over the skeleton's.
    constexpr uint32_t Pick(uint32_t random, uint32_t count) { return count ? random % count : 0; }

    /// A random number made a fraction in [0, 1): its top 24 bits.
    constexpr float Unit(uint32_t random) { return static_cast<float>(random >> 8) * (1.0f / 16777216.0f); }

    /// A view-space point in the emitter's own frame (before its quarter turn, record position and bone): taken back
    /// through the emitter bone's matrix, less the record's position, then turned a quarter back about z. False when
    /// the bone's matrix has no inverse.
    inline bool InEmitter(const client::C44Matrix& emitterBone, const client::C3Vector& position, const client::C3Vector& view,
                          client::C3Vector& out)
    {
        client::C44Matrix inverse;
        if (!Invert(emitterBone, inverse))
            return false;
        const client::C3Vector u = Apply(inverse, view);
        const client::C3Vector p{u.x - position.x, u.y - position.y, u.z - position.z};
        out = {p.y, -p.x, p.z}; // the quarter turn (x, y) -> (-y, x) undone
        return true;
    }
}
