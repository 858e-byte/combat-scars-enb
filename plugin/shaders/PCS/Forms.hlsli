// Procedural Combat Scars - the 120 shapes of Plaies120 (0.9.9). Included by Field.hlsli, skins only.
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The shapes are Codex's (formes.txt, the user's study), turned into capsules by tools\formes\import_formes.py (FormsData.h); how
// each matter looks at each stage follows his atelier.py, painted here at the skin's own resolution, through its grain, with the
// four ages blended and every wound a little different (the noise of its place). Kinds 100 to 219 = his models 0 to 119.
//   PCSForms (t126): [m] = first capsule, count, matter, threads (they follow the shape's); [120 + 2c], [121 + 2c] = x0 y0 r0, x1 y1 r1
// A mark: [1].xyz the middle, [2].xyz the square's x and .w its half size, [3].xyz the skin's facing and .w the half size along y.

#ifndef PCS_FORMS_HLSLI
#define PCS_FORMS_HLSLI

Buffer<float4> PCSForms : register(t126);

float PCS_Capsules(float2 p, uint a_first, uint a_count)
{
	float d = 99.0;
	[loop] for (uint c = 0; c < a_count; ++c)
	{
		const float4 a = PCSForms[120 + 2 * (a_first + c)], b = PCSForms[121 + 2 * (a_first + c)];
		const float2 ab = b.xy - a.xy;
		const float  t = saturate(dot(p - a.xy, ab) / max(dot(ab, ab), 0.0001));
		const float e = length(p - a.xy - t * ab) / max(0.45, lerp(a.z, b.z, t));
		// 0.9.19: a smooth union: the large gore shapes are many capsules side by side, and the gaps between them showed as stripes
		const float h = saturate(0.5 + 0.5 * (d - e) / 0.45);
		d = lerp(d, e, h) - 0.45 * h * (1.0 - h);
	}
	return d;
}

float3 PCS_C(float r, float g, float b) { return float3(r, g, b) / 255.0; }

// 0.9.19: blood run down from the shape's lower edge (16/12: they were wide bars cut square under the wound). Searched upward, on
// the skin: a run is where the wound lies a little above, in thin lanes that narrow as they go and end in a bead
float PCS_FormRuns(float3 mp, float3 d3, float3 a_n, float3 a_a, float3 a_b, float a_hx, float a_hy, uint a_first, uint a_count, float a_seed)
{
	float3 up = float3(0, 0, 1) - a_n * a_n.z;
	const float l = length(up);
	if (l < 0.25)
		return 0.0;  // lying flat: no run
	up /= l;
	const float3 side = normalize(cross(a_n, up));
	const float  hpos = dot(d3, side);
	// one run a lane, some lanes dry: its own place across, length and width (16/12, 0.9.19: square bars)
	const float  cellW = 0.55;
	const float  cell = floor(hpos / cellW);
	const float  r1 = PCS_Hash(float3(cell, a_seed, 1.0)), r2 = PCS_Hash(float3(cell, a_seed, 2.0)), r3 = PCS_Hash(float3(cell, a_seed, 3.0));
	if (r1 < 0.74)  // most lanes dry: a few runs, not a curtain
		return 0.0;
	const float reach = clamp(min(a_hx, a_hy) * 0.9, 1.5, 7.0) * (0.20 + 0.85 * r2 * r2);
	const float2 du = 50.0 * float2(dot(up, a_a) / a_hx, dot(up, a_b) / a_hy);
	const float2 g0 = 50.0 + 50.0 * float2(dot(d3, a_a) / a_hx, dot(d3, a_b) / a_hy);
	if (PCS_Capsules(g0, a_first, a_count) < 1.0)
		return 0.0;  // in the wound itself
	// 0.9.19: searched by the distance to the shape (capsules are at least 0.45 of his units wide), so a thin tip is never jumped over
	const float gl = max(length(du), 1e-3);
	float top = -1.0, t = 0.0;
	[loop] for (int k = 0; k < 40 && t <= reach; ++k)
	{
		const float dn = PCS_Capsules(g0 + du * t, a_first, a_count);
		if (dn < 0.95) {
			top = t;
			break;
		}
		t += max((dn - 0.9) * 0.45 / gl, 0.01);
	}
	if (top < 0.0)
		return 0.0;
	const float p = top / reach;
	if (p > 1.15)
		return 0.0;
	// it wavers a little as it runs, narrows, and ends in a round bead
	const float centre = (cell + 0.25 + 0.5 * r3) * cellW + 0.05 * sin(top * 2.3 + r2 * 6.0) + 0.03 * (PCS_Noise(float3(top * 1.2, cell, a_seed)) - 0.5);
	const float w0 = 0.06 + 0.07 * r2;
	const float w = w0 * pow(saturate(1.0 - p * 0.92), 0.6);
	const float x = abs(hpos - centre);
	const float run = smoothstep(w + 0.025, max(w - 0.02, 0.0), x) * step(p, 0.95);
	const float bead = smoothstep(w0 * 1.25 + 0.02, w0 * 1.25 - 0.03, length(float2(x, (p - 0.95) * reach)));
	return saturate(max(run * (1.0 - 0.35 * p), bead * 0.95));
}
// a colour of his, laid on the skin as a change of its own colour (healed stages, bruises): the skin's grain and race stay
float3 PCS_AsTint(float3 a_c) { return clamp(a_c / float3(0.72, 0.50, 0.39), 0.0, 1.6); }

float PCS_Forms(float3 mp, float a_px, float4 P, float4 A, float4 N, float4 S)
{
	const uint   model = (uint)(P.w + 0.5) - 100u;
	const float3 d3 = mp - P.xyz;
	const float  hx = max(A.w, 0.3), hy = max(N.w, 0.3);
	const float  o = dot(d3, N.xyz), lay = smoothstep(-3.0, -2.0, o) * (1.0 - smoothstep(3.0, 5.0, o)) * S.z;
	const float3 B = cross(N.xyz, A.xyz);
	float2       g = 50.0 + 50.0 * float2(dot(d3, A.xyz) / hx, dot(d3, B) / hy);       // his square, 0..100
	if (model >= 120u || lay < 0.003)
		return 0.0;
	const float4 e = PCSForms[model];
	const uint   first = (uint)e.x, count = (uint)e.y, matter = (uint)(e.z + 0.5), threads = (uint)e.w;
	const bool   gore = model >= 60u;
	// 0.9.19: the blood that ran from a fresh one, first: it goes below the shape and out of his square
	const bool   bleeds = !(matter == 0 || matter == 18 || matter == 19 || matter == 2 || matter == 17 || matter == 9 || matter == 10 || matter == 11 || (matter >= 12 && matter <= 16));
	float        runs = 0.0;
	[branch] if (bleeds && S.x < 0.98 && all(g > -60.0) && all(g < 160.0))
	{
		const float a0 = saturate(1.0 - S.x);
		runs = PCS_FormRuns(mp, d3, N.xyz, A.xyz, B, hx, hy, first, count, S.y) * lay;
		const float tone = PCS_Noise(mp * 1.9 + S.y + 6.0);
		PCS_Paint(lerp(PCS_C(124, 15, 17), PCS_C(82, 10, 12), tone), runs * 0.85 * a0);
		PCS_Gloss += 0.06 * runs * a0;
	}
	if (any(g < -3.0) || any(g > 103.0))
		return 0.0;
	// his noises: standard ones, about -1..1
	const float cloud = 2.0 * PCS_Cloud(mp * 0.35 + S.y) - 1.0, mid = 2.0 * PCS_Cloud(mp * 1.3 + S.y + 9.0) - 1.0, fine = 2.0 * PCS_Noise(mp * 4.0 + S.y) - 1.0;
	const bool  smooth = matter == 0 || matter == 10 || matter == 20;                     // bleu, or, fil
	const float rough = smooth ? 0.47 : (gore || matter == 2 || matter == 9) ? 1.1 : 0.65;
	const float2 w = g + rough * float2(2.4 * (PCS_Cloud(mp * 0.5 + S.y + 3.0) - 0.5) + 1.3 * (PCS_Noise(mp * 2.2 + S.y) - 0.5), 2.4 * (PCS_Cloud(mp * 0.5 + S.y + 7.0) - 0.5) + 1.3 * (PCS_Noise(mp * 2.2 + S.y + 5.0) - 0.5)) * 2.0;
	const float d = PCS_Capsules(w, first, count) * max(0.55, 1.0 + rough * (0.1 * mid + 0.06 * fine));
	const float f = threads ? PCS_Capsules(g, first + count, threads) : 99.0;
	float       fade = saturate((49.0 - max(abs(g.x - 50.0), abs(g.y - 50.0))) / 10.0);
	fade = fade * fade * (3.0 - 2.0 * fade) * lay;
	if (d > 4.0 && f > 4.0)
		return 0.06 * runs;
	const float grain = mid * 0.12 + fine * 0.09 + cloud * 0.075;
	const float crack = saturate(1.3 - abs(2.0 * PCS_Noise(mp * 0.8 + S.y + 13.0) - 1.0 + mid * 0.14 + fine * 0.045) * 6.0);
	const float halo = exp(-0.78 * pow(max(0.0, d - 0.74), 2.0)) * fade;
	const float a = clamp(S.x, 0.0, 3.0);
	const float ag[4] = { saturate(1.0 - a), saturate(1.0 - abs(a - 1.0)), saturate(1.0 - abs(a - 2.0)), saturate(a - 2.0) };
	const bool  burnt = matter == 9 || matter == 12 || matter == 13 || matter == 15 || matter == 14 || matter == 17 || matter == 11 || matter == 10 || matter == 16;
	const bool  flesh = matter == 4 || matter == 5 || matter == 6 || matter == 7 || matter == 8 || matter == 3;
	float       h = 0.0, core_ = 0.0;

	[unroll] for (int s = 0; s < 4; ++s)
	{
		const float k = ag[s];
		if (k < 0.002)
			continue;
		float width = s == 0 ? 1.0 : s == 1 ? 0.88 : s == 2 ? 0.61 : (gore ? 0.32 : 0.43);
		if (burnt)
			width = s == 0 ? 1.0 : s == 1 ? 0.96 : s == 2 ? 0.79 : 0.61;
		if (matter == 8)
			width += s * 0.045;
		const float q = d / width, core = saturate((1.09 - q) * 5.0) * fade, rim = exp(-pow((q - 1.0) / 0.27, 2.0)) * fade;
		float       hs = 0.0;
		core_ = max(core_, core * k);
		[branch] if (matter == 0 || matter == 18 || matter == 19)                          // bleu, points, ride: under the skin
		{
			const float power = s == 0 ? 0.91 : s == 1 ? 0.76 : s == 2 ? 0.43 : 0.0;
			if (matter == 0) {
				const float3 hal[3] = { PCS_C(191, 53, 52), PCS_C(123, 72, 57), PCS_C(177, 160, 62) };
				const float3 pal[3] = { PCS_C(106, 34, 65), PCS_C(68, 44, 91), PCS_C(171, 133, 44) };
				const float  m = saturate((1.48 - d + 0.26 * cloud + 0.18 * mid) * 0.78) * fade;
				// 0.9.19: blood under the skin pools unevenly: darker blots, a bluer heart, small dots of it around (it was one even violet)
				const float blot = saturate(0.55 + 0.9 * (PCS_Cloud(mp * 0.9 + S.y + 2.0) - 0.5) + 0.5 * fine * 0.4);
				const float3 heart = s == 0 ? PCS_C(84, 30, 78) : s == 1 ? PCS_C(70, 52, 96) : PCS_C(164, 140, 60);
				PCS_Blue *= lerp(1.0, PCS_AsTint(hal[min(s, 2)]), saturate(halo * power * 0.53 * (0.6 + 0.6 * blot) * k));
				PCS_Blue *= lerp(1.0, PCS_AsTint(pal[min(s, 2)] * (1.0 + grain * 0.5)), saturate(m * power * 0.76 * (0.65 + 0.5 * blot) * k));
				PCS_Blue *= lerp(1.0, PCS_AsTint(heart), saturate(m * m * blot * power * 0.45 * k));
				const float pete = halo * (1.0 - m) * smoothstep(0.80, 0.92, PCS_Noise(mp * 7.0 + S.y + 5.0));
				PCS_Blue *= lerp(1.0, PCS_AsTint(PCS_C(120, 30, 50)), saturate(pete * power * 0.7 * k));
				hs = 0.19 * m * power;
				core_ = max(core_, m * power * k);
			} else {
				const float3 pal = matter == 18 ? (s == 0 ? PCS_C(132, 3, 19) : s == 1 ? PCS_C(92, 45, 31) : PCS_C(200, 111, 85)) : (s == 0 ? PCS_C(87, 75, 71) : s == 1 ? PCS_C(107, 92, 85) : PCS_C(176, 121, 104));
				PCS_Tint(PCS_AsTint(PCS_C(139, 50, 74)), halo * power * 0.41 * k);
				PCS_Tint(PCS_AsTint(pal * (1.0 + grain * 0.65)), core * power * k);
				hs = core * power * (0.19 + grain * 0.4) * (matter == 19 ? -1.0 : 1.0);
			}
		}
		else [branch] if (s == 0)
		{
			PCS_Tint(PCS_AsTint(PCS_C(157, 24, 34)), halo * 0.55 * k);                         // red around
			if (matter == 2) {                                                                // a graze: the skin itself, raw
				// 0.9.19: not a flat red: scraped in fine streaks the way it slid, pinpoints of blood, its edge broken into flakes of skin
				const float along = dot(d3, A.xyz), across_ = dot(d3, B);
				const float streak = PCS_Noise(float3(along * 0.22, across_ * 7.0, S.y * 2.3)) * 0.6 + PCS_Noise(float3(along * 0.5, across_ * 15.0, S.y + 4.4)) * 0.4;
				const float depth = core * smoothstep(1.0, 0.45, q);
				const float patchy = smoothstep(0.30, 0.70, PCS_Noise(mp * 1.4 + S.y + 3.0) + 0.25 * (1.0 - q));
				PCS_Paint(lerp(PCS_C(196, 92, 78), PCS_C(150, 34, 30), depth * patchy) * (0.82 + 0.36 * streak), core * (0.55 + 0.35 * patchy) * k);
				const float dots = core * smoothstep(0.78, 0.90, PCS_Noise(mp * 6.5 + S.y + 9.0));
				PCS_Paint(PCS_C(96, 12, 14), dots * 0.80 * k);                                     // pinpoint bleeding
				const float flake = rim * smoothstep(0.55, 0.80, PCS_Noise(mp * 3.6 + S.y + 1.0));
				PCS_Paint(PCS_C(226, 190, 170) * (1.0 + grain * 0.4), flake * 0.55 * k);         // torn skin curling at the edge
				PCS_Gloss += 0.06 * depth * k;
				hs = core * (0.10 + 0.10 * (streak - 0.5) + grain * 0.3) - depth * 0.08 + flake * 0.10;
			} else if (matter == 17) {                                                        // frost: the skin itself, white
				PCS_Paint(PCS_C(214, 229, 229) * (1.0 + grain * 0.65), core * 0.9 * k);
				hs = core * (0.19 + grain * 0.4);
			} else {
				// 0.9.19 (16/12: "not natural"): no more a salmon outline all around nor flat fill. The cut edge of the skin a thin, broken,
				// paler line; inside, raw red near the edge going to a deep wet red, clots in it; muscle in fibres along the wound, not stripes
				const float edge = exp(-pow((q - 0.97) / 0.10, 2.0)) * fade * (0.45 + 0.55 * smoothstep(-0.6, 0.5, fine + 0.6 * mid));
				PCS_Paint(PCS_C(205, 118, 100) * (1.0 + grain * 0.5), edge * 0.55 * k);
				const float inner = smoothstep(0.95, 0.35, q);
				PCS_Paint(lerp(PCS_C(150, 30, 28), PCS_C(98, 13, 15), inner) * (1.0 + grain * 0.8), core * k);
				const float clot = core * smoothstep(0.25, 0.65, PCS_Noise(mp * 2.3 + S.y + 4.0) + 0.3 * mid) * inner;
				PCS_Paint(PCS_C(62, 9, 10) * (1.0 + grain), clot * 0.55 * k);
				PCS_Gloss += 0.08 * core * k;                                                     // wet
				hs = 0.18 * edge - core * (0.62 - 0.40 * q + grain * 0.30) + clot * 0.10;
				if (flesh) {
					const float along = dot(d3, A.xyz), across_ = dot(d3, B);
					const float fib = PCS_Noise(float3(along * 0.30 + mid, across_ * 2.6, S.y * 3.1)) * 0.65 + PCS_Noise(float3(along * 0.7, across_ * 6.0, S.y + 1.3)) * 0.35;
					const float muscle = core * smoothstep(0.85, 0.45, q) * (matter == 3 ? 0.30 : 1.0);
					PCS_Paint(lerp(PCS_C(128, 26, 30), PCS_C(178, 50, 46), fib) * (1.0 + grain * 0.5), muscle * (0.55 + 0.35 * fib) * k);
					hs += muscle * (fib - 0.5) * 0.10;
					PCS_Paint(PCS_C(236, 190, 120) * (1.0 + 0.25 * fine), exp(-pow((q - 0.86) / 0.07, 2.0)) * fade * saturate((mid + cloud * 0.5 - 0.6) * 1.8) * 0.65 * k);    // fat in the wall
					if (matter == 7) {
						const float bone = saturate((0.54 - q + 0.13 * cloud + 0.07 * mid) * 9.0) * fade;
						// 0.9.19: bone is not white paint: ivory, porous, stained with blood toward its edges
						const float pore = PCS_Noise(mp * 5.5 + S.y + 2.0);
						const float stain = saturate(smoothstep(0.30, 0.54, q) + 0.5 * smoothstep(0.55, 0.85, PCS_Noise(mp * 1.6 + S.y + 8.0)));
						PCS_Paint(lerp(lerp(PCS_C(226, 206, 168), PCS_C(196, 172, 134), pore), PCS_C(150, 58, 50), 0.65 * stain) * (1.0 + 0.2 * grain), bone * k);
						hs += bone * (0.80 + 0.10 * pore);
					}
					if (matter == 6) {
						const float flap = core * saturate((q - 0.28) * 5.0) * smoothstep(-0.2, 0.4, mid);
						PCS_Paint(PCS_C(216, 142, 106) * (1.0 + 0.45 * grain), flap * k);
						hs += flap * 0.62;
					}
					if (matter == 8)
						PCS_Paint(PCS_C(212, 188, 83) * (1.0 + grain * 0.3), core * saturate(0.43 + cloud * 0.4 + grain) * k);
				}
				if (matter >= 12 && matter <= 16) {
					const float3 tone = matter == 14 ? PCS_C(99, 97, 84) : matter == 13 ? PCS_C(53, 44, 45) : matter == 15 ? PCS_C(38, 30, 46) : matter == 12 ? PCS_C(38, 26, 25) : PCS_C(47, 41, 39);
					PCS_Paint(tone * (1.0 + grain * 1.6), core * k);
					PCS_Paint(matter == 13 ? PCS_C(254, 90, 20) : PCS_C(164, 39, 29), core * crack * (matter == 13 || matter == 12 ? 1.0 : 0.29) * k);
					hs = core * (0.33 + grain - crack * 0.31) + rim * 0.1;
				}
				if (matter == 9 || matter == 10 || matter == 11) {
					PCS_Paint(PCS_C(186, 65, 36) * (1.0 + grain), core * k);
					PCS_Paint(PCS_C(255, 225, 156) * (1.0 + grain * 0.32), rim * 0.89 * k);
					if (matter == 10)
						PCS_Paint(PCS_C(255, 191, 66), core * 0.87 * k);
					if (matter == 9)
						hs += core * saturate(cloud + 0.3) * 0.56;
				}
				if (flesh || matter == 1 || matter == 20)
					PCS_Paint(PCS_C(226, 120, 106), core * saturate((fine + mid * 0.6 - 1.25) * 2.5) * 0.45 * k);   // wet glints, few
			}
		}
		else [branch] if (s == 1)
		{
			// 0.9.19: a crust, not a brown sticker: darker and thicker in the middle, its edge thin and lighter, lifting; granular,
			// dark flecks and cracks in it
			PCS_Tint(PCS_AsTint(PCS_C(161, 62, 48)), halo * 0.39 * (0.7 + 0.3 * cloud) * k);
			const float edgeS = exp(-pow((q - 0.97) / 0.10, 2.0)) * fade * (0.5 + 0.5 * smoothstep(-0.5, 0.5, fine + mid));
			PCS_Paint(PCS_C(196, 116, 92) * (1.0 + grain), edgeS * 0.50 * k);
			const float3 tone = matter == 14 ? PCS_C(84, 80, 72) : matter == 15 ? PCS_C(41, 30, 38) : matter == 12 ? PCS_C(47, 29, 25) : matter == 13 ? PCS_C(59, 41, 35) :
			                    matter == 8 ? PCS_C(120, 90, 41) : matter == 11 ? PCS_C(161, 110, 46) : matter == 17 ? PCS_C(68, 44, 91) : matter == 2 ? PCS_C(104, 46, 30) : PCS_C(88, 34, 24);
			const float inner1 = smoothstep(0.95, 0.30, q);
			const float gran = PCS_Noise(mp * 7.5 + S.y + 21.0);
			const float3 crust = tone * lerp(1.45, 0.72, inner1) * (0.80 + 0.40 * gran) * (1.0 + grain * 1.2);
			PCS_Paint(crust, core * k);
			PCS_Paint(PCS_C(38, 13, 10), core * smoothstep(0.64, 0.82, gran) * inner1 * 0.55 * k);   // dark flecks
			if (matter == 2)
				PCS_Paint(PCS_C(176, 128, 70), core * smoothstep(0.2, 0.8, cloud * 0.5 + 0.5) * 0.18 * k);   // a graze: dried serum
			PCS_Paint(PCS_C(40, 12, 10), core * crack * 0.62 * k);
			hs = core * (0.30 + 0.18 * inner1 + 0.22 * (gran - 0.5) + grain * 0.6 - crack * 0.25) + edgeS * 0.06;
		}
		else
		{
			// 0.9.19: new skin mottled and shiny, not one flat pink; a scar pale but not paper-white, a faint browner edge
			const bool  pink = s == 2;
			const float mott = saturate(0.5 + 1.0 * cloud + 0.6 * mid);
			PCS_Tint(PCS_AsTint(PCS_C(207, 86, 87)), halo * (pink ? 0.26 : 0.035) * (0.6 + 0.4 * mott) * k);
			const float3 body = pink ? lerp(PCS_C(230, 146, 132), PCS_C(184, 82, 86), mott) : lerp(PCS_C(240, 212, 192), PCS_C(212, 160, 146), 0.6 * mott);
			PCS_Tint(PCS_AsTint(body) * (1.0 + grain * 0.18), core * (pink ? 0.58 : 0.48) * (0.75 + 0.40 * mott) * (0.9 + 0.1 * fine) * k);
			PCS_Tint(PCS_AsTint(pink ? PCS_C(250, 196, 170) : PCS_C(244, 210, 186)), rim * (pink ? 0.18 : 0.12) * k);
			if (!pink)
				PCS_Tint(PCS_AsTint(PCS_C(168, 112, 92)), exp(-pow((q - 1.12) / 0.12, 2.0)) * fade * 0.22 * k);   // a little darker around
			hs = (rim * 0.115 - core * (gore ? 0.19 : 0.09) + core * 0.03 * (mott - 0.5)) * (pink ? 1.0 : 0.69);
			if (matter == 16)
				PCS_Paint(PCS_C(62, 53, 53), core * saturate(0.8 - q) * k);
			if (matter == 13)
				PCS_Paint(PCS_C(45, 39, 36), core * saturate((mid - 0.6) * 3.0) * 0.72 * k);
			PCS_Gloss += (pink ? 0.14 : 0.08) * core * k;
		}
		if (threads) {                                                                        // the stitches' thread
			float strand = saturate((1.35 - f) * 2.0) * fade;
			if (s >= 2)
				strand *= saturate((abs(g.y - 50.0) - 6.0) / 2.0);
			const float3 sc = s == 0 ? PCS_C(30, 19, 17) : s == 1 ? PCS_C(58, 31, 24) : s == 2 ? PCS_C(224, 114, 110) : PCS_C(249, 209, 177);
			if (s < 2)
				PCS_Paint(sc, strand * 0.95 * k);
			else
				PCS_Tint(PCS_AsTint(sc), strand * 0.95 * k);
			hs += strand * (s < 2 ? 0.31 : -0.12);
			core_ = max(core_, strand * k);
		}
		h += k * clamp(hs, -1.0, 1.0);
	}
	PCS_Core = max(PCS_Core, core_);
	return 0.28 * h + 0.06 * runs;
}

#endif  // PCS_FORMS_HLSLI
