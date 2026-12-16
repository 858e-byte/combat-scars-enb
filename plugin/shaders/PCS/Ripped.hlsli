// Procedural Combat Scars - 0.9.14: the extreme gore (included by Field.hlsli, skins only)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The same four float4 as a cut ([2].w half its length, [3].w half its width). Families:
//   29 skin torn off over a wide place (a belly, a back, a thigh): its ragged edge, tags of skin hanging below, the yellow fat under
//      it, the muscle in bands with its white sheath, and in the deepest rent, on a trunk, the gut in coils
//   30 a face torn: the cheek open to the teeth, a row of them in their gums along the middle, the bone of the jaw or the brow bare
//      beside it, the muscle around
// Painted, with its relief: the silhouette does not change. Fresh, then a great crust, then a thin shiny skin over it, then a pale
// puckered sunk scar.

#ifndef PCS_RIPPED_HLSLI
#define PCS_RIPPED_HLSLI

float PCS_Ripped(float3 mp, float a_px, float4 P, float4 A, float4 N, float4 S)
{
	const bool   face = P.w > 29.5;
	const float3 d = mp - P.xyz;
	const float  L = max(A.w, 0.5), W = max(N.w, 0.4);
	const float  far_ = L * 1.6 + W * 2.5 + 3.0;   // the tags hang below
	if (dot(d, d) > far_ * far_)
		return 0.0;
	const float o = dot(d, N.xyz), lay = smoothstep(-S.w, -S.w * 0.7, o) * (1.0 - smoothstep(3.0, 6.0, o)) * S.z;
	const float3 B = cross(N.xyz, A.xyz);
	const float u = dot(d, A.xyz), v = dot(d, B);
	const float aa = max(a_px, 0.01);
	const float a = clamp(S.x, 0.0, 3.0);
	const float a0 = saturate(1.0 - a), a1 = saturate(1.0 - abs(a - 1.0)), a2 = saturate(1.0 - abs(a - 2.0)), a3 = saturate(a - 2.0);
	const float big = PCS_Cloud(mp * 0.45 / max(W * 0.35, 0.5) + S.y), mid = PCS_Cloud(mp * 1.7 + S.y + 9.0), fine = PCS_Cloud(mp * 5.0 + 3.0);

	// its edge, a ragged blob; it draws in a little as it heals
	const float shut = 1.0 - 0.18 * saturate((a - 0.7) / 2.3);
	const float r = length(float2(u / (L * shut), v / (W * shut)));
	const float rag = 0.32 * (big - 0.5) + 0.14 * (mid - 0.5) + 0.05 * (fine - 0.5);
	const float e = (r - 1.0 + rag) * min(L, W);                                       // under 0: inside, in units
	const float in_ = smoothstep(0.8 * aa, -0.8 * aa, e) * lay;
	const float depth = saturate(-e / (min(L, W) * 0.75));                              // 0 at the edge, 1 at its heart
	const float edge = exp(-pow((e + 0.06) / (0.10 + aa), 2.0)) * lay;
	const float halo = exp(-pow(max(e, 0.0) / 1.2, 2.0)) * lay;

	// down, in the wound's own axes: where the tags hang and the blood runs
	float2 dn = float2(-A.z, -B.z);
	dn = length(dn) > 0.2 ? normalize(dn) : float2(0.0, -1.0);
	const float2 q = float2(u, v);
	const float below = dot(q, dn);

	// tags of skin torn and hanging over the edge, below it: strips, their pale inside up
	const float lane = PCS_Noise(float3(dot(q, float2(-dn.y, dn.x)) * 0.9 / max(W * 0.15, 0.3), S.y, 7.0));
	const float tagLen = (0.35 + 0.65 * smoothstep(0.40, 0.85, lane)) * min(min(L, W) * 0.45, 3.5);   // 0.9.19: shorter (long dark bars once dry)
	// 0.9.19: a strip narrows to a ragged end (16/12: they were square bars)
	const float tagP = saturate(e / max(tagLen, 0.1));
	const float tag = smoothstep(0.40 + 0.22 * tagP, 0.50 + 0.22 * tagP, lane + 0.06 * (PCS_Noise(mp * 3.0 + S.y) - 0.5)) * smoothstep(-0.2, 0.15, e)
	                * smoothstep(tagLen, tagLen * (0.55 + 0.3 * PCS_Noise(mp * 2.0 + S.y + 4.0)), e) * smoothstep(0.0, 0.3, below / max(W, 0.5)) * lay;

	// the layers, by depth: fat just under the skin, then the muscle, then (a trunk, the deepest) the gut
	const float3 lob = PCS_Cells(mp * 2.6 + S.y);
	const float  fat = smoothstep(0.30 + 0.22 * (big - 0.5) + 0.10 * (mid - 0.5), 0.05, depth) * in_ * (0.55 + 0.45 * smoothstep(0.35, 0.10, lob.x));   // 0.9.19: not an even ring
	const float  fibreAcross = face ? v : dot(d, normalize(cross(N.xyz, float3(0, 0, 1)) + 1e-4));   // a trunk's muscle runs up and down
	const float  band = PCS_Noise(float3(fibreAcross * 2.8 + 0.6 * (mid - 0.5), (face ? u : d.z) * 0.22, S.y + 2.0));
	const float  meat = smoothstep(0.12, 0.35, depth) * in_;
	const float  sheath = smoothstep(0.68, 0.80, band) * meat;
	const float  seam = face ? 0.0 : exp(-pow((frac((mp.z + S.y) / 5.5) - 0.5) / 0.035, 2.0)) * meat * smoothstep(0.3, 0.6, mid);   // a belly's muscle crossed by white seams
	float        gut = 0.0, tube = 0.0, gap = 0.0, tubeLit = 0.0;
	[branch] if (!face)
	{
		// the deepest rent: coils of gut, each a tube lit on its top, dark between
		const float rent = smoothstep(0.55, 0.80, depth + 0.35 * (big - 0.5)) * in_;
		// loops some 2 units thick, side by side, bending: stripes across the wound (their way drawn by the seed), bent by a slow noise;
		// the stripe's own phase gives the round of each loop and a dark line between two
		const float  turn = PCS_Hash(float3(S.y, 5.0, 1.0)) * 3.1416;
		const float  bend = (PCS_Noise(mp * 0.13 + S.y * 1.7) - 0.5) * 14.0 + (PCS_Noise(mp * 0.34 + S.y) - 0.5) * 6.0 + (PCS_Noise(mp * 0.7 + S.y + 2.0) - 0.5) * 2.0;   // 0.9.19: loops less parallel
		// 0.9.19: loops of uneven thickness that swell and narrow along their length; the gaps between them dark red, not black lines
		const float  along_ = dot(float2(u, v), float2(-sin(turn), cos(turn)));
		const float  thick = 2.3 * (0.80 + 0.40 * PCS_Noise(float3(along_ * 0.35, floor((dot(float2(u, v), float2(cos(turn), sin(turn))) + bend) / 2.3), S.y)));
		const float  c = abs(frac((dot(float2(u, v), float2(cos(turn), sin(turn))) + bend) / thick + 0.5) - 0.5) * 2.0;   // 0 at a loop's middle
		tube = smoothstep(0.99, 0.78, c) * rent;
		gap = smoothstep(0.80, 1.0, c) * rent;
		gut = rent;
		tubeLit = sqrt(saturate(1.0 - c * c));                                          // round: lit across its whole width
	}
	// a face: the teeth along its middle, in their gums; the bone beside them
	float teeth = 0.0, gums = 0.0, bone = 0.0;
	[branch] if (face)
	{
		// the row runs level, as the mouth does, a little under the middle of the wound
		float3      lev = cross(N.xyz, float3(0, 0, 1));
		lev = length(lev) > 0.1 ? normalize(lev) : B;
		const float row = abs(d.z + W * 0.20 + 0.12 * (mid - 0.5)) / 0.36;
		const float t = dot(d, lev) / 0.46 + S.y;
		const float id = floor(t), h1 = PCS_Hash(float3(id, S.y, 5.0));
		const float lost = step(0.82, PCS_Hash(float3(id, S.y, 3.0)));                   // one now and then broken out
		// 0.9.19: each tooth a rounded crown of its own height, not a rectangle (16/12)
		const float2 tq = float2((frac(t) - 0.5) / (0.40 + 0.06 * h1), (d.z + W * 0.20 + 0.12 * (mid - 0.5)) / (0.36 * (0.85 + 0.3 * h1)));
		teeth = smoothstep(1.0, 0.86, pow(pow(abs(tq.x), 3.0) + pow(abs(tq.y * 0.9), 3.0), 1.0 / 3.0) + 0.06 * fine) * smoothstep(0.40, 0.60, depth) * in_ * (1.0 - lost);
		gums = smoothstep(1.9, 1.05, row) * smoothstep(0.30, 0.50, depth) * in_ * (1.0 - teeth);
		bone = smoothstep(0.55, 0.80, depth + 0.30 * (big - 0.5)) * smoothstep(1.1, 1.8, row) * in_;
	}
	const float pool = smoothstep(0.55, 0.78, mid) * in_ * (1.0 - tube) * (1.0 - teeth) * (1.0 - bone);

	// ---- fresh
	const float lost_ = exp(-pow(max(e, 0.0) / 2.4, 2.0)) * smoothstep(0.30, 0.64, big) * (0.4 + 0.9 * fine) * lay;
	PCS_Tint(float3(0.94, 0.52, 0.54), max(0.85 * halo * (0.5 + fine), 0.70 * lost_) * (a0 + 0.75 * a1));
	[branch] if (a0 > 0.02)
	{
		const float wet = PCS_Blood(mp, d, N.xyz, A.xyz, L * 1.2, S.y) * S.z;
		const float smear = exp(-pow(max(e, 0.0) / 0.9, 2.0)) * smoothstep(0.40, 0.62, mid) * lay;
		PCS_Paint(lerp(float3(0.26, 0.030, 0.026), float3(0.14, 0.020, 0.017), fine), max(0.92 * wet, 0.80 * smear) * a0);
	}
	PCS_Paint(lerp(float3(0.20, 0.028, 0.025), float3(0.42, 0.10, 0.08), saturate(1.4 * band - 0.2)), in_ * a0);       // the raw bed
	PCS_Paint(lerp(float3(0.88, 0.76, 0.50), float3(0.95, 0.86, 0.62), lob.z), 0.85 * fat * a0);                        // yellow fat, in lobes
	PCS_Paint(lerp(float3(0.34, 0.055, 0.050), float3(0.62, 0.17, 0.15), saturate(band * 1.4 - 0.2)), 0.92 * meat * (1.0 - gut) * a0);
	PCS_Paint(float3(0.78, 0.68, 0.64), 0.40 * max(0.6 * sheath, seam) * (1.0 - gut) * a0);
	// the gut, pink-grey and glossy, its coils lit on top, fine red vessels over it
	const float vessel = smoothstep(0.06, 0.0, abs(PCS_Noise(mp * 1.1 + S.y + 30.0) - 0.5)) * tube;
	PCS_Paint(lerp(float3(0.36, 0.12, 0.12), lerp(float3(0.74, 0.48, 0.46), float3(0.62, 0.36, 0.36), fine), pow(tubeLit, 1.3)), 0.92 * tube * a0);
	PCS_Paint(float3(0.52, 0.10, 0.10), 0.55 * vessel * a0);
	PCS_Paint(float3(0.22, 0.040, 0.045), 0.55 * gap * a0);
	PCS_Paint(lerp(float3(0.86, 0.82, 0.70), float3(0.66, 0.56, 0.42), saturate(0.4 * fine + 0.5 * smoothstep(0.2, -0.8, d.z + W * 0.20))), 0.97 * teeth * (a0 + 0.8 * a1));   // enamel, yellower at the gum
	PCS_Paint(float3(0.58, 0.20, 0.20), 0.85 * gums * a0);
	PCS_Paint(lerp(float3(0.82, 0.76, 0.62), float3(0.62, 0.36, 0.28), smoothstep(0.45, 0.70, fine)), 0.95 * bone * a0);
	PCS_Paint(float3(0.085, 0.010, 0.011), 0.85 * pool * a0);
	PCS_Paint(float3(0.42, 0.10, 0.085), 0.75 * edge * a0);                                                             // the skin's torn rim
	PCS_Paint(lerp(float3(0.80, 0.55, 0.48), float3(0.62, 0.30, 0.26), smoothstep(0.40, 0.70, mid)), 0.92 * tag * a0);  // the tags' inside
	const float tagDry = tag * smoothstep(tagLen * 0.45, tagLen * 0.20, e);   // dried, a tag shrivels against the edge
	PCS_Tint(float3(0.55, 0.42, 0.40), 0.70 * exp(-pow(max(e - tagLen, 0.0) / 0.25, 2.0)) * step(0.0, e) * (tag * a0 + tagDry * a1));
	// ---- crust: one great dark crust, cracked, the teeth still showing
	const float crack = smoothstep(0.08, 0.0, abs(PCS_Noise(mp * 1.4 + S.y) - 0.5)) * in_;
	PCS_Paint(lerp(float3(0.20, 0.050, 0.040), float3(0.12, 0.050, 0.038), smoothstep(0.30, 0.62, mid)), in_ * (1.0 - 0.8 * teeth) * a1);
	PCS_Paint(float3(0.32, 0.07, 0.06), 0.55 * crack * a1);
	{  // 0.9.19: a crust is granular, flecked darker, its rim thinner and lighter (16/12: one flat brown)
		const float gran = PCS_Noise(mp * 7.5 + S.y + 21.0), rimC = smoothstep(0.35, 0.0, depth) * in_;
		PCS_Paint(float3(0.05, 0.018, 0.014), 0.50 * smoothstep(0.64, 0.82, gran) * in_ * a1);
		PCS_Paint(float3(0.36, 0.17, 0.12), 0.45 * rimC * (0.5 + 0.5 * gran) * a1);
		PCS_Paint(float3(0.30, 0.12, 0.08), 0.35 * smoothstep(0.30, 0.0, gran) * in_ * a1);   // lighter grains
	}
	PCS_Paint(float3(0.16, 0.06, 0.045), 0.80 * tagDry * a1);
	// ---- pink, then pale: a thin shiny skin over it all, in a mesh of folds, sunk; healed, white and puckered
	const float soft = smoothstep(0.60, -0.60, e) * lay;
	const float mesh = pow(abs(sin(u * 1.3 + 3.0 * (mid - 0.5)) * sin(v * 1.3 + 3.0 * (big - 0.5))), 0.5) * soft;
	PCS_Tint(float3(1.00, 0.62, 0.60), (0.50 + 0.45 * mid) * soft * a2);
	PCS_Tint(float3(0.86, 0.66, 0.66), 0.45 * mesh * a2);
	PCS_Tint(float3(1.17, 1.11, 1.09), 0.75 * soft * smoothstep(0.30, 0.58, big + 0.3 * (fine - 0.5)) * a3);
	PCS_Tint(float3(0.88, 0.76, 0.74), 0.55 * mesh * a3);
	PCS_Tint(float3(0.82, 0.70, 0.68), 0.55 * edge * (a2 + a3));

	PCS_Core = max(PCS_Core, max(in_, tag * a0 + tagDry * (1.0 - a0)));
	PCS_Gloss += in_ * (0.35 * pool + 0.10 * tube * tubeLit + 0.20 * meat - 0.20 * fat) * a0 - 0.15 * in_ * a1 + 0.20 * soft * a2 + 0.10 * soft * a3 + 0.20 * teeth * (a0 + a1);
	const float bed = smoothstep(0.0, 0.5, depth) * in_ + 0.30 * in_;
	return a0 * (-0.85 * bed + 0.30 * tube * tubeLit - 0.15 * gap + 0.12 * (band - 0.5) * meat * (1.0 - gut) + 0.25 * teeth + 0.10 * edge + 0.30 * tag)
	     + a1 * (-0.30 * bed + 0.12 * mid * in_ + 0.20 * tagDry + 0.10 * teeth)
	     - (a2 + a3) * (0.35 * bed + 0.04 * mesh - 0.03 * edge);
}

#endif  // PCS_RIPPED_HLSLI
