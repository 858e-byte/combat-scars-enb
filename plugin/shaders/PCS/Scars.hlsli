// Procedural Combat Scars - the scars on the skin (Lighting.hlsl, colour pass)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The scars are painted beforehand, once, when they change (Bake.hlsl): here they are only read. Up to the 0.8.0 all of it was worked out
// at every pixel, every frame: 83 registers asked of the graphics card for each skin of the game, scarred or not, instead of 24, and
// minutes of compiling. The DLL binds the textures only for the draws of a skin that has scars: elsewhere the slots read 0.
// A tattoo (RaceMenu's overlays) gets the first one alone: the scar cuts through it.
// 0.9.2: like a tattoo, the wound is IN the skin: the skin's own grain (pores, freckles, its fine shades), read from its texture, goes on
// through the colours laid over it; and the painting is read sharper (it has half the texels of a body's 4K texture).

#ifndef PCS_SCARS_HLSLI
#define PCS_SCARS_HLSLI

Texture2D<float4> PCSTint : register(t122);
Texture2D<float4> PCSOver : register(t123);
Texture2D<float4> PCSForm : register(t124);

static bool   PCS_On = false;
static float4 PCS_Tint = 0.5, PCS_Over = 0;
static float  PCS_Gloss = 0, PCS_Grey = 0;
static float3 PCS_Grain = 1;   // the skin here against the skin around it

#	define PCS_SHARP 0.6        // the painting's gradients x this: about 0.7 of a mip sharper

// 0.9.22: the fine detail, worked out here at the screen's own sharpness (the painting has a texel for a few pixels up close): the
// grain of a crust, the cracks of a char, frost's crystals, acid's pits, the glints of a wet wound. What kind of wound it is, is read
// from the painting: its colour and its gloss
static float3 PCS_MicroMul = 1, PCS_MicroAdd = 0;
uint PCS_H(int2 a_p, uint a_s)
{
	uint k = (asuint(a_p.x) * 1597334677u) ^ (asuint(a_p.y) * 3812015801u) ^ (a_s * 2654435769u);
	k ^= k >> 15;
	k *= 0x2c1b3c6du;
	k ^= k >> 12;
	k *= 0x297a2d39u;
	k ^= k >> 15;
	return k;
}
float PCS_Hf(int2 a_p, uint a_s) { return (PCS_H(a_p, a_s) & 0xFFFFFF) / 16777215.0; }
// value noise from -1 to 1, and its gradient
float3 PCS_Noise(float2 q, uint a_s)
{
	const int2   i = (int2)floor(q);
	const float2 f = q - i, u = f * f * (3.0 - 2.0 * f), du = 6.0 * f * (1.0 - f);
	const float  a = PCS_Hf(i, a_s), b = PCS_Hf(i + int2(1, 0), a_s), c = PCS_Hf(i + int2(0, 1), a_s), d = PCS_Hf(i + int2(1, 1), a_s), k = a - b - c + d;
	return float3(2.0 * (a + (b - a) * u.x + (c - a) * u.y + k * u.x * u.y) - 1.0, 2.0 * du * float2(b - a + k * u.y, c - a + k * u.x));
}
// cells: the nearest point's distance and its way (the gradient of that distance), the second's distance, the nearest's own number
void PCS_Cells(float2 q, uint a_s, out float o_d1, out float2 o_g, out float o_d2, out float o_id)
{
	const int2   i = (int2)floor(q);
	const float2 f = q - i;
	float        d1 = 9.0, d2 = 9.0;
	float2       r1 = 0;
	o_id = 0;
	[unroll] for (int y = -1; y <= 1; ++y)
		[unroll] for (int x = -1; x <= 1; ++x)
		{
			const uint   h = PCS_H(i + int2(x, y), a_s);
			const float2 r = float2(x, y) + float2(h & 0xFFFF, h >> 16) / 65535.0 - f;
			const float  d = dot(r, r);
			if (d < d1) {
				d2 = d1;
				d1 = d;
				r1 = r;
				o_id = ((h >> 8) & 255) / 255.0;
			} else
				d2 = min(d2, d);
		}
	o_d1 = sqrt(d1);
	o_d2 = sqrt(d2);
	o_g = -r1 / max(o_d1, 1e-4);
}

// the slope to add (height along u and v), and the colours, for a_uv
float2 PCS_Micro(float2 a_uv, float2 tx, float2 ty)
{
	const float F = 4096.0;  // two cells a texel of a person's painting (2048), four of another's
	const float2 q = a_uv * F;
	const float  cpp = max(length(tx), length(ty)) * F;  // cells a pixel: each detail goes as it gets smaller than a pixel (it would flicker)
#	define PCS_NEAR(k) saturate(1.8 - 1.4 * cpp * (k))
	const float  on = saturate(PCS_Over.w * 1.4 + 0.5 * PCS_Tint.a) * smoothstep(-0.58, -0.45, PCS_Gloss);  // not a bandage's linen
	[branch] if (on < 0.01 || cpp > 9.0)
		return 0;
	// what it is, by its colour: raw flesh bright red, a crust brown, a char grey and dark, frost white and blue, acid and poison green
	const float3 col = lerp(PCS_Tint.rgb * 2.0 * float3(0.77, 0.59, 0.49), PCS_Over.rgb / max(PCS_Over.w, 0.05), saturate(PCS_Over.w * 2.0));  // a skin's tint over a skin's colour, or what is laid over
	const float  mx = max(col.r, max(col.g, col.b)), mn = min(col.r, min(col.g, col.b)), sat = (mx - mn) / max(mx, 1e-3);
	const float  lum = dot(col, float3(0.30, 0.59, 0.11));
	const float  redF = saturate((col.r - max(col.g, col.b)) / max(col.r, 1e-3) * 3.0 - 0.9) * saturate(lum * 12.0);
	const float  brown = saturate((col.g / max(col.r, 1e-3) - 0.24) * 6.0);
	const float  raw = redF * (1.0 - brown), crust = redF * brown * saturate((0.40 - lum) * 8.0) * saturate((0.20 - PCS_Gloss) * 8.0);  // a crust is dark and dull; a bruise is light, a burn's redness shines
	const float  acid = saturate((col.g - max(col.r, col.b)) / max(mx, 1e-3) * 8.0 - 0.4);  // a true green only
	const float  purple = saturate((min(col.r, col.b) - col.g) / max(mx, 1e-3) * 4.0 - 0.4);  // a bruise: under the skin, smooth
	const float  dark = saturate((0.24 - lum) * 10.0) * saturate((0.38 - sat) * 6.0) * (1.0 - acid) * (1.0 - purple);  // a char: dark and grey (16/12: a poison's grey is lighter)
	const float  cold = saturate((col.b - col.r) * 5.0 + 0.5) * saturate((lum - 0.45) * 4.0);
	const float  pale = saturate((lum - 0.42) * 4.0) * (1.0 - cold) * (1.0 - redF);
	// the grain: two sizes of noise
	const float  n1on = PCS_NEAR(1.0), n2on = PCS_NEAR(2.31);
	const float3 n1 = PCS_Noise(q, 11u) * n1on, n2 = PCS_Noise(q * 2.31 + 17.0, 12u) * n2on;
	float2       g = 0;
	const float  rough = 0.16 * raw + 0.90 * crust + 0.45 * dark + 0.30 * acid + 0.30 * cold + 0.06 * pale + 0.06;
	g += rough * (0.6 * n1.yz + 0.4 * 2.31 * n2.yz);
	// 0.9.22: no grain on what is under the skin (a bruise, the redness around a burn): only on what is laid over, or dry, or burnt
	const float  open_ = (saturate(PCS_Over.w * 2.0) * (1.0 - pale) + crust + dark + acid + cold) * (1.0 - purple);
	g *= saturate(open_ + 0.15);
	float3 mul = 1.0 + (0.13 * n1.x + 0.09 * n2.x) * saturate(open_) * (0.5 + crust + dark + acid);
	float3 add = 0;
	// granules of a crust, and their dark flecks
	[branch] if (crust > 0.05)
	{
		const float k = crust * PCS_NEAR(0.55);
		float d1, d2, id;
		float2 gc;
		PCS_Cells(q * 0.55, 21u, d1, gc, d2, id);
		const float bead = 1.0 - smoothstep(0.0, 0.75, d1);
		g += k * 0.55 * 1.5 * gc * smoothstep(0.8, 0.0, d1);
		mul *= 1.0 - k * (0.50 * step(0.82, id) * smoothstep(0.50, 0.15, d1) - 0.20 * bead + 0.16 * (1.0 - smoothstep(0.03, 0.10, d2 - d1)));
	}
	// a char cracks in plates: the cracks dark and sunk, ash pale along them
	[branch] if (dark > 0.05)
	{
		const float k = dark * PCS_NEAR(0.16);
		float d1, d2, id;
		float2 gc;
		PCS_Cells(q * 0.16, 22u, d1, gc, d2, id);
		const float edge = d2 - d1, crack = 1.0 - smoothstep(0.03, 0.11, edge), ash = smoothstep(0.08, 0.16, edge) * (1.0 - smoothstep(0.16, 0.32, edge));
		mul *= 1.0 - k * (0.70 * crack - 0.45 * ash * step(0.45, id) - 0.15 * (id - 0.5));
		g += k * 0.16 * 0.8 * gc * (1.0 - smoothstep(0.0, 0.11, edge)) * 3.0;
	}
	// frost: crystals, facets that catch the light, white points
	[branch] if (cold > 0.05)
	{
		const float k = cold * PCS_NEAR(0.35);
		float d1, d2, id;
		float2 gc;
		PCS_Cells(q * 0.35, 31u, d1, gc, d2, id);
		g += k * 0.9 * (float2(id, frac(id * 7.13)) - 0.5);
		add += k * (0.25 * pow(saturate(1.0 - d1 * 2.2), 5.0) * n2on + 0.05 * step(0.72, id));
		mul *= 1.0 - k * 0.20 * (1.0 - smoothstep(0.02, 0.08, d2 - d1));
	}
	// acid, poison: small pits, dark, with a pale ring
	[branch] if (acid > 0.05)
	{
		const float k = acid * PCS_NEAR(0.30);
		float d1, d2, id;
		float2 gc;
		PCS_Cells(q * 0.30, 41u, d1, gc, d2, id);
		const float hole = step(id, 0.30), pit = hole * (1.0 - smoothstep(0.10, 0.30, d1)), ring = hole * smoothstep(0.24, 0.32, d1) * (1.0 - smoothstep(0.32, 0.44, d1));
		g += k * 0.30 * 1.6 * gc * hole * smoothstep(0.34, 0.10, d1);
		mul *= 1.0 - k * (0.55 * pit - 0.20 * ring);
	}
	// raw flesh: small clots darker, fibres of light, glints
	[branch] if (raw > 0.05)
	{
		mul *= 1.0 - raw * 0.20 * smoothstep(0.35, 0.75, n1.x * 0.5 + 0.5) * smoothstep(0.2, 0.7, n2.x * 0.5 + 0.5);
		PCS_Gloss += raw * 0.25 * smoothstep(0.55, 0.90, n2.x * 0.5 + 0.5);
	}
#	undef PCS_NEAR
	PCS_MicroMul = lerp(1.0, mul, on);
	PCS_MicroAdd = add * on;
	return g * F * 0.004 * on;  // heights of a few thousandths of a unit, along u and v
}

// 1. Right after the normal map was read: the relief. normalColor as in the texture.
void PCS_Relief(float3 mp, float2 uv, inout float4 baseColor, inout float4 normalColor)
{
	const float2 tx = ddx(uv), ty = ddy(uv);
	PCS_Tint = PCSTint.SampleGrad(SampColorSampler, uv, tx * PCS_SHARP, ty * PCS_SHARP);
	const float3 px = ddx(mp), py = ddy(mp);
	[branch] if (PCS_Tint.r + PCS_Tint.g + PCS_Tint.b > 0.002)
	{
		const float4 form = PCSForm.SampleGrad(SampColorSampler, uv, tx, ty);
		if (form.x + form.y < 0.002)                 // a tattoo: no ink in the scar
			baseColor.a *= 1.0 - 0.9 * PCS_Tint.a;
		// 0.9.11: every skin, not only a person's (FACEGEN, FACEGEN_RGB_TINT, TRUE_PBR): an animal's or a monster's body is drawn
		// without them, and its marks were taken for a tattoo's (0.9.10's log: a troll's scars painted, never seen). The DLL binds the
		// textures only on a skin with scars, and a tattoo gets no form: it stays above
		else {
			if (PCS_Tint.r > 0.8 && PCS_Tint.g < 0.2)  // the gap of a split ear
				discard;
#		if defined(DO_ALPHA_TEST)
			// 0.9.18: a coat of fur shells (alpha-tested strands; an opaque body's texels are whole) opens along the cut, by the game's own
			// alpha test: the wound under it shows (15/12: a bear's, a sabre cat's wounds only a dark line under the fur)
			if (baseColor.a < 0.99)
				baseColor.a *= 1.0 - 0.9 * smoothstep(0.25, 0.75, PCS_Tint.a);
#		endif
			PCS_On = true;
			PCS_Over = PCSOver.SampleGrad(SampColorSampler, uv, tx * PCS_SHARP, ty * PCS_SHARP);
			// the skin's grain: its texture here, against the same four mips coarser (a sixteenth as fine)
			{
				const float  lod = TexColorSampler.CalculateLevelOfDetail(SampColorSampler, uv);
				const float3 here = TexColorSampler.SampleGrad(SampColorSampler, uv, tx, ty).rgb, around = TexColorSampler.SampleLevel(SampColorSampler, uv, lod + 4.0).rgb;
				PCS_Grain = clamp((here + 0.02) / (around + 0.02), 0.55, 1.6);
			}
			PCS_Gloss = form.z * 0.9 - 0.6;
			PCS_Grey = form.w;
			const float2 e = form.xy * 2.0 - 1.0, slope = e * abs(e) * 256.0 + PCS_Micro(uv, tx, ty);  // 0.9.22: and the fine detail
			const float  hx = dot(slope, tx), hy = dot(slope, ty);
#		if defined(MODELSPACENORMALS)
			// skin of the game, CBBE / 3BA, HIMBO: the normal is told in the same space as the position (Lighting.hlsl reads it .xzy)
			const float3 g = cross(px, py);
			float3       lean = (cross(py, g) * hx + cross(g, px) * hy) / max(dot(g, g), 1e-20);
			lean *= min(1.0, 1.5 / max(length(lean), 1e-4));
			normalColor.xzy = normalize(normalize(normalColor.xzy * 2.0 - 1.0) - lean) * 0.5 + 0.5;
#		else
			// UBE: along the texture
			float2 s = slope * (length(float2(tx.x, ty.x)) + length(float2(tx.y, ty.y))) / max(length(px) + length(py), 1e-6);
			s = clamp(s, -1.5, 1.5);
			float3 nrm = normalColor.xyz * 2.0 - 1.0;
			nrm.xy -= s;
			normalColor.xyz = normalize(nrm) * 0.5 + 0.5;
			normalColor.a = saturate(normalColor.a + 0.5 * PCS_Gloss);
#		endif
		}
	}
}

// 2. After the game tinted the skin: the colour. a_c in the game's own (gamma) colours.
float3 PCS_Colour(float3 a_c)
{
	a_c = lerp(a_c, dot(a_c, 0.3333).xxx, PCS_Grey);
	// 0.9.6: scar tissue has no pores, nor freckles: where the wound is, the skin's fine grain is smoothed away
	a_c = lerp(a_c, a_c / PCS_Grain, 0.75 * saturate(PCS_Tint.a));
	// what is laid over keeps the skin's grain, as ink does; not a bandage's linen (its gloss: -0.6)
	const float  ink = 0.85 * smoothstep(-0.58, -0.45, PCS_Gloss);
	const float3 grain = lerp(1.0, lerp(dot(PCS_Grain, 0.3333).xxx, PCS_Grain, 0.5), ink);
	return saturate(a_c * PCS_Tint.rgb * 2.0 * lerp(1.0, PCS_MicroMul, saturate(PCS_Tint.a * 1.5))) * (1.0 - PCS_Over.w) + saturate(PCS_Over.rgb * grain * PCS_MicroMul + PCS_MicroAdd);
}

#endif  // PCS_SCARS_HLSLI
