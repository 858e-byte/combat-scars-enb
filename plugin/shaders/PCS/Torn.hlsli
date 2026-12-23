// Procedural Combat Scars - skin torn off, flesh open to the bone, a split ear (included by Scars.hlsli, skins only)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The same four float4 as a cut. Families:
//   22 torn skin: [2].w half its length, [3].w half its width; a strip of skin rolled up at one end
//   23 open to the bone: the same, deeper, narrower
//   24 a split ear: [2] up along the rim, [3] out of the rim; [2].w how far in, [3].w half the gap
//   0.9.7: 26 flesh torn out (a round hollow, lumpy), 27 a flap of skin cut and hanging below the wound (its inside showing),
//   28 open deep where no bone is: the muscle bare, in bands, its white sheath in streaks

#ifndef PCS_TORN_HLSLI
#define PCS_TORN_HLSLI

float PCS_Torn(float3 mp, float a_px, float4 P, float4 A, float4 N, float4 S)
{
	const int    kind = (int)(P.w + 0.5);
	const bool   bone = kind == 23, gouge = kind == 26, flap = kind == 27, muscle = kind == 28;
	const float3 d = mp - P.xyz;
	const float  L = A.w, W = N.w;
	const float far_ = L * 1.7 + 2.0 + (P.w > 26.5 && P.w < 27.5 ? N.w * 3.5 : 0.0);   // a flap hangs out of it
	if (dot(d, d) > far_ * far_)
		return 0.0;
	const float o = dot(d, N.xyz), lay = smoothstep(-S.w, -S.w * 0.7, o) * (1.0 - smoothstep(3.0, 5.0, o)) * S.z;
	const float u = dot(d, A.xyz), v = dot(d, cross(N.xyz, A.xyz));
	const float aa = max(a_px, 0.01);
	const float big = PCS_Cloud(mp * 0.85 / max(W * 0.6, 0.4) + S.y), mid = PCS_Cloud(mp * 2.1 + S.y + 9.0), fine = PCS_Cloud(mp * 5.5 + 3.0);
	const float a = clamp(S.x, 0.0, 3.0);
	const float a0 = saturate(1.0 - a), a1 = saturate(1.0 - abs(a - 1.0)), a2 = saturate(1.0 - abs(a - 2.0)), a3 = saturate(a - 2.0);

	// its edge: an egg, one end wider, ragged; it draws together as it heals
	const float shut = 1.0 - 0.30 * saturate((a - 0.7) / 2.3);
	const float along = u / L, half_ = W * shut * sqrt(saturate(1.0 - along * along * 0.92)) * (1.0 + 0.28 * along);
	const float rag = (1.05 * (big - 0.5) + 0.55 * (mid - 0.5) + 0.14 * (fine - 0.5)) * min(W, 1.6) * (gouge ? 1.35 : 1.0);
	const float e = max(abs(v) - half_, (abs(u) - L * shut) * 0.8) + rag;                   // under 0: inside, in units
	const float in_ = smoothstep(0.8 * aa, -0.8 * aa, e) * lay;
	const float depth = saturate(-e / max(W * 0.62, 0.2));
	const float edge = exp(-pow((e + 0.03) / (0.07 + aa), 2.0)) * lay;
	const float halo = exp(-pow(max(e, 0.0) / 0.75, 2.0)) * lay;

	// the strip of skin pulled back at the wide end: lit on top, its own shade on the flesh below
	const float curl = L * 0.80 + 0.35 * W * (big - 0.5) - 0.32 * v * v / max(W, 0.3);
	const float roll = (u - curl) / (0.16 * W + 0.10);
	const float strip = (kind < 23.5 ? 1.0 : 0.0) * exp(-roll * roll) * smoothstep(half_ + 0.35, half_ - 0.10, abs(v) + rag * 0.5) * lay;
	const float under = smoothstep(-3.2, -0.6, roll) * step(roll, 0.0) * in_;

	// the flesh: fibres that run along, fat just under the edge, and the bone
	const float fibre = PCS_Noise(float3(v * 5.2 + 1.2 * (mid - 0.5), u * 0.9, S.y)) * 0.65 + 0.35 * PCS_Noise(float3(v * 11.0, u * 1.8, S.y + 4.0));
	const float fat = exp(-pow((e + 0.16) / 0.10, 2.0)) * in_ * smoothstep(0.35, 0.65, mid + 0.2);
	const float bare = bone ? smoothstep(0.62, 0.86, depth + 0.45 * (big - 0.5)) * in_ : 0.0;
	const float pool = smoothstep(gouge ? 0.42 : 0.52, 0.75, mid) * in_ * (1.0 - bare);
	// 0.9.7: what is new. Lumps of torn flesh in a hollow; the muscle in bands with its sheath; the flap hanging below
	const float3 cl = gouge ? PCS_Cells(mp * 2.3 + S.y) : float3(9, 9, 0);
	const float lump = gouge ? smoothstep(0.30, 0.05, cl.x) * in_ * smoothstep(0.15, 0.55, depth) : 0.0;
	const float band = muscle ? PCS_Noise(float3(v * 7.5 + 0.8 * (mid - 0.5), u * 0.30, S.y + 2.0)) : 0.0;
	const float meat = muscle ? smoothstep(0.30, 0.70, depth + 0.30 * (big - 0.5)) * in_ : 0.0;
	const float sheath = muscle ? smoothstep(0.66, 0.80, band) * meat : 0.0;
	float       flapIn = 0.0, hinge = 0.0, under_ = 0.0, rim_ = 0.0;
	[branch] if (flap)
	{
		float2      dn = float2(-A.z, -dot(cross(N.xyz, A.xyz), float3(0, 0, 1)));                  // down, in the wound's own axes
		dn = length(dn) > 0.2 ? normalize(dn) : float2(0.0, -1.0);
		const float2 q = float2(u, v) - dn * (W * 1.85);
		const float2 r = float2(L * 0.85 + abs(dn.x) * W * 0.6, W * 1.25 + abs(dn.y) * L * 0.2);
		const float  fe = length(q / r) - 1.0 + 0.30 * rag / max(W, 0.5);
		flapIn = smoothstep(0.04, -0.04, fe) * lay * (1.0 - in_);
		hinge = exp(-pow((dot(float2(u, v), dn) - W * 0.55) / 0.30, 2.0)) * flapIn;            // where it folds over
		under_ = exp(-pow(max(fe, 0.0) / 0.10, 2.0)) * step(0.0, fe) * lay * (1.0 - in_) * smoothstep(0.0, 0.6, dot(q, dn) / max(r.y, 0.5) + 0.3);   // its shade on the skin
		rim_ = exp(-pow((fe + 0.05) / 0.06, 2.0)) * lay * (1.0 - in_);                        // its cut edge, thick
	}

	// ---- fresh
	const float lost = exp(-pow(max(e, 0.0) / 1.7, 2.0)) * smoothstep(0.30, 0.64, big) * (0.4 + 0.9 * fine) * lay;       // its redness dies away in the skin
	PCS_Tint(float3(0.95, 0.55, 0.56), max(0.8 * halo * (0.5 + fine), 0.65 * lost) * (a0 + 0.75 * a1));
	[branch] if (a0 > 0.02)
	{
		const float wet = PCS_Blood(mp, d, N.xyz, A.xyz, L, S.y) * S.z, smear = exp(-pow(max(e, 0.0) / 0.5, 2.0)) * smoothstep(0.44, 0.64, mid) * lay;
		PCS_Paint(lerp(float3(0.27, 0.030, 0.026), float3(0.15, 0.022, 0.018), fine), max(0.9 * wet, 0.75 * smear * PCS_Dry) * a0);
	}
	const float shade = exp(-pow(e / 0.42, 2.0)) * smoothstep(-0.3, 0.6, d.z / max(L, 0.5)) * in_;      // the skin above throws its shade in
	PCS_Paint(lerp(float3(0.17, 0.024, 0.022), float3(0.40, 0.085, 0.068), saturate(1.6 * fibre - 0.3)), in_ * a0);
	PCS_Paint(float3(0.56, 0.36, 0.21), 0.55 * fat * a0);
	PCS_Paint(float3(0.095, 0.010, 0.011), 0.85 * pool * a0);
	PCS_Paint(float3(0.045, 0.006, 0.007), 0.75 * shade * a0);
	PCS_Paint(lerp(float3(0.80, 0.72, 0.58), float3(0.62, 0.34, 0.27), smoothstep(0.45, 0.70, fine)), 0.95 * bare * a0);
	PCS_Paint(float3(0.10, 0.010, 0.012), (0.75 * under + 0.65 * edge * in_) * a0);
	PCS_Paint(float3(0.50, 0.25, 0.20), 0.55 * strip * a0);                             // the strip shows its inner side
	// 0.9.7
	PCS_Paint(lerp(float3(0.30, 0.045, 0.040), float3(0.52, 0.15, 0.12), smoothstep(0.2, 0.9, cl.z)), 0.80 * lump * a0);   // lumps, each its own red
	PCS_Paint(lerp(float3(0.36, 0.060, 0.055), float3(0.62, 0.17, 0.15), saturate(band * 1.4 - 0.2)), 0.92 * meat * a0);   // the muscle, in bands
	PCS_Paint(float3(0.80, 0.72, 0.68), 0.65 * sheath * a0);                                                             // its white sheath
	PCS_Paint(lerp(float3(0.78, 0.52, 0.46), float3(0.66, 0.30, 0.26), smoothstep(0.40, 0.70, mid)), 0.92 * flapIn * a0);  // the flap's inside: pale dermis
	PCS_Paint(float3(0.70, 0.56, 0.30), 0.55 * flapIn * smoothstep(0.30, 0.08, PCS_Cells(mp * 3.0 + S.y).x) * a0);       // and the fat on it
	PCS_Paint(float3(0.20, 0.030, 0.026), 0.70 * hinge * a0);
	PCS_Tint(float3(0.55, 0.42, 0.40), 0.75 * under_ * (a0 + a1));
	PCS_Paint(float3(0.42, 0.10, 0.085), 0.70 * rim_ * a0);
	PCS_Paint(lerp(float3(0.20, 0.070, 0.050), float3(0.30, 0.12, 0.085), mid), 0.90 * flapIn * a1);                       // dried
	PCS_Paint(float3(0.26, 0.09, 0.065), 0.60 * (meat + lump) * a1);
	PCS_Paint(float3(0.45, 0.06, 0.055), 0.70 * strip * smoothstep(0.50, 0.68, fine) * a0);
	// ---- crust: dark at the rim, red grain in the middle
	PCS_Paint(lerp(float3(0.23, 0.050, 0.040), float3(0.14, 0.058, 0.042), smoothstep(0.30, 0.62, mid + 0.35 * (1.0 - depth))), in_ * a1);
	PCS_Paint(float3(0.14, 0.055, 0.042), (0.80 * edge + 0.55 * strip) * a1);
	{  // 0.9.19: a crust is granular, flecked darker, its rim thinner and lighter (one flat brown)
		const float gran = PCS_Noise(mp * 7.5 + S.y + 21.0), rimC = smoothstep(0.35, 0.0, depth) * in_;
		PCS_Paint(float3(0.05, 0.018, 0.014), 0.50 * smoothstep(0.64, 0.82, gran) * in_ * a1);
		PCS_Paint(float3(0.36, 0.17, 0.12), 0.45 * rimC * (0.5 + 0.5 * gran) * a1);
		PCS_Paint(float3(0.30, 0.12, 0.08), 0.35 * smoothstep(0.30, 0.0, gran) * in_ * a1);   // lighter grains
	}
	// ---- pink, then pale: thin, shiny, sunk, its border drawn in folds
	const float folds = pow(abs(sin(atan2(v * L / max(W, 0.2), u) * 9.0 + 5.0 * (mid - 0.5))), 4.0) * exp(-pow((e - 0.12) / 0.38, 2.0)) * lay;
	const float soft = smoothstep(0.40, -0.50, e) * lay;                                  // healed, it has no sharp border any more
	PCS_Tint(float3(1.00, 0.66, 0.63), (0.45 + 0.50 * mid) * soft * a2);
	PCS_Tint(float3(0.84, 0.62, 0.62), soft * 0.5 * smoothstep(0.45, 0.70, big) * a2);
	PCS_Tint(float3(1.16, 1.11, 1.09), 0.70 * soft * smoothstep(0.30, 0.58, big + 0.3 * (fine - 0.5)) * a3);
	PCS_Tint(float3(0.92, 0.78, 0.76), 0.55 * soft * smoothstep(0.56, 0.36, big) * a3);
	PCS_Tint(float3(0.82, 0.72, 0.70), (0.45 * folds + 0.40 * edge) * (a2 + a3));
	PCS_Tint(float3(1.00, 0.72, 0.70), 0.55 * flapIn * a2);                                      // the flap took again: a pale patch, its edge a line
	PCS_Tint(float3(1.10, 1.05, 1.03), 0.50 * flapIn * a3);
	PCS_Tint(float3(0.84, 0.70, 0.68), 0.60 * hinge * (a2 + a3));

	PCS_Core = max(PCS_Core, max(in_, flapIn));
	PCS_Gloss += in_ * ((0.30 * pool - 0.45 * shade) * a0 - 0.15 * a1 + 0.08 * a2 + 0.06 * a3) + 0.35 * (meat + 0.5 * lump + 0.4 * flapIn) * a0;
	const float dig = bone ? 0.62 : gouge ? 0.72 : muscle ? 0.52 : 0.34;
	const float extra = a0 * (0.16 * lump + 0.06 * (band - 0.5) * meat + 0.24 * flapIn + 0.10 * hinge + 0.10 * rim_) + a1 * (0.18 * flapIn + 0.06 * lump) + (a2 + a3) * (0.05 * flapIn - 0.03 * hinge);
	const float bed = smoothstep(0.0, 0.55, depth) * in_ + 0.35 * in_;
	return extra + a0 * (-dig * bed + 0.10 * (fibre - 0.5) * in_ * (1.0 - bare) + 0.10 * edge + 0.34 * strip) + a1 * (-0.35 * dig * bed + 0.10 * mid * in_ + 0.07 * edge + 0.10 * strip) -
	       (a2 + a3) * (0.42 * dig * bed * 0.6 + 0.035 * folds - 0.03 * edge);
}

// A split ear: the skin is not drawn in the gap. True: not drawn here. Its two lips are flesh, later only paler
bool PCS_Ear(float3 mp, float a_px, float4 P, float4 A, float4 N, float4 S)
{
	const float3 d = mp - P.xyz;
	const float  q = -dot(d, N.xyz), g = dot(d, A.xyz), c = dot(d, cross(N.xyz, A.xyz));
	if (q < -1.2 || q > A.w + 0.6 || abs(g) > 1.6 || abs(c) > 1.8)
		return false;
	const float  w = N.w * S.z * saturate(1.0 - q / A.w) * (0.75 + 0.5 * PCS_Noise(float3(q * 3.0, S.y, 1.0))) + 0.10 * S.z * exp(-pow((q + 0.1) / 0.35, 2.0));
	const float  off = abs(g - 0.14 * sin(q * 2.2 + S.y)) - w;
	const float  lips = exp(-pow(max(off, 0.0) / 0.10, 2.0)) * smoothstep(A.w + 0.25, A.w - 0.05, q) * S.z;
	const float  a = clamp(S.x, 0.0, 3.0), a0 = saturate(1.0 - a), a1 = saturate(1.0 - abs(a - 1.0)), a2 = saturate(1.0 - abs(a - 2.0)), a3 = saturate(a - 2.0);
	PCS_Tint(float3(1.0, 0.52, 0.54), saturate(1.8 * exp(-pow(max(off, 0.0) / 0.40, 2.0))) * S.z * smoothstep(A.w + 0.6, A.w, q) * (0.7 * a0 + 0.4 * a1));
	PCS_Paint(float3(0.40, 0.045, 0.045), lips * a0);
	PCS_Paint(float3(0.25, 0.10, 0.07), lips * a1);
	PCS_Tint(float3(1.02, 0.64, 0.62), lips * a2);
	PCS_Tint(float3(1.18, 1.13, 1.10), 0.8 * lips * a3);
	return off < 0.0 && q < A.w && S.z > 0.15;
}

#endif  // PCS_TORN_HLSLI
