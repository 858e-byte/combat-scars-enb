// Procedural Combat Scars - more wounds (0.9.8, CATALOGUE_PLAIES.md). Included by Field.hlsli, skins only.
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The same four float4 as a cut: [1].xyz the middle, [2].xyz its way and .w half its length, [3].xyz the skin's facing and .w half
// its width, [4] age, seed, strength, depth. Kinds:
//   40 a serrated cut (N1)      41 a slash, long and thin (N2)    42 a graze (N3)          43 a snake's bite (N8)
//   44 a sting (N9)             45 a welt (N12)                   46 poisoned veins (N18)  47 a keloid (N23)
//   48 a ladder of stitches (N25)
//   49 a wedge (N5)             50 a thrust aslant (N6)           51 an arrow's graze (N7)  52 a bird's talons (N10)
//   53 a wide bite (N11)        54 splashes of fire (N13)         55 a soul burn (N14)      56 an ice spike (N16)
//   57 a chain of lightning (N17)  58 acid runs (N19)
//   59 old scars melted into one patch (0.9.29, Melt.h): L and W its half sizes, S.w how many lines

#ifndef PCS_MORE_HLSLI
#define PCS_MORE_HLSLI

float PCS_More(float3 mp, float a_px, float4 P, float4 A, float4 N, float4 S)
{
	const int    kind = (int)(P.w + 0.5);
	const float3 d = mp - P.xyz;
	const float  L = max(A.w, 0.2), W = max(N.w, 0.02);
	const float  reach = L * 1.6 + 4.0;
	if (dot(d, d) > reach * reach)
		return 0.0;
	const float o = dot(d, N.xyz), lay = smoothstep(-3.0, -2.0, o) * (1.0 - smoothstep(3.0, 5.0, o)) * S.z;
	if (lay < 0.003)
		return 0.0;
	const float3 B = cross(N.xyz, A.xyz);
	const float  u = dot(d, A.xyz), v = dot(d, B), r = length(float2(u, v));
	const float  aa = max(a_px, 0.01);
	const float  a = clamp(S.x, 0.0, 3.0);
	const float  a0 = saturate(1.0 - a), a1 = saturate(1.0 - abs(a - 1.0)), a2 = saturate(1.0 - abs(a - 2.0)), a3 = saturate(a - 2.0);
	const float  mid = PCS_Cloud(mp * 2.1 + S.y + 9.0), fine = PCS_Cloud(mp * 5.5 + 3.0), grain = PCS_Noise(mp * 7.0 + S.y);
	const float  ends = saturate(1.0 - pow(abs(u) / L, 2.6));                     // a line thins to nothing at its ends
	float        h = 0.0, core = 0.0;

	[branch] if (kind == 40)  // ---- a serrated cut: the edge in teeth, small tags of skin
	{
		const float saw = abs(frac(u * 1.7 + S.y) - 0.5) * 2.0;                     // 0 at a tooth's point
		const float w = W * ends * (0.55 + 0.55 * saw) + 0.05 * (fine - 0.5);
		core = smoothstep(w + aa, w - aa, abs(v)) * step(abs(u), L) * lay;
		const float rim = exp(-pow((abs(v) - w) / (0.06 + aa), 2.0)) * step(abs(u), L) * lay;
		const float tag = smoothstep(0.75, 0.95, 1.0 - saw) * exp(-pow((abs(v) - w - 0.10) / 0.07, 2.0)) * step(abs(u), L) * lay;
		const float wet = PCS_Blood(mp, d, N.xyz, A.xyz, L, S.y) * S.z;
		PCS_Tint(float3(0.94, 0.58, 0.58), exp(-pow(max(abs(v) - w, 0.0) / 0.9, 2.0)) * ends * lay * (0.8 * a0 + 0.4 * a1));
		PCS_Paint(lerp(float3(0.30, 0.035, 0.030), float3(0.13, 0.018, 0.016), fine), max(0.80 * wet, core) * a0);
		PCS_Paint(float3(0.45, 0.13, 0.11), 0.6 * (rim + tag) * a0);
		PCS_Paint(float3(0.25, 0.09, 0.065), (core + 0.6 * tag) * a1);
		PCS_Tint(float3(1.00, 0.66, 0.63), (core + 0.5 * rim) * a2);
		PCS_Tint(float3(1.14, 1.10, 1.08), (0.8 * core + 0.5 * rim) * a3);
		h = (-0.22 * core + 0.06 * tag) * a0 + 0.08 * core * a1 + (0.04 * rim - 0.03 * core) * (a2 + a3);
	}
	else [branch] if (kind == 41)  // ---- a slash: long, thin, shallow; beads of blood along it
	{
		const float w = W * ends * (0.75 + 0.5 * mid);
		core = smoothstep(w + aa, w - aa, abs(v)) * step(abs(u), L) * lay;
		const float k = frac(u * 0.9 + S.y * 3.1), bead = smoothstep(0.17, 0.10, length(float2((k - 0.5) / 0.9, v - 0.03))) * step(0.55, PCS_Hash(float3(floor(u * 0.9 + S.y * 3.1), S.y, 4.0))) * step(abs(u), L * 0.9) * lay;
		PCS_Tint(float3(0.96, 0.66, 0.66), exp(-pow(max(abs(v) - w, 0.0) / 0.35, 2.0)) * ends * lay * 0.6 * a0);
		PCS_Paint(float3(0.36, 0.045, 0.040), max(core, bead) * a0);
		PCS_Paint(float3(0.28, 0.10, 0.075), core * a1);
		PCS_Tint(float3(1.00, 0.72, 0.70), core * a2);
		PCS_Tint(float3(1.08, 1.05, 1.04), 0.5 * core * a3);
		PCS_Gloss += 0.4 * bead * a0;
		h = (-0.06 * core + 0.05 * bead) * a0 + 0.03 * core * a1;
	}
	else [branch] if (kind == 42)  // ---- a graze: skin scraped off in parallel streaks, weeping
	{
		const float rag = 0.9 * (mid - 0.5) + 0.3 * (fine - 0.5);
		const float e = length(float2(u / L, v / (W * 3.0))) - 1.0 + 0.35 * rag;
		const float area = smoothstep(0.05, -0.15, e) * lay;
		const float streak = smoothstep(0.35, 0.75, PCS_Noise(float3(v * 9.0, u * 0.35, S.y)));
		const float deep = area * streak * smoothstep(0.0, -0.4, e);
		core = area;
		PCS_Tint(float3(0.92, 0.55, 0.52), area * (0.9 * a0 + 0.6 * a1));
		PCS_Paint(lerp(float3(0.70, 0.30, 0.26), float3(0.45, 0.07, 0.06), streak), 0.75 * deep * a0);
		PCS_Paint(float3(0.40, 0.04, 0.035), 0.8 * deep * step(0.88, grain) * a0);                 // pinpoints of blood
		PCS_Paint(lerp(float3(0.62, 0.40, 0.22), float3(0.42, 0.18, 0.10), streak), 0.75 * deep * a1);   // a thin yellow-brown crust
		PCS_Tint(float3(1.00, 0.78, 0.76), 0.7 * area * a2);
		PCS_Gloss += 0.45 * area * a0;                                                            // it weeps
		h = (-0.03 * deep + 0.02 * streak * area) * a0 + 0.03 * deep * a1;
	}
	else [branch] if (kind == 43)  // ---- a snake's bite: two holes, a swollen violet aura
	{
		const float gap = max(W, 0.5) * 1.3, hole = 0.16;
		const float r1 = length(float2(u, v - gap)), r2 = length(float2(u, v + gap)), rh = min(r1, r2);
		const float holes = smoothstep(hole + aa, hole - aa, rh) * lay;
		const float ring = exp(-pow((rh - hole) / 0.12, 2.0)) * lay;
		const float aura = exp(-pow(r / 2.6, 2.0)) * lay, swell = exp(-pow(r / 1.9, 2.0)) * lay;
		core = max(holes, 0.4 * aura);
		PCS_Blue *= lerp(1.0, float3(0.70, 0.50, 0.68), 0.70 * aura * (a0 + 0.6 * a1));
		PCS_Tint(float3(0.95, 0.62, 0.60), 0.6 * aura * a0);
		PCS_Paint(float3(0.10, 0.015, 0.020), holes * (a0 + a1));
		PCS_Paint(float3(0.40, 0.08, 0.10), 0.6 * ring * a0);
		PCS_Tint(float3(1.00, 0.70, 0.70), holes * a2);
		PCS_Tint(float3(1.12, 1.08, 1.06), 0.8 * holes * a3);
		PCS_Gloss += 0.2 * swell * a0;
		h = (0.35 * swell - 0.12 * holes) * a0 + 0.10 * swell * a1 - 0.03 * holes * (a2 + a3);
	}
	else [branch] if (kind == 44)  // ---- a sting: a black dead point, a grey ring, a bright red halo
	{
		const float dead = smoothstep(0.38, 0.30, r + 0.06 * (fine - 0.5)) * lay, grey = exp(-pow((r - 0.45) / 0.14, 2.0)) * lay;
		const float halo = exp(-pow(r / 2.1, 2.0)) * lay;
		core = max(dead, 0.3 * halo);
		PCS_Tint(float3(1.0, 0.42, 0.42), 0.85 * halo * (a0 + 0.5 * a1));
		PCS_Paint(float3(0.05, 0.03, 0.03), dead * (a0 + a1));
		PCS_Paint(float3(0.48, 0.42, 0.40), 0.6 * grey * a0);
		PCS_Tint(float3(0.96, 0.68, 0.68), dead * a2);
		PCS_Tint(float3(1.06, 1.02, 1.00), 0.7 * dead * a3);
		h = 0.25 * halo * a0 - 0.08 * dead * (a0 + a1 + a2 + a3);
	}
	else [branch] if (kind == 45)  // ---- a welt: a raised red band, the skin not broken
	{
		const float w = max(W, 0.3) * ends * (0.85 + 0.3 * mid);
		const float band = smoothstep(w + 0.12, w - 0.12, abs(v)) * step(abs(u), L) * lay;
		const float ridge = exp(-pow(v / max(w * 0.45, 0.05), 2.0)) * band;
		core = band;
		PCS_Tint(lerp(float3(1.0, 0.55, 0.55), float3(0.82, 0.48, 0.62), smoothstep(0.3, 0.8, mid)), band * (a0 + 0.8 * a1));
		PCS_Tint(float3(1.04, 0.86, 0.86), 0.5 * ridge * a0);                                     // paler on its top
		PCS_Blue *= lerp(1.0, float3(0.78, 0.56, 0.70), 0.6 * band * a1);
		PCS_Tint(float3(1.00, 0.86, 0.84), 0.4 * band * a2);
		h = (0.16 * band + 0.06 * ridge) * a0 + 0.06 * band * a1;
	}
	else [branch] if (kind == 46)  // ---- poisoned veins: dark lines running up from the wound
	{
		const float up = u + L * 0.2;                                                            // [2].xyz: the way up the limb
		const float3 bent = float3(mid, PCS_Cloud(mp * 0.6 + 61.0), PCS_Cloud(mp * 0.6 + 97.0)) - 0.5;
		const float n1 = abs(2.0 * PCS_Noise(float3(v * 1.6 + 1.2 * bent.x, up * 0.35, S.y)) - 1.0), n2 = abs(2.0 * PCS_Noise(float3(v * 3.4 + bent.y, up * 0.7, S.y + 5.0)) - 1.0);
		const float run = smoothstep(-0.5, 0.5, up) * smoothstep(L * 2.0, L * 0.8, up) * smoothstep(W * 4.0 + 2.0, W * 2.0, abs(v));
		const float vein = max(smoothstep(0.07, 0.02, n1), 0.7 * smoothstep(0.06, 0.02, n2)) * run * lay;
		const float spot = exp(-pow(r / 1.2, 2.0)) * lay;
		core = max(vein, spot * 0.5);
		PCS_Blue *= lerp(1.0, float3(0.42, 0.34, 0.46), vein * (a0 + 0.5 * a1));
		PCS_Blue *= lerp(1.0, float3(0.70, 0.62, 0.70), 0.5 * vein * a2);
		PCS_Tint(float3(0.80, 0.70, 0.62), 0.6 * spot * (a0 + a1));                              // a yellow-grey sore where it entered
		h = 0.03 * vein * a0;
	}
	else [branch] if (kind == 47)  // ---- a keloid: once healed, a shining rope that runs past the scar
	{
		const float w = max(W, 0.25) * 1.8 * saturate(1.0 - pow(abs(u) / (L * 1.25), 3.0)) * (0.8 + 0.4 * mid);
		const float rope = smoothstep(w + 0.10, w - 0.15, abs(v)) * step(abs(u), L * 1.25) * lay;
		const float top = exp(-pow(v / max(w * 0.55, 0.05), 2.0)) * rope;
		const float grow = saturate(a - 1.5);                                                    // it grows as the scar does
		core = max(rope * grow, smoothstep(W + 0.05, W - 0.05, abs(v)) * ends * lay * (1.0 - grow));
		PCS_Tint(float3(1.00, 0.66, 0.63), smoothstep(W + 0.05, W - 0.05, abs(v)) * ends * lay * (1.0 - grow) * a2);   // the pink scar it grows out of
		PCS_Tint(lerp(float3(1.02, 0.70, 0.66), float3(0.86, 0.66, 0.58), smoothstep(2.0, 3.0, a)), rope * grow);
		PCS_Tint(float3(1.08, 1.00, 0.98), 0.35 * top * grow);
		PCS_Gloss += 0.45 * rope * grow;
		h = (0.32 * rope + 0.10 * top) * grow;
	}
	else [branch] if (kind == 48)  // ---- a ladder of stitches: the scar, and the points of each stitch on both sides
	{
		const float w = W * ends;
		const float line_ = smoothstep(w + 0.06, w - 0.06, abs(v)) * step(abs(u), L) * lay;
		const float k = frac(u / 0.75 + 0.5), stitch = smoothstep(0.10, 0.04, abs(k - 0.5) * 0.75) * step(abs(u), L * 0.92);
		const float dots = stitch * exp(-pow((abs(v) - (w + 0.38)) / 0.07, 2.0)) * lay, bar = stitch * smoothstep(w + 0.42, w + 0.30, abs(v)) * lay;
		core = max(line_, dots);
		PCS_Paint(float3(0.05, 0.04, 0.04), max(0.9 * bar * (1.0 - line_), 0.0) * (a0 + a1));    // black thread while it holds
		// 0.9.41: seen when its bandage comes off: each hole a dark red point, a knot on one side, the lips red and a little swollen
		const float knot = stitch * exp(-pow((v - (w + 0.46)) / 0.12, 2.0) - pow((k - 0.5) / 0.08, 2.0)) * lay;
		const float holes = stitch * exp(-pow((abs(v) - (w + 0.38)) / 0.11, 2.0)) * lay;
		PCS_Paint(float3(0.30, 0.05, 0.04), 0.90 * holes * (1.0 - knot) * (a0 + 0.7 * a1));
		PCS_Paint(float3(0.04, 0.03, 0.03), 0.95 * knot * (a0 + a1));
		PCS_Tint(float3(1.0, 0.74, 0.72), 0.45 * smoothstep(w + 0.9, w, abs(v)) * step(abs(u), L * 1.05) * lay * (a0 + 0.5 * a1));
		PCS_Paint(float3(0.30, 0.06, 0.05), line_ * a0);
		PCS_Paint(float3(0.26, 0.10, 0.08), line_ * a1);
		PCS_Tint(float3(1.00, 0.68, 0.66), (line_ + dots) * a2);
		PCS_Tint(float3(1.14, 1.10, 1.08), (0.8 * line_ + 0.9 * dots) * a3);
		h = (-0.10 * line_ + 0.04 * bar + 0.05 * knot) * a0 + 0.04 * knot * a1 + (0.03 * line_ - 0.03 * dots) * (a2 + a3);
		h += 0.05 * smoothstep(w + 0.9, w, abs(v)) * step(abs(u), L * 1.05) * lay * a0;
	}
	else [branch] if (kind == 49)  // ---- a wedge: an axe's V, one lip clean, the other crushed and bruised
	{
		const float w = W * ends * (0.9 + 0.3 * mid);
		const float sidev = v + 0.25 * w;                                                         // the deep side off the middle
		core = smoothstep(w + aa, w - aa, abs(sidev)) * step(abs(u), L) * lay;
		const float slope = saturate(0.5 + 0.5 * sidev / max(w, 0.05));                           // 0 the clean lip, 1 the crushed one
		const float crushed = exp(-pow(max(v - w * 0.75, 0.0) / 0.9, 2.0)) * step(0.0, v) * ends * lay * (0.6 + 0.6 * fine);
		const float wet = PCS_Blood(mp, d, N.xyz, A.xyz, L, S.y) * S.z;
		PCS_Blue *= lerp(1.0, float3(0.74, 0.50, 0.56), 0.6 * crushed * (a0 + a1));
		PCS_Paint(lerp(float3(0.10, 0.012, 0.012), float3(0.38, 0.06, 0.05), slope), max(core, 0.8 * wet) * a0);
		PCS_Paint(float3(0.22, 0.08, 0.06), core * a1);
		PCS_Tint(float3(1.00, 0.66, 0.63), core * a2);
		PCS_Tint(float3(1.12, 1.08, 1.06), 0.8 * core * a3);
		h = -0.40 * core * (1.0 - slope) * a0 + 0.12 * crushed * a0 + 0.08 * core * a1 - 0.08 * core * (1.0 - slope) * (a2 + a3);
	}
	else [branch] if (kind == 50)  // ---- a thrust aslant: a short slit, a groove trailing out of it that fades
	{
		const float slit = smoothstep(W + aa, W - aa, abs(v)) * smoothstep(L * 0.35, L * 0.25, abs(u + L * 0.55)) * lay;
		const float tail = saturate((u + L * 0.3) / (L * 1.3));
		const float groove = smoothstep(W * (1.0 - tail) + 0.05, W * (1.0 - tail) - 0.05, abs(v)) * step(-L * 0.3, u) * step(u, L) * (1.0 - tail) * lay;
		core = max(slit, groove);
		PCS_Paint(float3(0.12, 0.015, 0.014), slit * (a0 + 0.6 * a1));
		PCS_Paint(float3(0.42, 0.08, 0.07), 0.8 * groove * a0);
		PCS_Paint(float3(0.28, 0.10, 0.075), groove * a1);
		PCS_Tint(float3(1.00, 0.68, 0.65), core * a2);
		PCS_Tint(float3(1.10, 1.06, 1.04), 0.8 * core * a3);
		h = (-0.30 * slit - 0.08 * groove) * a0 + 0.05 * core * a1 - 0.04 * slit * (a2 + a3);
	}
	else [branch] if (kind == 51)  // ---- an arrow's graze: a short furrow torn out, its edges a little scorched
	{
		const float w = max(W, 0.25) * ends * (0.8 + 0.4 * fine);
		core = smoothstep(w + aa, w - aa, abs(v) + 0.08 * (mid - 0.5)) * step(abs(u), L) * lay;
		const float rim = exp(-pow((abs(v) - w) / 0.16, 2.0)) * step(abs(u), L) * ends * lay;
		PCS_Paint(lerp(float3(0.36, 0.05, 0.045), float3(0.55, 0.16, 0.13), fine), core * a0);
		PCS_Paint(float3(0.30, 0.17, 0.10), 0.55 * rim * a0);                                    // scorched by its speed
		PCS_Paint(float3(0.24, 0.09, 0.065), core * a1);
		PCS_Tint(float3(1.00, 0.68, 0.64), core * a2);
		PCS_Tint(float3(1.12, 1.08, 1.06), 0.7 * core * a3);
		h = -0.14 * core * a0 + 0.06 * core * a1 - 0.03 * core * (a2 + a3);
	}
	else [branch] if (kind == 52)  // ---- a bird's talons: three fine lines in a fan
	{
		float lines = 0.0;
		[unroll] for (int t = -1; t <= 1; ++t) {
			const float ang = 0.26 * t, c = cos(ang), sn = sin(ang);
			const float lu = (u + L * 0.5) * c + v * sn, lv = -(u + L * 0.5) * sn + v * c - 0.30 * t;   // from one point, spreading
			const float tt = saturate(lu / L);
			const float w = W * sin(3.1416 * tt) * (0.7 + 0.5 * mid);
			lines = max(lines, smoothstep(w + aa, w - aa, abs(lv)) * step(0.0, lu) * step(lu, L));
		}
		core = lines * lay;
		PCS_Tint(float3(0.95, 0.62, 0.62), exp(-pow(r / (L * 0.8), 2.0)) * lay * 0.4 * a0);
		PCS_Paint(float3(0.34, 0.045, 0.040), core * a0);
		PCS_Paint(float3(0.26, 0.10, 0.075), core * a1);
		PCS_Tint(float3(1.00, 0.70, 0.66), core * a2);
		PCS_Tint(float3(1.10, 1.06, 1.04), 0.6 * core * a3);
		h = -0.08 * core * a0 + 0.04 * core * a1;
	}
	else [branch] if (kind == 53)  // ---- a wide bite: an arc of uneven teeth on a broad bruise
	{
		float teeth = 0.0;
		[unroll] for (int t = 0; t < 9; ++t) {
			const float an = -1.2 + 2.4 * t / 8.0 + 0.10 * (PCS_Hash(float3(t, S.y, 1.0)) - 0.5);
			const float rr = L * (1.0 + 0.10 * (PCS_Hash(float3(t, S.y, 2.0)) - 0.5));
			const float2 c = float2(sin(an) * rr, cos(an) * rr * 0.6 - rr * 0.3);
			const float sz = 0.16 + 0.12 * PCS_Hash(float3(t, S.y, 3.0));
			teeth = max(teeth, smoothstep(sz + aa, sz - aa, length(float2(u, v) - c)));
		}
		teeth *= lay;
		const float bruise = exp(-pow(r / (L * 1.3), 2.0)) * lay;
		core = max(teeth, 0.3 * bruise);
		PCS_Blue *= lerp(1.0, float3(0.76, 0.52, 0.58), 0.65 * bruise * (a0 + a1));
		PCS_Paint(float3(0.12, 0.015, 0.014), teeth * (a0 + 0.7 * a1));
		PCS_Tint(float3(1.00, 0.70, 0.68), teeth * a2);
		PCS_Tint(float3(1.10, 1.06, 1.04), 0.8 * teeth * a3);
		h = (0.12 * bruise - 0.18 * teeth) * a0 - 0.04 * teeth * (a2 + a3);
	}
	else [branch] if (kind == 54)  // ---- splashes of fire: small round burns, scattered
	{
		const float3 c = PCS_Cells(mp * 1.6 + S.y);
		const float  sz = 0.10 + 0.22 * c.z, inside = step(0.35, c.z) * exp(-pow(r / L, 2.0) * 1.2);
		const float  spot = smoothstep(sz + 0.06, sz - 0.04, c.x) * inside * lay, ring = exp(-pow((c.x - sz - 0.05) / 0.06, 2.0)) * inside * lay;
		core = spot;
		PCS_Tint(float3(1.0, 0.55, 0.52), max(ring, 0.6 * spot) * (a0 + 0.5 * a1));
		PCS_Paint(float3(0.86, 0.74, 0.56), 0.55 * spot * smoothstep(0.5, 0.9, c.z) * a0);         // a blister on the larger ones
		PCS_Paint(float3(0.52, 0.16, 0.12), 0.65 * spot * smoothstep(0.7, 0.4, c.z) * a0);
		PCS_Paint(float3(0.26, 0.11, 0.07), spot * a1);
		PCS_Tint(float3(1.00, 0.70, 0.68), spot * a2);
		PCS_Tint(float3(1.12, 1.08, 1.06), 0.7 * spot * a3);
		PCS_Gloss += 0.3 * spot * a0;
		h = 0.10 * spot * smoothstep(0.5, 0.9, c.z) * a0 + 0.04 * spot * a1;
	}
	else [branch] if (kind == 55)  // ---- a soul burn: grey, dry, parchment skin, its border bluish, no redness
	{
		const float e = length(float2(u / L, v / max(W * 2.5, 0.5))) - 1.0 + 0.45 * (mid - 0.5) + 0.12 * (fine - 0.5);
		const float area = smoothstep(0.06, -0.10, e) * lay, border = exp(-pow(e / 0.12, 2.0)) * lay;
		const float wrinkle = PCS_Noise(float3(u * 2.8, v * 2.8, S.y)) * area;
		core = area;
		PCS_Grey += 0.75 * area * (a0 + a1) * (1.0 - PCS_Grey);
		PCS_Tint(float3(0.86, 0.86, 0.88), area * (a0 + a1));
		PCS_Tint(float3(0.74, 0.82, 1.06), 0.8 * border * (a0 + a1));
		PCS_Tint(float3(0.96, 0.90, 0.94), area * a2);
		PCS_Tint(float3(1.08, 1.06, 1.10), 0.6 * area * a3);
		PCS_Gloss -= 0.3 * area * (a0 + a1);
		h = 0.05 * (wrinkle - 0.5) * (a0 + a1) - 0.02 * area * a3;
	}
	else [branch] if (kind == 56)  // ---- an ice spike: a neat hole, a ring of frost cracking out of it
	{
		const float hole = smoothstep(0.32 + aa, 0.32 - aa, r) * lay;
		const float an = atan2(v, u);
		const float spikes = smoothstep(0.86, 0.98, abs(sin(an * 7.0 + 2.0 * (mid - 0.5)))) * smoothstep(1.9, 0.4, r) * step(0.32, r);
		const float rime = (exp(-pow((r - 0.55) / 0.22, 2.0)) + 0.8 * spikes) * lay;
		core = max(hole, 0.5 * rime);
		PCS_Tint(float3(0.82, 0.86, 1.06), 0.6 * exp(-pow(r / 2.2, 2.0)) * lay * (a0 + 0.5 * a1));
		PCS_Paint(float3(0.86, 0.92, 0.98), 0.75 * rime * a0);
		PCS_Paint(float3(0.14, 0.02, 0.03), hole * (a0 + a1));
		PCS_Tint(float3(1.00, 0.70, 0.70), hole * a2);
		PCS_Tint(float3(1.12, 1.08, 1.06), (hole + 0.4 * spikes * lay) * a3);
		PCS_Gloss += 0.4 * rime * a0;
		h = (0.04 * rime - 0.20 * hole) * a0 - 0.05 * hole * (a2 + a3);
	}
	else [branch] if (kind == 57)  // ---- a chain of lightning: small burns in a row, as if it jumped from one to the next
	{
		const float k = u / max(L * 0.32, 0.3) + 0.5, i = floor(k), f = k - i;
		const float jit = 0.5 * (PCS_Hash(float3(i, S.y, 5.0)) - 0.5);
		const float dot_ = smoothstep(0.28, 0.12, length(float2((f - 0.5) * L * 0.32, v - jit))) * step(abs(u), L) * lay;
		const float link = smoothstep(0.06, 0.0, abs(v - jit * (1.0 - abs(f - 0.5)) - 0.15 * (fine - 0.5))) * step(abs(u), L) * 0.5 * lay;
		core = dot_;
		PCS_Tint(float3(1.0, 0.60, 0.58), max(dot_, 0.6 * link) * (a0 + 0.4 * a1));
		PCS_Paint(float3(0.10, 0.05, 0.045), 0.85 * dot_ * smoothstep(0.10, 0.0, length(float2((f - 0.5) * L * 0.32, v - jit)) - 0.04) * a0);
		PCS_Paint(float3(0.25, 0.10, 0.07), dot_ * a1);
		PCS_Tint(float3(1.00, 0.72, 0.70), dot_ * a2);
		PCS_Tint(float3(1.10, 1.07, 1.05), 0.7 * dot_ * a3);
		h = -0.05 * dot_ * (a0 + a1);
	}
	else [branch] if (kind == 58)  // ---- acid runs: down from where it struck, eating the skin, edges bleached
	{
		float3      side = cross(N.xyz, float3(0, 0, 1));
		side /= max(length(side), 0.2);
		const float hs = dot(d, side), down = -d.z;                                               // across, and down the body (rest pose)
		const float lane = smoothstep(0.48, 0.56, PCS_Noise(float3(hs * 1.8 + 0.4 * mid, d.z * 0.08, S.y + 3.0)));
		const float len = L * (0.8 + 1.2 * PCS_Noise(float3(hs * 1.4, S.y, 9.0)));
		const float run = lane * smoothstep(-0.2, 0.3, down) * smoothstep(len, len * 0.7, down) * smoothstep(W * 3.0 + 1.5, W * 2.0, abs(hs)) * lay;
		const float pool = smoothstep(1.4, 0.8, r) * lay;
		const float area = max(run, pool), edge = exp(-pow((area - 0.5) / 0.18, 2.0));
		core = area;
		PCS_Paint(lerp(float3(0.55, 0.16, 0.12), float3(0.36, 0.06, 0.05), fine), area * a0);
		PCS_Paint(float3(0.86, 0.80, 0.62), 0.55 * edge * (a0 + a1));                            // bleached, yellowish
		PCS_Paint(float3(0.40, 0.26, 0.14), 0.8 * area * a1);
		PCS_Tint(float3(1.00, 0.72, 0.68), area * a2);
		PCS_Tint(float3(1.12, 1.08, 1.06), 0.7 * area * a3);
		h = -0.10 * area * a0 + 0.04 * area * a1 - 0.03 * area * (a2 + a3);
	}
	else [branch] if (kind == 59)  // ---- old scars: short pale lines, crossed, as many as the marks it took in
	{
		const int count = (int)clamp(S.w + 0.5, 1.0, 14.0);
		const float pink = a0 + a1 + a2;                                                         // the youngest of them still pink
		float lines = 0.0, rims = 0.0;
		[loop] for (int t = 0; t < count; ++t) {
			const float3 q = float3(t * 1.7, S.y, 3.1);
			const float  an = 6.2832 * (t * 0.381966 + 0.12 * PCS_Hash(q)), rr = sqrt((t + 0.5) / count) * 0.82;   // spread evenly, by the golden angle
			const float2 at = float2(u, v) - float2(cos(an) * L, sin(an) * W) * rr;
			const float  turn = 2.4 * (PCS_Hash(q + 1.3) - 0.5), c = cos(turn), sn = sin(turn);
			const float  len = min(lerp(0.8, 3.0, PCS_Hash(q + 2.9)), 0.7 * max(L, W));
			const float  lu = at.x * c + at.y * sn;
			const float  lv = at.y * c - at.x * sn + 0.10 * (PCS_Noise(float3(lu * 1.1, S.y, t * 3.0)) - 0.5) * len - 0.03 * lu * lu;
			const float  run = saturate(1.0 - pow(abs(lu) / len, 2.6));
			const float  w = lerp(0.07, 0.17, PCS_Hash(q + 4.1)) * sqrt(run) * (0.7 + 0.6 * mid);
			lines = max(lines, smoothstep(w + aa, w - aa, abs(lv)) * step(1e-4, run) * lerp(0.6, 1.0, PCS_Hash(q + 5.7)));
			const float  edge = (abs(lv) - w * 1.25) / (0.08 + 0.28 * w + aa);
			rims = max(rims, exp(-edge * edge) * run);
		}
		lines *= lay;
		rims *= lay * (1.0 - lines);
		const float worn = smoothstep(1.15, 0.35, length(float2(u / L, v / W)) + 0.5 * (mid - 0.5)) * lay;   // the skin between them, a little uneven
		core = lines;
		PCS_Tint(float3(1.06, 1.02, 1.00), 0.45 * worn * smoothstep(0.35, 0.65, fine));
		PCS_Tint(float3(1.01, 0.70, 0.67), lines * (0.5 + 0.5 * grain) * pink);
		PCS_Tint(float3(1.23, 1.205, 1.185), 0.72 * lines * a3);
		PCS_Tint(float3(0.84, 0.79, 0.77), 0.45 * rims);
		PCS_Gloss += 0.06 * lines;
		h = 0.045 * lines - 0.025 * rims;
	}
	PCS_Core = max(PCS_Core, core);
	return h;
}

#endif  // PCS_MORE_HLSLI
