// SPDX-License-Identifier: GPL-3.0-or-later
// The model pixel programs (ps_3_0): the client's own combiners (Shaders\Pixel\ps_3_0\Combiners_*.bls), each with the
// cross-fade between a model's levels of detail. Bound in place of the client's program while a model fades from one
// level to another (src/lod/Effects.cpp), they draw what the client's draws, but for the pixels the fade gives the
// other level.
//
// Compiled once a permutation, with these defines:
//   COMBINER   the client's combiner (the table below)
//   TWO        1 when it reads a second texture (TEXCOORD1, sampler 1)
//   THREE      1 when it reads a third texture (sampler 2, at the first texture's coordinates): a newer model's effect
//              3 (OPAQUE_MOD2XNA_ALPHA_ADD) or a projected decal's mask (PROJ_MASK_*), not one of the client's combiners
//   FADE       1 for the programs drawn during a fade (they test the fade row), 0 for the tests' copies of the client's
//   MODE (0-3), PCF, ALPHATEST: the pixel permutation, as the client's: its shadow value + 4 PCF + 8 alpha test
//   DEPTH      1 for the depth fade's programs (src/render/DepthFade.cpp, built with FADE 1 too: a row of zeros keeps
//              every pixel of a batch outside a level cross-fade): the pixel faded where it nears what the
//              world's depth holds behind it, retail's soft edge (below)
//   VIEW_AT    the texture coordinate set the vertex program writes the view position to (DEPTH): 1 after one set of
//              coordinates, 2 after two (the client's vertex programs of shadow 1 and 2 write it after their coordinates)
//
// Rows (the client's): c2 the fog colour and the alpha reference, c3 the shadow's far plane, c4 its normal fade, c5-c12
// the shadow taps' offsets. Samplers: s0, s1 the batch's textures, s2 the third (THREE), s3 a projected decal's second
// texture (PROJ_MASK_*), s4-s7 the shadow maps. Every form below but retail's and the decals' masks is the client's
// program read from its bytecode (fxc /dumpbin of permutation 0; the shadow
// and alpha-test permutations add the same code to each): `t0`, `t1` the textures, `v` the vertex colour (its colour
// the light, times the shadow).
//
// OPAQUE_MOD2XNA_ALPHA_ADD is retail's (12.1.7 pixel\combiners_uber_3_3.bls, case 15 of its switch on cb1[0].x): the
// diffuse lerp(t0 * t1 * 2, t0, t0.a) as Opaque_Mod2xNA_Alpha, lit, then t2.rgb * t2.a * cb0[7].z added after the light
// (an emissive layer: the shadow and the light leave it). cb0[7].z is the third texture's weight (the
// uTexSampleAlpha.z of retail's layout); 1 here (chosen: the goblin raid weapons have one static weight of 1.0, and
// their batches name weights past it). Its third coordinates (retail's VS_Diffuse_T1_Env_T1: the first set) are the first texture's here,
// through the first texture's matrix (the client's programs have two).
//
// MOD_ADDALPHA is retail's Combiners_Mod_AddAlpha (12.1.7 pixel\combiners_uber_2_2.bls, case 16 of its switch on
// cb1[0].x: colour t0.rgb + t1.rgb * t1.a, then lit; alpha t0.a alone), which the client lacks: a newer model's effects
// 4 and 6 drew with the client's Mod_Add, whose alpha adds t1.a (case 8 in retail too), so a batch of alpha blend whose
// second texture is opaque drew whole and opaque.
//
// OPAQUE_ALPHA is retail's Combiners_Opaque_Alpha (12.1.7 pixel\combiners_uber_2_2.bls, case 29 of its switch on cb1[0].x:
// colour lerp(t0.rgb, t1.rgb, t1.a), then lit; alpha 1 in its alpha switch, the vertex alpha alone here as the client's
// other opaque combiners), which the client lacks: a newer model's effect 23 (with VS_Diffuse_T1_T1) drew with the
// client's fallback Mod_Mod on Diffuse_T1_T2, its second texture read at a second coordinate set the files leave at
// zero (knife_1h_stratholme_d_03.m2, all black). The 3.3.5 file of that knife draws the same two textures
// as two batches on the first set, the first opaque, the second alpha-blended over it: that lerp.
//
// PROJ_MASK_MOD, PROJ_MASK_MOD_BLENDADD and PROJ_MASK_ADD are a newer model's projected decal of three textures
// (src/render/DecalMasks.cpp), drawn by the client's projected-texture pass with its vertex programs (Diffuse_Proj_Proj,
// Color_Proj_Proj: the first coordinates straight down onto the decal's region, the second its height). The client's
// Combiners_Mod_Mod (Projected_ModMod) and Combiners_Mod_Add (Projected_ModAdd, under the Mod blend) read the first
// texture and, at s1 on the second coordinates, the client's depth gradient; these read besides the decal's second
// texture (s3) and its mask (s2, its alpha the shape) at the first coordinates, the mask clamped: colour t0 * t3 under
// the vertex colour and the gradient as the client's, alpha t0.a * t3.a likewise, then the alpha times the mask. Under
// blend 7 (One, InvSrcAlpha: the colour added whole) the colour times the mask too (BLENDADD); under the Mod blend the
// colour goes to white, the blend's neutral, where the mask is 0. Not confirmed against retail's own program
// (pixel\proj_*, not read).
#ifndef THREE
#define THREE 0
#endif
#ifndef DEPTH
#define DEPTH 0
#endif
#ifndef VIEW_AT
#define VIEW_AT (TWO + 1)
#endif

// The depth fade (DEPTH) is retail's: 256 of the 1 536 permutations of 12.1.7 pixel\combiners_uber_2_2, combiners_mod,
// combiners_opaque and combiners_mod_depth (combiners_mod permutation 1008, lines 325-333 of its disassembly) read the
// scene's linear depth (t10) at the pixel and scale the alpha by
//     cb0[6].x * pow(saturate((scene depth - the pixel's view depth) * cb0[25].x), cb0[25].y)
// (and the colour too for retail's additive blend, line 402). Here the scene's depth is wxl.scene's INTZ (raw depth-buffer
// values, made linear by the row below), the pixel's view depth the vertex program's view position (its shadow
// permutations write it: src/render/DepthFade.cpp gives the twin those), cb0[25] the DepthFade row; cb0[6].x is 1
// (its meaning is not confirmed). The colour goes to the blend's neutral value where the blend ignores the alpha.

#define OPAQUE 0
#define MOD 1
#define DECAL 2
#define ADD 3
#define MOD2X 4
#define FADE_COMBINER 5
#define MOD_ADD 6
#define MOD_ADDNA 7
#define MOD_MOD 8
#define MOD_MOD2X 9
#define MOD_MOD2XNA 10
#define MOD_OPAQUE 11
#define MOD2X_ADD 12
#define MOD2X_MOD2X 13
#define MOD2X_OPAQUE 14
#define OPAQUE_ADD 15
#define OPAQUE_ADDALPHA 16
#define OPAQUE_ADDALPHA_ALPHA 17
#define OPAQUE_ADDNA 18
#define OPAQUE_MOD 19
#define OPAQUE_MOD2X 20
#define OPAQUE_MOD2XNA 21
#define OPAQUE_MOD2XNA_ALPHA 22
#define OPAQUE_OPAQUE 23
#define ADD_ADD 24
#define ADD_MOD 25
#define ADD_MOD2X 26
#define ADD_OPAQUE 27
#define OPAQUE_MOD2XNA_ALPHA_ADD 28
#define MOD_ADDALPHA 29
#define OPAQUE_ALPHA 30
#define PROJ_MASK_MOD 31
#define PROJ_MASK_MOD_BLENDADD 32
#define PROJ_MASK_ADD 33

float4 FogColor : register(c2);
float4 FarPlane : register(c3);
float4 NormalFade : register(c4);
float4 Tap[8] : register(c5);
#if FADE
// The cross-fade between a model's levels (src/lod/Fade.hpp, wxl-modern-wmo's rule): a pixel is kept when
// x * threshold + y >= 0, the row's slope and offset made on the CPU for the draw's role (lod::fade::RowOf), and
// z * threshold + w >= 0 (0 and 0 but for a model fading by its alpha too, src/lod/FadeAlpha.hpp: the leaving level's
// upper bound). Not a row the client writes for models (its combiners define c13 and c14 at most).
float4 Fade : register(c15);
#endif
#if DEPTH
// The scene's depth: x / (raw - y) yards along the view axis (wxl.scene's projection: projA (zMax - zMin) and zMin +
// projB (zMax - zMin)); z, w one over the depth texture's width and height (src/render/Programs.hpp, kDepthRowRegister).
float4 DepthRow : register(c16);
// The fade: x one over the distance it spans (retail's cb0[25].x), y its exponent (cb0[25].y), z how much of it goes to
// the alpha, w how much to the colour (src/render/DepthFade.hpp, KindOf).
float4 DepthFade : register(c17);
// The colour the faded pixel goes toward (the blend's neutral value: black for an added colour, white for a modulation,
// grey for a doubled one).
float4 DepthNeutral : register(c18);
#endif

sampler2D Texture0 : register(s0);
#if TWO
sampler2D Texture1 : register(s1);
#endif
#if THREE
sampler2D Texture2 : register(s2);
#endif
#if COMBINER >= PROJ_MASK_MOD
sampler2D Texture3 : register(s3);
#endif
#if MODE
sampler2D Shadow0 : register(s4);
#endif
#if MODE >= 2
sampler2D Shadow1 : register(s5);
sampler2D Shadow2 : register(s6);
sampler2D Shadow3 : register(s7);
#endif
#if DEPTH
// wxl.scene's INTZ, point-sampled (wxl/d3d9/SceneDepth.hpp, kSceneDepthSampler).
sampler2D SceneDepth : register(s13);
#endif

// The client's model vertex programs pass the coordinates, then the view position, the view normal and the shadow
// coordinates, as its map object programs do (wxl-modern-wmo's MapObjPixel.hlsl reads them at the same registers).
struct Input
{
    float4 diffuse : COLOR0;
    float4 t0 : TEXCOORD0;
#if TWO
    float4 t1 : TEXCOORD1;
#endif
#if MODE
#if !TWO
    float4 view : TEXCOORD1;
    float4 normal : TEXCOORD2;
    float4 shadow0 : TEXCOORD3;
#if MODE >= 2
    float4 shadow1 : TEXCOORD4;
    float4 shadow2 : TEXCOORD5;
#endif
#else
    float4 view : TEXCOORD2;
    float4 normal : TEXCOORD3;
    float4 shadow0 : TEXCOORD4;
#if MODE >= 2
    float4 shadow1 : TEXCOORD5;
    float4 shadow2 : TEXCOORD6;
#endif
#endif
#elif DEPTH
    // No shadow: the view position alone, where the vertex program writes it.
#if VIEW_AT == 1
    float4 depthView : TEXCOORD1;
#else
    float4 depthView : TEXCOORD2;
#endif
#endif
    float fog : FOG;
};

#if DEPTH
/// The pixel's view depth (yards along the view axis): the view position the vertex program writes, at the register its
/// coordinate sets leave (with shadows on, where the shadow inputs above already read it).
float ViewDepth(Input i)
{
#if !MODE
    return i.depthView.z;
#elif VIEW_AT == TWO + 1
    return i.view.z;
#else
    return i.normal.z;   // one texture read, two coordinate sets written: the view position at TEXCOORD2
#endif
}

/// The share of the pixel kept by the depth fade: 1 where the world behind is far, 0 where it is at the pixel.
float DepthKeep(Input i, float2 pixel)
{
    float raw = tex2Dlod(SceneDepth, float4((pixel + 0.25) * DepthRow.zw, 0, 0)).x;
    float scene = DepthRow.x / (raw - DepthRow.y);
    return pow(saturate((scene - ViewDepth(i)) * DepthFade.x), DepthFade.y);
}
#endif

// --- shadows: the client's taps, cascades and fades, as its combiners read them (the code of wxl-modern-wmo's
// MapObjPixel.hlsl, whose map object programs carry the same) ---

#if MODE
/// One tap: lit (1) or not (0) against depth z; with PCF the hardware compares (the program compile step makes this
/// projected read the client's explicit level-0 read of (u, v, z, 0)).
float ShadowTap(sampler2D s, float2 uv, float z)
{
#if PCF
    return tex2Dproj(s, float4(uv, z, 0)).x;
#else
    return tex2Dlod(s, float4(uv, 0, 0)).x - z >= 0 ? 1.0 : 0.0;
#endif
}

float Taps5(sampler2D s, float2 at, float z)
{
    float2 uv = at * 0.5 + 0.5;
    return ShadowTap(s, uv, z) + ShadowTap(s, uv + Tap[0].xy, z) + ShadowTap(s, uv + Tap[2].xy, z) +
           ShadowTap(s, uv + Tap[4].xy, z) + ShadowTap(s, uv + Tap[6].xy, z);
}

float Taps9(sampler2D s, float2 at, float z)
{
    float2 uv = at * 0.5 + 0.5;
    return ShadowTap(s, uv, z) + ShadowTap(s, uv + Tap[0].xy, z) + ShadowTap(s, uv + Tap[1].xy, z) +
           ShadowTap(s, uv + Tap[2].xy, z) + ShadowTap(s, uv + Tap[3].xy, z) + ShadowTap(s, uv + Tap[4].xy, z) +
           ShadowTap(s, uv + Tap[5].xy, z) + ShadowTap(s, uv + Tap[6].xy, z) + ShadowTap(s, uv + Tap[7].xy, z);
}

/// The near map: faded out at its edge, fewer taps far from the eye (the third mode: five taps, no fade).
float Near(Input i)
{
    float fade = saturate(max(abs(i.shadow0.x), abs(i.shadow0.y)) * -3.44827580e+00 + 3.41379309e+00);
#if MODE == 3
    if (fade > 0.0)
        return Taps5(Shadow0, i.shadow0.xy, i.shadow0.z) * 0.2;
    return 1.0;
#else
    if (fade > 0.01) {
        if (10.0 < i.view.z)
            return min(fade * (Taps5(Shadow0, i.shadow0.xy, i.shadow0.z) * 0.2 - 1.0) + 1.0, 1.0);
        return min(fade * (Taps9(Shadow0, i.shadow0.xy, i.shadow0.z) * 1.11111112e-01 - 1.0) + 1.0, 1.0);
    }
    return 1.0;
#endif
}

#if MODE >= 2
/// The farther cascades: the first whose map holds the point, the last faded out at its edge.
float Far(Input i)
{
    if (max(abs(i.shadow1.x), abs(i.shadow1.y)) < 1.0)
        return Taps5(Shadow1, i.shadow1.xy, i.shadow1.z) * 0.2;
    if (max(abs(i.shadow2.x), abs(i.shadow2.y)) < 1.0)
        return Taps5(Shadow2, i.shadow2.xy, i.shadow2.z) * 0.2;
    float2 at = float2(i.shadow0.w, i.shadow1.w);
    float fade = saturate(max(abs(at.x), abs(at.y)) * -1.11111107e+01 + 1.10000000e+01);
    return fade * (Taps5(Shadow3, at, i.shadow2.w) * 0.2 - 1.0) + 1.0;
}
#endif

/// The light the shadow leaves (0.7 in full shadow, 1 lit), faded out far away and on faces along the light.
float ShadowLight(Input i)
{
    float s = lerp(Near(i), 1.0, saturate(dot(i.view.xyz, FarPlane.xyz) + FarPlane.w));
#if MODE >= 2
    s = min(Far(i), s);
#endif
    float edge = 1.2 - abs(dot(NormalFade.xyz, i.normal.xyz));
    edge = saturate(edge * edge * (edge * edge));
    return lerp(s, 1.0, edge) * 0.3 + 0.7;
}
#endif

#if FADE
/// The 4x4 Bayer threshold of a pixel, in (0, 1): lod::fade::Bayer's table from the low two bits of each coordinate
/// (the same for the window's integer positions and for their centres, + 0.5, whichever the device gives).
float BayerThreshold(float2 pixel)
{
    float2 b0 = step(0.5, frac(pixel * 0.5));
    float2 b1 = step(0.5, frac(pixel * 0.25));
    float rank = abs(b0.x - b0.y) * 8.0 + b0.y * 4.0 + abs(b1.x - b1.y) * 2.0 + b1.y;
    return (rank + 0.5) / 16.0;
}
#endif

float4 main(Input i
#if FADE || DEPTH
            , float2 vpos : VPOS
#endif
            ) : COLOR0
{
#if FADE
    // Screen-door cross-fade: the entering level keeps the pixels whose threshold is below the mix, the leaving level
    // the rest (lod::fade::Keep), as one test.
    float threshold = BayerThreshold(vpos);
    clip(Fade.x * threshold + Fade.y);
    clip(Fade.z * threshold + Fade.w);
#endif
    float4 t0 = tex2D(Texture0, i.t0.xy);
#if TWO
    float4 t1 = tex2D(Texture1, i.t1.xy);
#endif
#if COMBINER >= PROJ_MASK_MOD
    // A projected decal: its mask clamped to the region, its second texture, both at the first coordinates.
    float4 t2 = tex2D(Texture2, saturate(i.t0.xy));
    float4 t3 = tex2D(Texture3, i.t0.xy);
#elif THREE
    float4 t2 = tex2D(Texture2, i.t0.xy);
#endif
    float3 v = i.diffuse.rgb;
#if MODE
    v *= ShadowLight(i);
#endif
    float a = i.diffuse.a;
    float4 c;

#if COMBINER == OPAQUE
    c = float4(t0.rgb * v, a);
#elif COMBINER == MOD
    c = float4(t0.rgb * v, t0.a * a);
#elif COMBINER == DECAL
    c = float4(lerp(t0.rgb, v, a), a);
#elif COMBINER == ADD
    c = float4(t0.rgb + v, t0.a + a);
#elif COMBINER == MOD2X
    c = float4(t0.rgb * 2.0 * v, 2.0 * a * t0.a);
#elif COMBINER == FADE_COMBINER
    c = float4(lerp(v, t0.rgb, a), a);
#elif COMBINER == MOD_ADD
    c = float4(v * t0.rgb + t1.rgb, a * t0.a + t1.a);
#elif COMBINER == MOD_ADDNA
    c = float4(t0.rgb * v + t1.rgb, t0.a * a);
#elif COMBINER == MOD_MOD
    c = float4(t0.rgb * t1.rgb * v, t0.a * a * t1.a);
#elif COMBINER == MOD_MOD2X
    c = float4(t0.rgb * t1.rgb * 2.0 * v, 2.0 * (t0.a * a) * t1.a);
#elif COMBINER == MOD_MOD2XNA
    c = float4(t0.rgb * t1.rgb * 2.0 * v, t0.a * a);
#elif COMBINER == MOD_OPAQUE
    c = float4(t0.rgb * t1.rgb * v, t0.a * a);
#elif COMBINER == MOD2X_ADD
    c = float4(t0.rgb * 2.0 * v + t1.rgb, 2.0 * a * t0.a + t1.a);
#elif COMBINER == MOD2X_MOD2X
    c = float4(t0.rgb * t1.rgb * v * 4.0, t0.a * a * t1.a * 4.0);
#elif COMBINER == MOD2X_OPAQUE
    c = float4(t0.rgb * t1.rgb * 2.0 * v, 2.0 * a * t0.a);
#elif COMBINER == OPAQUE_ADD
    c = float4(t0.rgb * v + t1.rgb, t1.a + a);
#elif COMBINER == OPAQUE_ADDALPHA
    c = float4(t0.rgb * v + t1.rgb * t1.a, a);
#elif COMBINER == OPAQUE_ADDALPHA_ALPHA
    c = float4(lerp(t1.rgb * t1.a + t0.rgb, t0.rgb, t0.a) * v, a);
#elif COMBINER == OPAQUE_ADDNA
    c = float4(t0.rgb * v + t1.rgb, a);
#elif COMBINER == OPAQUE_MOD
    c = float4(t1.rgb * t0.rgb * v, t1.a * a);
#elif COMBINER == OPAQUE_MOD2X
    c = float4(t1.rgb * t0.rgb * 2.0 * v, 2.0 * a * t1.a);
#elif COMBINER == OPAQUE_MOD2XNA
    c = float4(t0.rgb * t1.rgb * 2.0 * v, a);
#elif COMBINER == OPAQUE_MOD2XNA_ALPHA
    float3 m = t0.rgb * t1.rgb * 2.0;
    c = float4(lerp(m, t0.rgb, t0.a) * v, a);
#elif COMBINER == OPAQUE_OPAQUE
    c = float4(t0.rgb * t1.rgb * v, a);
#elif COMBINER == ADD_ADD
    c = float4(t0.rgb + t1.rgb + v, t0.a + a + t1.a);
#elif COMBINER == ADD_MOD
    c = float4(t0.rgb * t1.rgb + t1.rgb * v, (t0.a + a) * t1.a);
#elif COMBINER == ADD_MOD2X
    c = float4(t0.rgb * t1.rgb * 2.0 + t1.rgb * 2.0 * v, 2.0 * (t0.a + a) * t1.a);
#elif COMBINER == ADD_OPAQUE
    c = float4(t0.rgb * t1.rgb + t1.rgb * v, t0.a + a);
#elif COMBINER == OPAQUE_MOD2XNA_ALPHA_ADD
    float3 m = t0.rgb * t1.rgb * 2.0;
    c = float4(lerp(m, t0.rgb, t0.a) * v + t2.rgb * t2.a, a);
#elif COMBINER == MOD_ADDALPHA
    c = float4((t0.rgb + t1.rgb * t1.a) * v, t0.a * a);
#elif COMBINER == OPAQUE_ALPHA
    c = float4(lerp(t0.rgb, t1.rgb, t1.a) * v, a);
#elif COMBINER == PROJ_MASK_MOD || COMBINER == PROJ_MASK_MOD_BLENDADD
    c = float4(t0.rgb * t3.rgb * t1.rgb * v, t0.a * t3.a * a * t1.a * t2.a);
#if COMBINER == PROJ_MASK_MOD_BLENDADD
    c.rgb *= t2.a;
#endif
#elif COMBINER == PROJ_MASK_ADD
    c = float4(v * t0.rgb * t3.rgb + t1.rgb, a * t0.a * t3.a + t1.a);
    c = float4(lerp(1.0, c.rgb, t2.a), c.a * t2.a);
#endif

#if ALPHATEST
    clip(c.a - FogColor.w);
#endif
    c.rgb = i.fog * (c.rgb - FogColor.rgb) + FogColor.rgb;
#if DEPTH
    // After the fog, as retail's (its fade multiplies the output's alpha last).
    float keep = DepthKeep(i, vpos);
    c.a *= lerp(1.0, keep, DepthFade.z);
    c.rgb = lerp(DepthNeutral.rgb, c.rgb, lerp(1.0, keep, DepthFade.w));
#endif
    return c;
}
