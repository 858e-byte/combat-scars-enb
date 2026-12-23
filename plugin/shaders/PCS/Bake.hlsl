// Procedural Combat Scars - paints the scars of one skin into three textures laid out as the skin's own (Scars.hlsli reads them)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Compiled once by tools\bake_shader.ps1 (Bake_vs.cso, Bake_ps.cso), never by Community Shaders: a change here asks no one to clear a cache.
//   0: the skin's colour multiplied by (half of it: up to 2), and how much of a wound is there (a tattoo has no ink in it)
//      a split ear's gap: 1, 0, 1
//   1: a colour laid over, multiplied by how much, and how much
//   2: the height's slope along u and v (signed square root, of 256), the gloss added (-0.6 to 0.3), the colour lost
//   3 (aside, shared): the height itself. 0.9.2: the slope is worked out from it by a second pass (slope, below), from each texel's own
//      neighbours: ddx_fine gave the same slope to two texels side by side, and the edges of a healed scar went in steps

#define FACEGEN
SamplerState SampColorSampler : register(s0);
#include "PCS/Field.hlsli"

cbuffer C : register(b0) { float4 gSize; };  // xy: moved by (clip), z: the texture's side, w: -

struct V { float3 p : P; float2 uv : T; float3 n : N; };
struct O { float4 sv : SV_Position; float3 p : P; float3 n : N; };
struct R { float4 tint : SV_Target0; float4 over : SV_Target1; float4 form : SV_Target2; float height : SV_Target3; float depth : SV_Depth; };

O vs(V i)
{
	O o;
	o.p = i.p;
	o.n = i.n;
	o.sv = float4(i.uv.x * 2.0 - 1.0 + gSize.x, 1.0 - i.uv.y * 2.0 + gSize.y, 0.5, 1.0);
	return o;
}

R Painted(O i)
{
	const float3 px = ddx_fine(i.p), py = ddy_fine(i.p);
	const float  h = PCS_Field(i.p, 0.5 * (length(px) + length(py)), normalize(i.n)) * PCSScars[0].w;
	const float2 slope = float2(ddx_fine(h), ddy_fine(h)) * gSize.z;
	R            o;
	// a: how much of a wound is here (a tattoo has no ink in it). On a beast's coat it is also what the game's alpha test opens (Scars.hlsli):
	// 0.9.39, there only the middle of a fresh cut
	o.tint = float4(saturate(PCS_Mul * max(PCS_Blue, float3(0.50, 0.32, 0.36)) * 0.5), saturate(PCSScars[0].y > 0.5 ? PCS_Open : PCS_Core));
	o.over = saturate(PCS_Over);
	o.form = float4(sign(slope) * sqrt(saturate(abs(slope) / 256.0)) * 0.5 + 0.5, (clamp(PCS_Gloss, -0.6, 0.30) + 0.6) / 0.9, saturate(PCS_Grey));
	o.height = h;
	// 0.9.12: how much of a wound is here: where two triangles share these texels (mirrored flanks), the one with more is kept
	o.depth = 1.0 - 0.999 * saturate(PCS_Core + PCS_Over.a + 2.0 * length(PCS_Mul - 1.0) + 2.0 * length(PCS_Blue - 1.0) + abs(h) + abs(PCS_Gloss));
	if (PCS_Gone)
		o.tint = float4(1, 0, 1, 1);
	return o;
}

R ps(O i) { return Painted(i); }

// 0.9.45: the four draws a little aside, which only fill the skin's edges. They wrote a depth nobody read, and for that the card worked out
// every texel again before the stencil threw it away: without it, what is painted is left at once. The same picture, up to five times faster
struct A { float4 tint : SV_Target0; float4 over : SV_Target1; float4 form : SV_Target2; float height : SV_Target3; };
[earlydepthstencil] A aside(O i)
{
	const R r = Painted(i);
	A       o;
	o.tint = r.tint;
	o.over = r.over;
	o.form = r.form;
	o.height = r.height;
	return o;
}

// the second pass: only the slope (the form's x and y), from the heights around each texel
Texture2D<float> gHeight : register(t0);

[earlydepthstencil] float4 slope(O i) : SV_Target0
{
	const int2   p = int2(i.sv.xy);
	const float2 d = float2(gHeight.Load(int3(p + int2(1, 0), 0)) - gHeight.Load(int3(p - int2(1, 0), 0)), gHeight.Load(int3(p + int2(0, 1), 0)) - gHeight.Load(int3(p - int2(0, 1), 0)));
	const float2 s = d * 0.5 * gSize.z;
	return float4(sign(s) * sqrt(saturate(abs(s) / 256.0)) * 0.5 + 0.5, 0, 0);
}
