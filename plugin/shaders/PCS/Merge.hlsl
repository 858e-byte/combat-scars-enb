// Procedural Combat Scars - ENB edition: the scars put into a copy of the skin's own textures (colour and normal), laid out as the
// skin's. The game, ENB or any shader then draws that copy as it draws a skin: no code of ours runs when the game draws.
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Compiled once by tools\bake_shader.ps1, never by the game. The mesh is drawn unfolded (its uv as the place), as the painting does;
// Scars.hlsli does the rest as in Community Shaders' Lighting.hlsl, its gradients along the texture instead of along the screen.
//   copy:    the whole texture first, as it is (what no triangle covers stays the skin's)
//   colour:  the skin's colour with the scars
//   normal:  the skin's normal with the scars' relief (MODELSPACENORMALS: told in the mesh's space, as 3BA, CBBE, HIMBO; else along the
//            texture, as UBE, its alpha the gloss)
//   specular (0.2.0): a model-space body's specular map (t2, its red the gloss): wet wounds shine, crusts are dull
//   DO_ALPHA_TEST (0.2.0): a fur shell's colour: the coat opens along the wound (its alpha), as Community Shaders' does
//   A tattoo (RaceMenu's overlay) is merged by colour with no form (t124 empty): its ink is taken out of the wound (Scars.hlsli)
// 0.2.0: the copy may be smaller than the skin's texture (another's skin: video memory): gMove.z is the mip of the skin's read then

#define FACEGEN
SamplerState      SampColorSampler : register(s0);
Texture2D<float4> TexColorSampler : register(t0);
Texture2D<float4> TexNormalSampler : register(t1);
Texture2D<float4> TexSpecularSampler : register(t2);
#include "PCS/Scars.hlsli"

cbuffer C : register(b0) { float4 gMove; };  // xy: moved by (clip), to paint a little past the edges of the skin; z: the mip of the skin's read

struct V { float3 p : P; float2 uv : T; float3 n : N; };
struct O { float4 sv : SV_Position; float3 p : P; float2 uv : T; float3 n : N; };
struct F { float4 sv : SV_Position; float2 uv : T; };

O vs(V i)
{
	O o;
	o.p = i.p;
	o.n = i.n;
	o.uv = i.uv;
	o.sv = float4(i.uv.x * 2.0 - 1.0 + gMove.x, 1.0 - i.uv.y * 2.0 + gMove.y, 0.5, 1.0);  // as the painting (Bake.hlsl)
	return o;
}

F full(uint id : SV_VertexID)
{
	F o;
	o.uv = float2((id << 1) & 2, id & 2);
	o.sv = float4(o.uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
	return o;
}

float4 copy(F i) : SV_Target { return TexColorSampler.SampleLevel(SampColorSampler, i.uv, gMove.z); }

float4 colour(O i) : SV_Target
{
	float4 base = TexColorSampler.SampleLevel(SampColorSampler, i.uv, gMove.z), nc = TexNormalSampler.SampleLevel(SampColorSampler, i.uv, gMove.z);
	PCS_Relief(i.p, i.uv, base, nc);
	float3 c = base.rgb;
	[branch] if (PCS_On) c = PCS_Colour(c);
	return float4(c, base.a);
}

float4 normal(O i) : SV_Target
{
	float4 base = TexColorSampler.SampleLevel(SampColorSampler, i.uv, gMove.z), nc = TexNormalSampler.SampleLevel(SampColorSampler, i.uv, gMove.z);
	PCS_Relief(i.p, i.uv, base, nc);
#ifndef MODELSPACENORMALS
	[branch] if (PCS_On) nc.a = saturate(nc.a + 0.5 * PCS_Gloss);  // Community Shaders adds it again to the gloss read there
#endif
	return nc;
}

float4 specular(O i) : SV_Target
{
	float4 base = TexColorSampler.SampleLevel(SampColorSampler, i.uv, gMove.z), nc = TexNormalSampler.SampleLevel(SampColorSampler, i.uv, gMove.z);
	float4 s = TexSpecularSampler.SampleLevel(SampColorSampler, i.uv, gMove.z);
	PCS_Relief(i.p, i.uv, base, nc);
	[branch] if (PCS_On) s.rgb = saturate(s.rgb + 0.5 * PCS_Gloss);  // as Community Shaders: glossiness + 0.5 x the scar's
	return s;
}
