// Procedural Combat Scars - what spells leave (included by Scars.hlsli)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Not a stamp laid on the skin but a SEVERITY worked out at each point: how near the middle, how much the skin faces the spell, some
// chance, and nothing where an armour was. What is seen follows from it: red, then blistered, then charred; and only what went deep
// leaves a scar. The same four float4 as a cut (Scars.hlsli), read so:
//   [1] xyz: the middle  w: the family: 5 fire, 6 cold fire, 7 lava, 8 sun, 9 steam, 10 frost, 11 lightning, 12 poison, 13 acid,
//                           14 blood, 15 shadow, 16 necrotic, 17 arcane, 18 astral, 19 tentacles, 20 time
//   [2] xyz: where it came from (reach 1), else the way it runs (acid: down)  w: its radius
//   [3] xyz: the way the skin faces there                                      w: how strong at the middle
//   [4] x: age  y: seed  z: strength  w: reach (0 a place, 1 a side, 2 hands and feet first, 3 everywhere) + 8 x what an armour
//       covered (1 trunk, 2 arms, 4 hands, 8 legs, 16 feet) + 256: along a cut (an enchanted blade's): a narrow band along [2].xyz
// Each look was drawn first in apercu\apercu.py and apercu\zones.py.

#ifndef PCS_ZONES_HLSLI
#define PCS_ZONES_HLSLI

// a fern of lightning, grown by the DLL (FernCore.h). p: its middle 0, its edge 1. Returns the branches, their blur, how far out
float3 PCS_Fern(float2 p, float a_seed, float a_px)
{
	if (dot(p, p) > 0.96)
		return 0.0;
	const float n = floor(frac(a_seed * 0.617) * 4.0), an = a_seed * 2.4, c = cos(an), s = sin(an);
	p = float2(p.x * c - p.y * s, p.x * s + p.y * c);
	return PCSDrawn.SampleLevel(SampColorSampler, (float2(fmod(n, 2.0), floor(n * 0.5)) + 0.5 + 0.5 * p) * 0.5, clamp(log2(max(a_px * 256.0, 1.0)), 0.0, 5.0)).xyz;
}

// the cracks between the plates of a crust; p in model units
float PCS_Cracks(float2 p, float a_px) { return PCSDrawn.SampleLevel(SampColorSampler, frac(p / 15.0), clamp(log2(max(a_px * 68.0, 1.0)), 0.0, 5.0)).w; }

// the nearest of scattered points: x its distance, y the second one's, z its own number
float3 PCS_Cells(float3 p)
{
	const float3 c = PCSPoints.SampleLevel(SampColorSampler, PCS_At(p / 8.0), 0).xyz;
	return float3(c.xy * 1.3, c.z);
}

// 1 where a worn armour covered the skin (rest pose: the arms out along x)
float PCS_Covered(float3 mp, uint a_mask, float a_rag)
{
	if (a_mask == 0)
		return 0.0;
	const float x = abs(mp.x) + a_rag, z = mp.z + a_rag;
	uint        part = 0;
	if (mp.z > 57.0 && x > 15.5 + max(0.0, 92.0 - mp.z) * 0.10)
		part = x > 27.6 && z < 78.0 ? 2 : 1;
	else if (z < 12.0)
		part = 4;
	else if (z < 68.0)
		part = 3;
	return (a_mask >> part) & 1u ? 1.0 : 0.0;
}

// returns the height; a_nrm: the way the skin faces at this point (rest pose)
float PCS_Zone(float3 mp, float3 a_nrm, float a_px, float4 P, float4 A, float4 N, float4 S)
{
	const int    kind = (int)(P.w + 0.5);
	const float  R = max(A.w, 0.5);
	const float3 d = mp - P.xyz;
	const uint   code = (uint)(S.w + 0.5), reach = code & 7u;
	const bool   along = (code & 256u) != 0u;
	const float  ua = dot(d, A.xyz), dist = along ? length(float2(ua, length(d - ua * A.xyz - dot(d, N.xyz) * N.xyz) / 0.36)) + 0.6 * max(abs(dot(d, N.xyz)) - 2.0, 0.0) : length(d);
	const bool   far_ = reach >= 2u;   // everywhere on the body
	if (!far_ && dist > R * 2.1 + 1.5)
		return 0.0;

	// ---- how bad it is here
	const float f1 = clamp(3.0 / R, 0.11, 0.55);
	const float big = PCS_Cloud(mp * f1 + S.y), mid = PCS_Cloud(mp * f1 * 3.0 + 11.0 + S.y), fine = PCS_Cloud(mp * 1.9 + 23.0);
	float       near_ = exp(-(dist / R) * (dist / R));
	if (reach == 0u)
		near_ *= smoothstep(-0.25, 0.30, dot(a_nrm, N.xyz)) * smoothstep(R * 0.9 + 3.0, R * 0.5 + 2.0, abs(dot(d, N.xyz)));
	else if (reach == 1u)
		near_ *= 0.15 + 0.85 * smoothstep(-0.15, 0.75, dot(a_nrm, A.xyz));
	else if (reach == 2u)
		near_ = max(max(smoothstep(17.0, 29.0, abs(mp.x)) * step(55.0, mp.z), smoothstep(26.0, 4.0, mp.z)), 0.30);
	else
		near_ = 0.70;
	const float open_ = S.z * (1.0 - PCS_Covered(mp, (code >> 3) & 31u, (mid - 0.5) * 2.4));
	if (near_ * open_ < 0.004)
		return 0.0;
	const float s = (N.w * near_ + 0.55 * (big - 0.5) + 0.40 * (mid - 0.5)) * open_;

	// ---- its own axes, its age
	const float3 run = reach == 1u ? normalize(cross(N.xyz, abs(N.z) < 0.9 ? float3(0, 0, 1) : float3(1, 0, 0))) : A.xyz;
	const float3 across = cross(N.xyz, run);
	const float2 uv = float2(dot(d, run), dot(d, across));
	const float  rr = length(uv), an = atan2(uv.y, uv.x);
	float        a = clamp(S.x, 0.0, 3.0);
	if (kind == 20)
		a = clamp(a + 4.5 * (PCS_Cloud(mp * f1 * 1.6 + 3.0) - 0.5), 0.0, 3.0);   // old and new at once
	const float a0 = saturate(1.0 - a), a1 = saturate(1.0 - abs(a - 1.0)), a2 = saturate(1.0 - abs(a - 2.0)), a3 = saturate(a - 2.0);
	const float aa = max(a_px, 0.01);
	float       h = 0.0;

	// ---- points and veins, for the families that have some
	float cs = 0.0;
	if (kind == 5 || kind == 9) cs = R > 10.0 ? 0.55 : 1.0;                       // blisters
	else if (kind == 7) cs = R > 10.0 ? 0.30 : 0.55;                              // the lava's crust: large plates (0.9.5)
	else if (kind == 10) cs = R > 10.0 ? 0.50 : 0.75;                             // blood blisters
	else if (kind == 11) cs = 1.15;                                               // the small rounds
	else if (kind == 12) cs = R > 10.0 ? 0.42 : 0.80;                             // pustules
	else if (kind == 13) cs = R > 8.0 ? 0.75 : 1.25;                              // what the acid ate away
	else if (kind == 16) cs = 1.05;                                               // cracks
	else if (kind == 18) cs = R > 10.0 ? 0.40 : 0.75;                             // stars
	float3 cell = float3(9, 9, 0);
	[branch] if (cs > 0.0)
		cell = PCS_Cells((mp + 0.35 * (fine - 0.5)) * cs + S.y);
	float vein = 0.0, soft = 0.0;
	[branch] if (kind == 12 || kind == 14 || kind == 15 || kind == 16)
	{
		float3 q;
		float  width;
		{
			const float f = kind == 14 ? (R > 10.0 ? 0.20 : 0.42) : kind == 15 ? 0.50 : kind == 16 ? 0.44 : 0.36;
			const float3 bent = float3(big, PCS_Cloud(mp * f1 * 1.4 + 61.0), PCS_Cloud(mp * f1 * 1.4 + 97.0)) - 0.5;
			q = mp * f * float3(1.0, 1.0, 0.62) + 1.5 * bent + 0.16 * (mid - 0.5) + S.y;
			width = kind == 15 ? 0.075 : 0.055;
		}
		const float n1 = abs(2.0 * PCS_Noise(q) - 1.0), n2 = abs(2.0 * PCS_Noise(q * 2.3 + 5.0) - 1.0);
		vein = max(smoothstep(width * 1.5, width * 0.4, n1), 0.75 * smoothstep(width * 1.7, width * 0.5, n2) * smoothstep(0.42, 0.58, big));
		soft = max(exp(-n1 * n1 / (9.0 * width * width)), 0.5 * exp(-n2 * n2 / (9.0 * width * width)));
	}
	const float3 kRed = float3(1.0, 0.51, 0.53), kPale = float3(1.23, 1.19, 1.165);

	// ---- fire and its kin
	[branch] if (kind <= 9 || kind == 20)
	{
		const bool  cold = kind == 6, lava = kind == 7, sun = kind == 8, steam = kind == 9;
		float       t = s;
		if (sun)
			t = s * (0.62 + 0.55 * pow(0.5 + 0.5 * cos(an * 11.0 + 3.0 * (mid - 0.5)), 2.0));        // in rays
		const float red = smoothstep(0.12, 0.42, t), raw_ = smoothstep(0.46, 0.58, t), deep = smoothstep(0.66, 0.84, t);
		// 0.9.1: fire and lava apart. Fire chars only where it was worst: blisters, skin peeled off, raw flesh. Lava lays a thick crust
		float       burnt = smoothstep(lava ? 0.70 : 1.00, lava ? 0.74 : 1.14, t + (lava ? 0.08 : 0.60) * (fine - 0.5) + (lava ? 0.07 : 0.50) * (mid - 0.5));  // lava: a sharp edge, one piece
		if (sun || steam)
			burnt = 0.0;
		// 0.9.19: blisters in clusters, of many sizes, some burst (16/12: steam's were even beads all over)
		const float clus = smoothstep(0.38, 0.62, big + 0.35 * (mid - 0.5) + 0.25 * (t - 0.4));
		const float bsize = 0.10 + 0.34 * cell.z * cell.z;
		const float bub0 = cs > 0.0 && !lava ? sqrt(saturate(1.0 - pow(cell.x / bsize, 2.0))) * step(kind == 5 ? 0.30 : 0.45, cell.z) * smoothstep(0.34, 0.48, t) * (1.0 - burnt) * clus : 0.0;
		const float burst = bub0 * step(0.80, frac(cell.z * 13.7));
		const float bub = bub0 - burst;
		// between the plates of the crust: some seams glow, in long runs, and fine cracks across the plates (0.9.5: every seam glowed,
		// round plates in orange rings, a leopard's coat in the game)
		const float crack = lava ? saturate(smoothstep(0.065, 0.015, cell.y - cell.x) * smoothstep(0.42, 0.62, PCS_Noise(mp * 0.45 + S.y * 3.0)) + 0.75 * PCS_Cracks(uv * 1.7 + 0.5 * (mid - 0.5), a_px)) * burnt : 0.0;
		const float cracks = PCS_Cracks(uv + 0.5 * (mid - 0.5), a_px), peel = t + 0.42 * (mid - 0.5) + 0.16 * (fine - 0.5);
		const float gone_ = smoothstep(0.45, 0.48, peel), lifted = smoothstep(0.36, 0.43, peel) * (1.0 - gone_);
		[branch] if (lava)
		{
			// lava: it sticks and goes on burning. A thick crust in plates, sharp-edged, each plate its own shade; between them cracks that
			// glow orange for days, then dark red, then brown; around it a narrow seared rim, few blisters
			// 0.9.22: embers the first hour only (they glowed for days: a lamp, not a burn); then the cracks are raw flesh, dark red. Between
			// the char and the redness a pale waxy band (the skin that will die); ash, lighter, at the plates' edges
			const float plate = 0.45 + 0.55 * frac(cell.z * 7.31), hot = saturate(1.0 - a * 25.0);
			const float rim = smoothstep(0.52, 0.66, t) * (1.0 - burnt), coag = smoothstep(0.60, 0.69, t) * (1.0 - burnt);
			const float seam = smoothstep(0.16, 0.03, cell.y - cell.x) * burnt * (1.0 - crack);
			PCS_Tint(kRed, red * (1.0 - burnt) * (0.80 * a0 + 0.45 * a1));
			PCS_Paint(lerp(float3(0.30, 0.060, 0.040), float3(0.20, 0.080, 0.050), smoothstep(0.62, 0.72, t)), 0.88 * rim * a0);
			const float3 rock = lerp(float3(0.032, 0.028, 0.027), float3(0.16, 0.145, 0.135), plate * smoothstep(0.25, 0.75, fine));
			PCS_Paint(rock, 0.98 * burnt * a0);
			PCS_Paint(lerp(float3(0.72, 0.66, 0.57), float3(0.60, 0.52, 0.44), fine), 0.62 * coag * a0);
			PCS_Paint(lerp(float3(0.27, 0.25, 0.24), float3(0.42, 0.39, 0.36), fine), 0.50 * seam * smoothstep(0.35, 0.65, mid) * a0);
			PCS_Paint(lerp(float3(0.085, 0.050, 0.040), float3(0.20, 0.110, 0.080), plate), 0.96 * burnt * a1);   // the crust dries, darker brown
			PCS_Paint(lerp(lerp(float3(0.30, 0.040, 0.034), float3(0.21, 0.060, 0.040), a1), float3(1.00, 0.48, 0.07), hot), 0.96 * crack * (a0 + 0.55 * a1));
			PCS_Paint(float3(0.33, 0.150, 0.100), 0.70 * rim * a1);
			h += (0.15 + 0.06 * plate) * burnt * (a0 + a1) - 0.24 * crack * (a0 + a1) + 0.03 * rim * a0;
			PCS_Gloss -= 0.25 * burnt * (1.0 - crack) * (a0 + a1);   // dull rock; the cracks shine
		} else [branch] if (!cold && !sun && !steam)
		{
			// flames: blisters first, the upper skin comes off in sheets, its edge pale and lifted; under it raw, wet, mottled flesh; brown
			// leather and a black crust only where it was worst. (Photographs looked at: PMC8226253, figure 1)
			const float pore = 0.55 + 0.9 * PCS_Noise(mp * 8.0), blotch = smoothstep(0.40, 0.60, PCS_Cloud(mp * 0.9 + S.y * 2.0 + 41.0));
			PCS_Tint(float3(0.94, 0.53, 0.50), red * pore * (0.85 * a0 + 0.55 * a1));
			PCS_Tint(float3(0.55, 0.52, 0.50), 0.55 * smoothstep(0.50, 0.72, PCS_Cloud(mp * float3(0.55, 0.55, 0.28) + 71.0 + S.y)) * exp(-pow(dist / (R * 1.35), 2.0)) * open_ * a0);   // soot, light
			PCS_Paint(float3(0.92, 0.82, 0.62), 0.55 * smoothstep(0.0, 0.6, bub) * a0);   // the blisters' fluid, yellowish
			PCS_Paint(float3(0.80, 0.64, 0.53), 0.66 * lifted * a0);
			PCS_Paint(lerp(float3(0.52, 0.110, 0.090), float3(0.74, 0.34, 0.29), blotch), 0.92 * gone_ * a0);
			PCS_Paint(float3(0.80, 0.65, 0.56), 0.42 * gone_ * smoothstep(0.60, 0.74, fine * 0.5 + mid * 0.5) * a0);   // white patches: deeper
			PCS_Paint(float3(0.24, 0.095, 0.060), 0.60 * smoothstep(0.74, 0.92, t + 0.35 * (fine - 0.5)) * a0);
			PCS_Paint(lerp(float3(0.050, 0.038, 0.035), float3(0.160, 0.124, 0.110), smoothstep(0.35, 0.65, fine)), 0.85 * burnt * a0);
			PCS_Paint(lerp(float3(0.36, 0.050, 0.035), float3(0.98, 0.40, 0.08), saturate(1.0 - a * 25.0)), 0.55 * cracks * burnt * a0);   // red in the cracks; embers, the first hour
			PCS_Paint(lerp(float3(0.150, 0.062, 0.045), float3(0.34, 0.145, 0.095), smoothstep(0.35, 0.65, fine)), 0.90 * gone_ * a1);
			PCS_Paint(float3(0.47, 0.135, 0.100), 0.30 * cracks * gone_ * a1);   // a leathery scab, hardly split (lava's is in plates)
			h += (0.08 * lifted - 0.08 * gone_ + 0.05 * burnt - 0.16 * cracks * burnt) * a0 + (0.06 * gone_ - 0.04 * cracks * gone_) * a1;
			PCS_Gloss += 0.20 * gone_ * a0;   // wet
		} else {
			// 0.9.19 (16/12: "cold fire a flat sky blue, the sun an even orange"): cold fire burns like frostbite, blanched and waxy in the
			// middle, blue-violet and mottled around, a red line at its edge; the sun reddens, then the skin peels
			const float pore = 0.55 + 0.9 * PCS_Noise(mp * 8.0), mott = smoothstep(0.30, 0.70, PCS_Cloud(mp * 0.8 + S.y * 2.0 + 17.0) + 0.3 * (fine - 0.5));
			if (cold) {
				PCS_Tint(lerp(float3(0.80, 0.72, 0.92), float3(0.66, 0.62, 0.86), mott), red * pore * (0.80 * a0 + 0.50 * a1));
				PCS_Tint(float3(0.96, 0.62, 0.66), 0.55 * exp(-pow((t - 0.20) / 0.07, 2.0)) * (a0 + a1));   // the living edge, red
				PCS_Paint(lerp(float3(0.62, 0.60, 0.66), float3(0.78, 0.76, 0.78), mott), 0.42 * raw_ * (0.5 + 0.6 * mid) * a0);    // blanched, waxy
				PCS_Paint(lerp(float3(0.30, 0.26, 0.38), float3(0.46, 0.40, 0.52), fine), 0.65 * smoothstep(0.80, 1.20, t + 0.5 * (fine - 0.5) + 0.4 * (mid - 0.5)) * a0);   // soft-edged
				PCS_Grey += 0.30 * raw_ * a0 * (1.0 - PCS_Grey);
			} else if (sun) {
				PCS_Tint(lerp(float3(1.00, 0.62, 0.56), float3(0.94, 0.50, 0.46), mott), red * pore * (0.80 * a0 + 0.50 * a1));
				PCS_Paint(lerp(float3(0.66, 0.24, 0.19), float3(0.80, 0.40, 0.32), fine), 0.55 * raw_ * (0.55 + 0.7 * mid) * a0);
				const float peel = raw_ * smoothstep(0.55, 0.75, PCS_Noise(mp * 2.4 + S.y + 3.0));
				PCS_Paint(float3(0.88, 0.76, 0.66), 0.60 * peel * a1);                                    // flakes of dead skin
				h += 0.03 * peel * a1;
			} else {
				PCS_Tint(kRed, red * (0.80 * a0 + 0.50 * a1));
				PCS_Paint(lerp(float3(0.36, 0.070, 0.055), float3(0.60, 0.23, 0.17), smoothstep(0.35, 0.65, fine)), (steam ? 0.35 : 0.78) * raw_ * (0.55 + 0.7 * mid) * a0);
			}
			if (!cold)
				PCS_Paint(float3(0.115, 0.078, 0.070), 0.92 * burnt * a0);
			PCS_Paint(float3(0.87, 0.63, 0.51), 0.45 * smoothstep(0.0, 0.5, bub) * a0);
			// 0.9.19: cold fire's dead skin darkens in soft patches, violet-grey with red around; not a blue camouflage
			if (cold) {
				const float dead1 = raw_ * smoothstep(0.30, 0.70, fine * 0.6 + mid * 0.6 + 0.3 * (t - 0.5));
				PCS_Tint(float3(0.92, 0.66, 0.70), 0.45 * raw_ * a1);
				PCS_Paint(lerp(float3(0.26, 0.20, 0.26), float3(0.40, 0.32, 0.38), fine), 0.60 * dead1 * a1);
			} else
				PCS_Paint(float3(0.335, 0.165, 0.11), raw_ * smoothstep(0.38, 0.55, fine) * a1 * (steam ? 0.4 : 1.0));
		}
		// a burst blister: the roof torn, raw and wet under it, a pale crumpled rim
		PCS_Paint(lerp(float3(0.52, 0.13, 0.11), float3(0.70, 0.30, 0.25), fine), 0.85 * smoothstep(0.0, 0.3, burst) * a0);
		PCS_Paint(float3(0.86, 0.74, 0.64), 0.55 * smoothstep(0.85, 1.0, burst > 0.0 ? 1.0 - burst : 0.0) * a0);
		h += -0.04 * burst * a0;
		const float stay = steam ? deep * 0.6 : raw_;
		PCS_Tint(cold ? float3(0.82, 0.80, 1.02) : float3(1.02, 0.61, 0.59), stay * (0.60 + 0.45 * big) * a2);
		PCS_Tint(cold ? float3(1.04, 1.12, 1.26) : kPale, 0.78 * stay * smoothstep(0.40, 0.60, mid + 0.3 * (fine - 0.5)) * a3);
		PCS_Tint(float3(0.86, 0.67, 0.65), stay * (0.55 * smoothstep(0.58, 0.40, mid) + 0.25 * deep) * a3 * (cold || sun ? 0.4 : 1.0));
		const float rope = saturate(1.0 - 2.2 * abs(2.0 * PCS_Cloud(mp * float3(0.45, 0.45, 0.30) + 31.0) - 1.0));
		h += (0.30 * bub + 0.05 * raw_ * fine) * a0 + 0.08 * raw_ * fine * a1;
		h += stay * ((0.07 + 0.08 * rope * (0.5 + deep)) * (a2 + a3)) * (lava ? 1.8 : sun ? 0.4 : R < 10.0 ? 0.7 : 1.0);
		PCS_Gloss += 0.28 * raw_ * (1.0 - burnt) * a0 + 0.4 * bub * a0 + 0.28 * stay * (a2 + a3);
	}
	// ---- frost
	else if (kind == 10)
	{
		const float red = smoothstep(0.10, 0.45, s), p = smoothstep(0.34, 0.70, s + 0.20 * (fine - 0.5)), dead = smoothstep(0.76, 1.00, s + 0.25 * (mid - 0.5)), pore = 0.55 + 0.9 * PCS_Noise(mp * 8.0);
		const float rime = smoothstep(0.16, 0.03, abs(2.0 * PCS_Noise(mp * 1.5 + 2.4 * (mid - 0.5)) - 1.0)) + 0.6 * smoothstep(0.12, 0.03, abs(2.0 * PCS_Noise(mp * 3.4 + 2.0 * (fine - 0.5)) - 1.0));
		const float bub = sqrt(saturate(1.0 - pow(cell.x / (0.12 + 0.16 * cell.z * cell.z), 2.0))) * step(0.55, cell.z) * p * smoothstep(0.40, 0.65, big + 0.3 * (mid - 0.5));   // 0.9.19: fewer, smaller, in groups
		PCS_Tint(float3(0.86, 0.60, 0.70), red * pore * (0.75 * a0 + 0.80 * a1));
		PCS_Grey += 0.55 * p * a0 * (1.0 - PCS_Grey);
		// waxy and pale at the rim, then grey, violet, nearly black; where it is worst the dead skin slips off: raw and purple, its edge pale
		// (photographs looked at: PMC10731172, figure 1)
		const float slip = s + 0.55 * (big - 0.5) + 0.35 * (mid - 0.5) + 0.12 * (fine - 0.5), off_ = smoothstep(1.10, 1.20, slip), lifted = smoothstep(1.02, 1.12, slip) * (1.0 - off_) * (0.4 + 0.6 * smoothstep(0.3, 0.7, PCS_Noise(mp * 3.0 + S.y)));   // 0.9.19: no crisp outline
		PCS_Paint(lerp(float3(0.40, 0.355, 0.41), float3(0.76, 0.715, 0.67), smoothstep(0.40, 0.62, mid + 0.35 * (0.62 - s))), (0.34 + 0.45 * fine) * p * a0);      // waxy, mottled blue and violet
		PCS_Paint(float3(0.90, 0.93, 0.96), saturate(0.55 * rime) * p * smoothstep(0.42, 0.66, big + 0.4 * (fine - 0.5)) * a0);               // crystals, in places
		PCS_Paint(lerp(float3(0.105, 0.085, 0.115), float3(0.27, 0.225, 0.275), fine), 0.82 * dead * a0);
		PCS_Paint(float3(0.74, 0.69, 0.66), 0.50 * lifted * a0);
		PCS_Paint(lerp(float3(0.20, 0.050, 0.090), float3(0.36, 0.120, 0.160), smoothstep(0.35, 0.65, fine)), 0.80 * off_ * (0.65 + 0.35 * fine) * a0);
		h += (0.03 * lifted - 0.05 * off_) * a0;
		PCS_Tint(float3(0.90, 0.48, 0.48), 0.85 * exp(-pow((s - 0.66) / 0.06, 2.0)) * a1);                          // the line between dead and living
		PCS_Paint(float3(0.25, 0.07, 0.135), 0.92 * smoothstep(0.0, 0.35, bub) * a1);
		PCS_Paint(float3(0.095, 0.067, 0.095), 0.85 * dead * a1);
		PCS_Tint(float3(1.0, 0.70, 0.74), p * (0.45 + 0.45 * fine) * a2);
		PCS_Tint(float3(1.17, 1.20, 1.235), 0.65 * p * a3);
		PCS_Tint(float3(0.84, 0.74, 0.78), 0.45 * exp(-pow((s - 0.50) / 0.05, 2.0)) * (a2 + a3));
		h += 0.015 * saturate(rime) * p * a0 + 0.28 * bub * a1 - 0.045 * p * (a2 + a3);
		PCS_Gloss += 0.10 * p * a0 + 0.12 * bub * a1 + 0.06 * p * (a2 + a3);
	}
	// ---- lightning: the fern goes in days, the small rounds stay
	else if (kind == 11)
	{
		// a few strong limbs out of a dense heart, feathered, their edge soft: red for a day, then a pale trace. Where it came in, a burn
		const float go = a0 + 0.40 * a1, pore = 0.55 + 0.9 * PCS_Noise(mp * 8.0);
		const float here = smoothstep(-0.10, 0.45, dot(a_nrm, N.xyz)) * open_;
		float3      f = PCS_Fern(uv / (R * (R > 10.0 ? 0.75 : 1.7)), S.y, a_px / (R * 1.7));
		[branch] if (R > 10.0)
			[loop] for (int i = 1; i < 6; ++i) {
				const float2 o = float2(PCS_Hash(float3(i, S.y, 1.0)), PCS_Hash(float3(i, S.y, 2.0))) - 0.5;
				const float  size = R * (0.40 + 0.40 * PCS_Hash(float3(i, S.y, 3.0)));
				f = max(f, PCS_Fern((uv - o * R * 1.7) / size, S.y + i * 1.7, a_px / size));
			}
		f.xy *= here;
		const float heart = exp(-pow(rr / (0.16 * min(R, 9.0) + 0.35), 2.0)) * here;
		PCS_Tint(float3(0.95, 0.62, 0.61), f.y * pore * go);
		PCS_Tint(float3(0.86, 0.40, 0.42), f.x * (0.55 + 0.5 * pore) * go);
		PCS_Tint(float3(0.74, 0.40, 0.47), 0.75 * heart * pore * go);
		PCS_Tint(float3(1.03, 0.80, 0.79), 0.75 * f.y * a2);
		PCS_Tint(float3(1.13, 1.10, 1.08), 0.70 * f.x * a3);
		// the burns: one where it struck, small ones around
		const float size = 0.13 + 0.14 * cell.z;
		const float near1 = length(uv) / (0.30 + 0.035 * min(R, 12.0)) + 0.9 * (fine - 0.5), around = cell.x / size + 0.5 * (fine - 0.5);
		const float in_ = smoothstep(R * 0.40 + 0.5, R * 0.20, dist) * step(0.62, cell.z) * here;
		const float dotd = min(near1, in_ > 0.01 ? around : 9.0), k = max(here * step(near1, 4.0), in_);
		const float spot = smoothstep(1.10, 0.85, dotd) * k, ring = exp(-pow((dotd - 1.5) / 0.45, 2.0)) * k;
		PCS_Paint(float3(0.80, 0.70, 0.62), 0.55 * ring * a0);                                                    // blanched, then black
		PCS_Paint(lerp(float3(0.060, 0.042, 0.042), float3(0.30, 0.13, 0.09), smoothstep(0.45, 1.0, dotd)), 0.95 * spot * a0);
		PCS_Paint(float3(0.24, 0.10, 0.070), 0.90 * spot * a1);
		PCS_Tint(float3(1.02, 0.66, 0.64), 0.85 * spot * a2);
		PCS_Tint(kPale, 0.80 * spot * a3);
		PCS_Tint(float3(0.84, 0.78, 0.76), 0.5 * ring * (a2 + a3));
		h += 0.025 * f.x * go - 0.14 * spot * (a0 + a2 + a3) + 0.04 * ring * a0 + 0.05 * spot * a1;
	}
	// ---- poison: violet, pale, red; then a pit. Large: in pustules
	else if (kind == 12)
	{
		const float local_ = R > 10.0 ? 0.0 : 1.0;
		const float e = dist / R + 0.50 * (big - 0.5) + 0.35 * (mid - 0.5);
		const float spread = smoothstep(0.10, 0.45, s);
		const float pore = 0.55 + 0.9 * PCS_Noise(mp * 8.0);                                   // the grain of the skin shows through
		// wine red and mottled over a wide place, map-like patches nearly black in it, a grey slough in the middle, raw pink where it opened
		// (photographs looked at: PMC10284676, figure 1)
		const float wide = open_ * local_ * smoothstep(1.45, 0.75, e) * saturate(pore);
		PCS_Tint(float3(0.80, 0.50, 0.53), 0.95 * wide * smoothstep(0.30, 0.62, big + 0.25 * (1.0 - e)) * a0);
		const float net = smoothstep(0.17, 0.06, cell.y - cell.x) * smoothstep(0.38, 0.58, mid);
		PCS_Tint(float3(0.40, 0.30, 0.38), open_ * local_ * 0.90 * smoothstep(0.95, 0.40, e) * max(net, smoothstep(0.52, 0.62, mid + 0.35 * (0.6 - e))) * saturate(pore) * a0);
		const float slough = open_ * local_ * smoothstep(0.40, 0.18, e + 0.30 * (fine - 0.5));
		PCS_Paint(lerp(float3(0.19, 0.175, 0.150), float3(0.41, 0.385, 0.320), smoothstep(0.36, 0.64, fine)), 0.88 * slough * (a0 + 0.3 * a1));
		const float opened = open_ * local_ * smoothstep(0.60, 0.63, mid + 0.25 * (fine - 0.5)) * smoothstep(0.75, 0.40, e) * (1.0 - slough);
		PCS_Paint(lerp(float3(0.40, 0.085, 0.085), float3(0.62, 0.27, 0.25), fine), 0.88 * opened * a0);
		h += (-0.08 * opened - 0.05 * slough) * a0;
		PCS_Tint(float3(0.95, 0.56, 0.54), open_ * local_ * 0.65 * smoothstep(1.20, 0.55, e) * a1);
		PCS_Tint(float3(0.60, 0.74, 0.46), (0.45 * vein + 0.20 * soft) * spread * (a0 + 0.5 * a1));
		const float sore = open_ * local_ * smoothstep(0.46, 0.34, e + 0.25 * (fine - 0.5));
		PCS_Paint(float3(0.12, 0.086, 0.10), sore * a1);
		PCS_Tint(float3(1.0, 0.62, 0.62), 0.8 * sore * a2);
		PCS_Tint(kPale * 0.97, 0.75 * sore * a3);
		PCS_Tint(float3(0.80, 0.68, 0.66), open_ * local_ * 0.45 * smoothstep(0.62, 0.42, e) * (1.0 - sore) * (a2 + a3));
		h += open_ * local_ * smoothstep(0.62, 0.15, e) * (0.10 * a0 - 0.10 * a1 - 0.24 * a2 - 0.28 * a3);
		// pustules
		const float size = 0.10 + 0.24 * cell.z, many = smoothstep(0.36, 0.60, big) * open_ * (local_ > 0.5 ? smoothstep(1.15, 0.6, e) * step(0.55, cell.z) : 1.0);
		const float q = cell.x / size, pus = smoothstep(1.06, 0.82, q) * many;
		PCS_Tint(float3(0.50, 0.46, 0.36), 0.60 * smoothstep(0.10, 0.45, cell.x) * many * spread * saturate(pore) * (a0 + 0.7 * a1));     // dark between the boils
		PCS_Tint(float3(0.94, 0.60, 0.56), 0.60 * exp(-pow(max(q - 1.0, 0.0) * size / 0.16, 2.0)) * many * (a0 + 0.6 * a1));
		PCS_Paint(float3(0.38, 0.19, 0.28), 0.85 * pus * a0);
		PCS_Paint(float3(0.83, 0.80, 0.51), 0.85 * smoothstep(0.55, 0.30, q) * many * a0);
		PCS_Paint(float3(0.29, 0.14, 0.10), 0.85 * pus * a1);
		const float left = pus * step(0.45, cell.z);
		PCS_Tint(float3(1.0, 0.70, 0.68), 0.7 * left * a2);
		PCS_Tint(kPale * 0.95, 0.5 * left * a3);
		h += saturate(1.0 - q * q) * many * (0.28 * a0 + 0.08 * a1) - 0.26 * saturate(1.0 - q * q * 0.8) * many * step(0.45, cell.z) * (a2 + a3);
		PCS_Gloss += 0.4 * pus * a0;
	}
	// ---- acid: a splash that ran down
	else if (kind == 13)
	{
		const float w = uv.y + 0.35 * (mid - 0.5);
		const float gap = R * 0.27, lane = clamp(round(w / gap), -2.0, 2.0);
		const float lot = PCS_Hash(float3(lane, floor(S.y * 7.0), 4.0)), lot2 = PCS_Hash(float3(lane, floor(S.y * 7.0), 9.0));
		const float len = R * (0.55 + 1.30 * lot), down = saturate(uv.x / len);
		// each run: thinner as it goes, a drop at its end
		const float wide = gap * (0.30 + 0.16 * lot2) * (1.0 - 0.45 * down + 0.55 * exp(-pow((down - 0.96) / 0.10, 2.0)));
		const float along = uv.x - clamp(uv.x, 0.0, len);
		const float drip = length(float2(w - (lane + 0.35 * (lot2 - 0.5)) * gap, along)) - wide;
		const float splash = length(float2(uv.x * 1.25, uv.y * 0.95)) - R * (0.62 + 0.70 * (big - 0.5) + 0.35 * (mid - 0.5));
		const float melt_ = saturate(0.5 + 0.5 * (drip - splash) / 0.55);
		float       e = lerp(drip, splash, melt_) - 0.55 * melt_ * (1.0 - melt_);     // the two run together
		e += 0.25 * (fine - 0.5);
		const float facing = smoothstep(-0.25, 0.30, dot(a_nrm, N.xyz)) * smoothstep(R * 0.9 + 3.0, R * 0.5 + 2.0, abs(dot(d, N.xyz))) * open_;
		const float p = smoothstep(0.06, -0.10, e) * facing, deep = smoothstep(-0.10, -0.70, e) * facing, rim = exp(-pow((e + 0.02) / 0.16, 2.0)) * facing;
		PCS_Tint(kRed, 0.7 * exp(-pow(max(e, 0.0) / 0.45, 2.0)) * facing * (a0 + 0.6 * a1));
		PCS_Tint(kRed, 0.8 * p * a0);
		PCS_Paint(lerp(float3(0.27, 0.245, 0.200), float3(0.56, 0.49, 0.375), smoothstep(0.36, 0.62, 0.5 * (fine + mid))), 0.80 * p * a0);   // dead at once: grey, a little green (PMC6422780, figure 1)
		PCS_Paint(float3(0.26, 0.085, 0.055), 0.80 * deep * smoothstep(0.38, 0.62, mid) * a0);
		PCS_Paint(float3(0.275, 0.165, 0.094), p * (0.80 + 0.2 * fine) * a1);
		PCS_Paint(float3(0.118, 0.078, 0.063), 0.85 * deep * smoothstep(0.42, 0.56, fine) * a1);
		// corrosion: pits eaten into the skin, some run together, raw at the bottom, their edge yellow and melted
		// 0.9.19: fewer pits, ragged, where it lay thickest (16/12: a sheet of round holes, too even)
		const float keep_ = step(0.58, cell.z) * smoothstep(0.40, 0.65, mid + 0.4 * deep);
		const float cx = cell.x + 0.16 * (PCS_Noise(mp * 4.5 + S.y) - 0.5);
		const float eat = saturate(0.20 + 1.1 * deep) * (0.22 + 0.42 * cell.z) + 0.10 * (fine - 0.5), hollow = smoothstep(0.05, -0.09, cx - eat) * p * keep_;
		const float lipe = exp(-pow((cx - eat - 0.05) / 0.07, 2.0)) * p * keep_ * (1.0 - hollow);
		PCS_Paint(lerp(float3(0.30, 0.055, 0.042), float3(0.10, 0.018, 0.016), smoothstep(0.02, 0.22, eat - cell.x)), 0.94 * hollow * a0);
		PCS_Paint(float3(0.58, 0.44, 0.26), 0.40 * lipe * a0);
		PCS_Paint(float3(0.105, 0.050, 0.036), 0.90 * hollow * a1);
		PCS_Tint(float3(0.80, 0.56, 0.56), 0.70 * hollow * a2);
		PCS_Tint(float3(0.80, 0.72, 0.70), 0.60 * hollow * a3);
		h += hollow * (-0.26 * a0 - 0.14 * a1 - 0.20 * a2 - 0.17 * a3) + 0.07 * lipe * (a0 + a2 + a3);
		const float melt = PCS_Noise(float3(uv.y * 2.6, uv.x * 0.45, S.y));
		PCS_Tint(float3(1.02, 0.66, 0.63), 0.80 * p * a2);
		PCS_Tint(kPale, 0.72 * p * a3);
		PCS_Tint(float3(0.82, 0.70, 0.67), (0.40 * rim + 0.35 * p * smoothstep(0.50, 0.34, melt)) * (a2 + a3));
		h += -0.10 * p * a0 + 0.06 * p * a1 + (0.15 * melt - 0.07) * p * (a2 + a3);
		PCS_Gloss += 0.15 * p * a0 + 0.08 * p * (a2 + a3);
	}
	// ---- blood: pulled to the surface
	else if (kind == 14)
	{
		const float there = (far_ ? smoothstep(64.0, 14.0, dist) : smoothstep(R * 1.9, R * 0.4, dist) * smoothstep(0.03, 0.2, near_)) * open_;
		PCS_Tint(float3(1.09, 1.055, 1.05), 0.55 * there * a0);
		PCS_Tint(float3(0.82, 0.41, 0.43), 0.52 * soft * there * a0);
		PCS_Paint(float3(0.36, 0.037, 0.068), 0.88 * vein * there * a0);
		PCS_Tint(float3(0.80, 0.50, 0.54), 0.45 * soft * there * a1);
		PCS_Paint(float3(0.275, 0.10, 0.118), 0.75 * vein * there * a1);
		PCS_Tint(float3(0.82, 0.54, 0.55), (0.75 * vein + 0.20 * soft) * there * a2);
		PCS_Tint(float3(0.79, 0.63, 0.575), 0.55 * vein * there * a3);
		h += vein * there * (0.09 * a0 + 0.05 * a1);
		PCS_Gloss += 0.22 * vein * there * a0;
	}
	// ---- shadow: ink under the skin
	else if (kind == 15)
	{
		const float in_ = smoothstep(0.02, 0.15, near_) * open_;
		const float e = rr / R + 1.25 * (big - 0.5) + 0.5 * (mid - 0.5);
		const float blot = smoothstep(0.78, 0.18, e) * in_, smoke = smoothstep(1.45, 0.40, e) * in_, thread = vein * smoothstep(1.45, 0.55, e) * in_;
		const float k = a0 + 0.85 * a1 + 0.55 * a2 + 0.32 * a3;
		PCS_Tint(float3(0.62, 0.58, 0.74), 0.70 * smoke * k);
		PCS_Tint(float3(0.24, 0.20, 0.32), max(0.90 * blot, 0.80 * thread) * k);
		PCS_Paint(float3(0.055, 0.040, 0.086), 0.75 * blot * smoothstep(0.45, 0.62, mid) * a0);
		// 0.9.22: blood in small points around it; healing, yellow and green at the edge, as a bruise
		const float3 pd = PCS_Cells(mp * 2.6 + 13.0 + S.y);
		const float  dot_ = smoothstep(0.24, 0.09, pd.x) * step(0.55, pd.z) * smoke * (1.0 - blot), halo = smoothstep(1.7, 0.9, e) * smoothstep(0.35, 0.95, e) * in_;
		PCS_Paint(float3(0.22, 0.05, 0.15), 0.70 * dot_ * (a0 + 0.6 * a1));
		PCS_Tint(float3(0.95, 0.93, 0.66), 0.55 * halo * a1 + 0.35 * smoke * a2);
		h += 0.05 * thread * a0 - 0.03 * blot * (a2 + a3);
		PCS_Gloss += 0.3 * blot * a0;
	}
	// ---- necrotic: dried, grey, cracked
	else if (kind == 16)
	{
		const float p = smoothstep(0.30, 0.64, s + 0.22 * (fine - 0.5)), rim = exp(-pow((s - 0.40) / 0.10, 2.0));
		const float crack = smoothstep(0.075, 0.01, cell.y - cell.x) * smoothstep(0.40, 0.60, mid + 0.2 * (big - 0.5)) * p, dry = abs(2.0 * PCS_Noise(mp * float3(2.0, 2.0, 0.9) + 2.0 * (mid - 0.5)) - 1.0);
		PCS_Grey += p * (0.62 * a0 + 0.70 * a1 + 0.70 * a2 + 0.55 * a3) * (1.0 - PCS_Grey);
		PCS_Tint(float3(0.80, 0.58, 0.64), 0.6 * smoothstep(0.15, 0.40, s) * (1.0 - p) * (a0 + a1));
		PCS_Tint(lerp(float3(0.42, 0.36, 0.40), float3(0.72, 0.68, 0.62), smoothstep(0.32, 0.66, mid)), p * a0);
		PCS_Tint(float3(0.30, 0.31, 0.25), 0.88 * smoothstep(0.58, 0.92, s + 0.30 * (mid - 0.5)) * (a0 + 0.8 * a1));   // rotten, black and green, its border lost in the skin
		PCS_Tint(float3(0.52, 0.51, 0.47), p * a1);
		PCS_Tint(float3(0.34, 0.30, 0.34), 0.85 * rim * (a0 + a1));
		PCS_Paint(float3(0.118, 0.086, 0.094), 0.9 * crack * (a0 + a1));
		PCS_Tint(float3(0.98, 0.84, 0.86), 0.5 * p * a2);
		PCS_Tint(float3(1.07, 1.06, 1.06), p * a3);
		PCS_Tint(float3(0.74, 0.70, 0.70), (0.40 * rim + 0.45 * smoothstep(0.30, 0.05, dry) * p) * (a2 + 0.75 * a3));
		// 0.9.22: the veins around it blackened, the dead skin at its edge coming away, pale and lifted; ulcers with a yellow floor
		const float spread = vein * smoothstep(0.08, 0.40, s) * (1.0 - p) * open_;
		PCS_Tint(float3(0.42, 0.40, 0.46), 0.85 * spread * (a0 + 0.7 * a1));
		const float slough = exp(-pow((s - 0.66) / 0.05, 2.0)) * smoothstep(0.35, 0.65, fine) * open_;
		PCS_Paint(float3(0.66, 0.62, 0.56), 0.55 * slough * (a0 + a1));
		const float3 u = PCS_Cells(mp * 0.7 + 31.0 + S.y);
		const float  ulcer = smoothstep(0.32, 0.16, u.x) * step(0.80, u.z) * p, lip = exp(-pow((u.x - 0.33) / 0.05, 2.0)) * step(0.80, u.z) * p;
		PCS_Paint(lerp(float3(0.30, 0.24, 0.12), float3(0.24, 0.075, 0.060), smoothstep(0.10, 0.26, u.x)), 0.75 * ulcer * (a0 + 0.6 * a1));
		PCS_Paint(float3(0.30, 0.070, 0.070), 0.55 * lip * (a0 + 0.6 * a1));
		h += (-0.10 * crack - 0.05 * p + 0.04 * slough - 0.06 * ulcer) * (a0 + a1) + (0.06 * dry - 0.05) * p * (a2 + a3);
		PCS_Gloss += -0.15 * p + 0.10 * ulcer * a0;
	}
	// ---- arcane: a figure traced on the skin
	else if (kind == 17)
	{
		// 0.9.5: traced by the spell in the flesh, not printed on it: the figure bent by the skin, broken, its lines raised and sore
		// (in the game it was a neat violet ring, a sticker)
		const float in_ = smoothstep(0.02, 0.12, near_) * open_, q = rr * (1.0 + 0.16 * (big - 0.5)) + 0.45 * (mid - 0.5) + 0.12 * (fine - 0.5), w = 0.05 + 0.035 * fine + aa * 0.5;
		const float anw = an + 0.22 * (mid - 0.5);
		const float six = cos(fmod(abs(anw + S.y) + 0.5236, 1.0472) - 0.5236) * q;                // the distance to a hexagon's sides
		const float six2 = cos(fmod(abs(anw + S.y + 0.5236) + 0.5236, 1.0472) - 0.5236) * q;
		float       l = min(min(abs(q - R * 0.92), abs(q - R * 0.80)), min(abs(six - R * 0.66), abs(six2 - R * 0.66)));
		l = min(l, abs(q - R * 0.26));
		const float spoke = abs(sin((anw + S.y) * 3.0)) * q / 3.0;
		if (q > R * 0.26 && q < R * 0.76)
			l = min(l, spoke);
		const float worn = smoothstep(0.40, 0.58, mid + 0.35 * (fine - 0.5));          // broken from the first hour
		const float line_ = smoothstep(w * 1.6, w * 0.4, l) * in_ * worn, glow = exp(-pow(l / 0.45, 2.0)) * in_ * smoothstep(R * 1.25, R * 0.9, q) * (0.55 + 0.45 * worn);
		PCS_Tint(float3(1.00, 0.70, 0.78), 0.55 * glow * (a0 + 0.5 * a1));                       // the skin sore around it
		PCS_Tint(float3(0.82, 0.62, 1.00), 0.45 * glow * a0);                                     // the violet under it, fading
		PCS_Paint(float3(0.56, 0.26, 0.52), 0.55 * line_ * a0);
		// 0.9.22: seared in its middle, small blisters along it, violet specks of blood in the glow
		const float  core = smoothstep(w * 0.55, w * 0.12, l) * in_ * worn;
		const float3 bc = PCS_Cells(mp * 2.2 + 7.0 + S.y), sc = PCS_Cells(mp * 3.4 + 19.0 + S.y);
		const float  bead = smoothstep(0.30, 0.12, bc.x) * step(0.55, bc.z) * smoothstep(w * 3.0, w, l) * in_ * worn, speck = smoothstep(0.20, 0.07, sc.x) * step(0.60, sc.z) * glow;
		PCS_Paint(float3(0.17, 0.050, 0.10), 0.60 * core * a0);
		PCS_Paint(float3(0.86, 0.72, 0.82), 0.55 * bead * a0);
		PCS_Paint(float3(0.42, 0.12, 0.36), 0.60 * speck * (a0 + 0.5 * a1));
		h += 0.05 * bead * a0;
		PCS_Gloss += 0.30 * bead * a0;
		PCS_Paint(float3(0.36, 0.17, 0.26), 0.75 * line_ * a1);
		PCS_Tint(float3(0.94, 0.70, 0.84), 0.70 * line_ * a2);
		PCS_Tint(float3(1.16, 1.12, 1.16), 0.55 * line_ * a3);
		h += 0.05 * line_ * (a0 + a1) - 0.04 * line_ * (a2 + a3);                             // raised while fresh, then sunk
		PCS_Gloss += 0.25 * line_ * a0;
	}
	// ---- astral: points, like a sky
	else if (kind == 18)
	{
		const float in_ = smoothstep(0.10, 0.45, s) * step(0.25, cell.z), size = 0.07 + 0.16 * pow(cell.z, 3.0), q = cell.x / size;
		const float star = smoothstep(1.15, 0.70, q) * in_, halo = exp(-pow(max(q - 1.0, 0.0) * size / 0.20, 2.0)) * in_, join = smoothstep(0.035, 0.010, abs(cell.y - cell.x)) * in_ * step(cell.x, 0.50);
		PCS_Tint(float3(0.66, 0.74, 1.04), (0.45 * smoothstep(0.2, 0.6, s) + 0.40 * halo) * a0);
		PCS_Tint(float3(0.74, 0.78, 0.98), 0.30 * smoothstep(0.2, 0.6, s) * a1);
		PCS_Paint(float3(0.86, 0.91, 1.0), 0.92 * star * a0);
		// 0.9.22: each point a small burn: its middle seared, a red ring around
		const float ringS = exp(-pow((q - 1.30) / 0.35, 2.0)) * in_;
		PCS_Tint(float3(0.92, 0.55, 0.58), 0.60 * ringS * (a0 + 0.5 * a1));
		PCS_Paint(float3(0.24, 0.21, 0.32), 0.75 * smoothstep(0.42, 0.18, q) * in_ * (a0 + 0.6 * a1));
		PCS_Paint(float3(0.60, 0.68, 0.92), 0.45 * join * a0);
		PCS_Paint(float3(0.36, 0.38, 0.50), 0.80 * star * a1);
		PCS_Tint(float3(1.04, 1.06, 1.20), 0.70 * star * a2);
		PCS_Tint(float3(1.24, 1.27, 1.34), 0.80 * star * a3);
		PCS_Tint(float3(1.08, 1.09, 1.14), 0.40 * join * (a2 + a3));
		h += -0.06 * star * (a0 + a2 + a3);
		PCS_Gloss += 0.7 * star * (a0 + a2 + a3);
	}
	// ---- tentacles: rows of suckers
	else
	{
		const float bend = 0.9 * sin(uv.x * 0.45 + S.y) + 0.8 * (big - 0.5);
		const float gap = 1.15, row = uv.y - bend > 0.0 ? 0.5 : -0.5;
		const float at = round(uv.x / gap - row) + row;
		const float taper = saturate(1.0 - pow(abs(uv.x) / (R * 1.15), 2.0));
		const float size = (0.22 + 0.34 * taper) * step(0.05, taper);
		const float q = length(float2(uv.x - at * gap, uv.y - bend - row * (0.55 + 0.75 * taper))) + 0.10 * (fine - 0.5);
		const float in_ = smoothstep(0.02, 0.12, near_ + 0.1 * taper) * open_ * step(0.05, taper) * smoothstep(-0.25, 0.30, dot(a_nrm, N.xyz));
		const float ring = exp(-pow((q - size) / 0.085, 2.0)) * in_, cup = smoothstep(size, size * 0.7, q) * in_;
		const float band = exp(-pow((uv.y - bend) / (0.8 + 0.9 * taper), 2.0)) * in_;
		PCS_Tint(float3(0.80, 0.50, 0.66), 0.65 * band * (a0 + 0.7 * a1));
		PCS_Paint(float3(0.33, 0.09, 0.20), 0.85 * ring * a0);
		// 0.9.22: blood in points inside each cup; small cuts of the rim's teeth around it; healing, the bruise yellows
		const float2 lp = float2(uv.x - at * gap, uv.y - bend - row * (0.55 + 0.75 * taper));
		const float3 tp = PCS_Cells(mp * 3.0 + 29.0 + S.y);
		const float  pet = smoothstep(0.24, 0.08, tp.x) * step(0.45, tp.z) * smoothstep(size * 1.15, size * 0.55, q) * in_;
		const float  teeth = pow(abs(cos(atan2(lp.y, lp.x) * 9.0 + 3.0 * fine)), 10.0) * exp(-pow((q - size - 0.05) / 0.045, 2.0)) * in_;
		PCS_Paint(float3(0.42, 0.040, 0.10), 0.80 * pet * (a0 + 0.7 * a1));
		PCS_Paint(lerp(float3(0.30, 0.030, 0.040), float3(0.36, 0.17, 0.13), a1), 0.75 * teeth * (a0 + a1));
		PCS_Tint(float3(0.95, 0.92, 0.70), 0.40 * band * a2);
		PCS_Tint(float3(0.66, 0.40, 0.58), 0.75 * cup * (a0 + 0.6 * a1));
		PCS_Paint(float3(0.28, 0.13, 0.14), 0.80 * ring * a1);
		PCS_Tint(float3(0.98, 0.66, 0.70), (0.80 * ring + 0.35 * cup) * a2);
		PCS_Tint(kPale, 0.70 * ring * a3);
		PCS_Tint(float3(0.88, 0.80, 0.80), 0.45 * cup * a3);
		h += 0.07 * ring * (a0 + a1 + 0.6 * a2 + 0.5 * a3) - 0.08 * cup * (a0 + 0.6 * a2 + 0.5 * a3);
	}
	return h;
}

#endif  // PCS_ZONES_HLSLI
