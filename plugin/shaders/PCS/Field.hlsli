// Procedural Combat Scars - how a scar is drawn (Bake.hlsl: once, into the textures Scars.hlsli reads)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Worked out for each texel of the skin, when its scars change. Positions are the rest pose: a scar stays on the skin when the body moves.
//
// PCSScars layout (float4):
//   [0] x: 1 = on  y: 1 = a RaceMenu overlay (a tattoo: the scar cuts through it)  z: number of marks (<= 128)  w: relief strength
//   [1 + 4i] xyz: the middle of the cut, on the skin                 w: 0 a blade, 1 an axe, 2 claws, 3 an arrow, 4 a mace,
//                                                                       21 a bite, 25 a split (a lip, a brow); 40 and more: More.hlsli;
//                                                                       5 to 20 a spell's: Zones.hlsli; 22 to 24, 26 to 28: Torn.hlsli
//   [2 + 4i] xyz: the way it runs (unit)                             w: half its length (model units)
//   [3 + 4i] xyz: the way the skin faces there (unit)                w: half its width
//   [4 + 4i] x: age 0 fresh, 1 scab, 2 pink, 3 healed (between: blended)  y: seed (negative, -(seed + 1): bandaged)  z: strength 0..1
//            w: how deep it reaches (a mace: its bruise's radius)
//
// A cut is where the blade's PLANE (its run and the skin's facing) meets the skin: a long one goes over the chest and into the
// hollows, it is not a flat stamp.

#ifndef PCS_FIELD_HLSLI
#define PCS_FIELD_HLSLI

Buffer<float4>    PCSScars : register(t122);
Texture3D<float2> PCSNoise : register(t123);   // worked out once by the DLL (NoiseCore.h): plain noise, and clouds
Texture2D<float4> PCSDrawn : register(t125);    // drawn once by the DLL (FernCore.h): ferns of lightning, the cracks of a crust
Texture3D<float4> PCSPoints : register(t124);  // scattered points: the nearest, the second, its own number

static float  PCS_Core = 0;    // 1 in the cut
static float3 PCS_Mul = 1;     // colours told from the skin
static float3 PCS_Blue = 1;    // the bruises, apart: many, one on the other, do not paint the skin black
static float4 PCS_Over = 0;    // a colour of its own (rgb x how much, how much)
static float  PCS_Gloss = 0;
static bool   PCS_Gone = false;  // nothing to draw here: the gap of a split ear
static float  PCS_Grey = 0;    // how much of the skin's colour is lost

float PCS_Hash(float3 p)
{
	p = frac(p * float3(0.1031, 0.1030, 0.0973));
	p += dot(p, p.yzx + 33.33);
	return frac((p.x + p.y) * p.z);
}

// 129 texels, the last one the first again: any address mode of the colours' sampler will do
float3 PCS_At(float3 a_turns) { return (frac(a_turns) * 128.0 + 0.5) / 129.0; }

float PCS_Noise(float3 x) { return PCSNoise.SampleLevel(SampColorSampler, PCS_At(x / 32.0), 0).x; }

// several sizes of it, turned so that no grid shows
float PCS_Cloud(float3 p)
{
	p = mul(float3x3(0.36, 0.48, -0.80, -0.80, 0.60, 0.0, 0.48, 0.64, 0.60), p);
	return PCSNoise.SampleLevel(SampColorSampler, PCS_At(p / 16.0), 0).y;
}

void PCS_Tint(float3 a_mul, float a_k) { PCS_Mul *= lerp(1.0, a_mul, saturate(a_k)); }

void PCS_Paint(float3 a_col, float a_k)
{
	// kept multiplied by how much: no division in what the compiler copies some sixty times
	PCS_Over = lerp(PCS_Over, float4(a_col, 1.0), saturate(a_k));
}

// blood that ran down from a fresh wound (down: the rest pose's, the arms hang about that way too)
float PCS_Blood(float3 mp, float3 d, float3 a_n, float3 a_run, float a_half, float a_seed)
{
	float3 side = cross(a_n, float3(0, 0, 1));
	const float l = length(side);
	side /= max(l, 0.2);
	const float h = dot(d, side), across = dot(a_run, side);
	const float ext = max(abs(across) * a_half * 0.85, 0.25);
	const float from = abs(across) > 0.2 ? clamp(h / across, -a_half, a_half) * a_run.z : -a_half * abs(a_run.z) * 0.6;
	const float down = from - d.z;
	const float len = min(a_half, 5.0) * (0.35 + 1.8 * smoothstep(0.42, 0.78, PCS_Noise(float3(h * 1.6, a_seed, 3.3)))) + 0.4;
	// 0.9.6: a run narrows as it goes, wavers, and ends in a bead (in the game they were straight bars of one width)
	const float p = saturate(down / max(len, 0.1)), bead = exp(-pow((down - len * 0.86) / 0.22, 2.0));
	const float waver = 0.35 * (PCS_Noise(float3(d.z * 0.9, h * 0.3, a_seed + 2.0)) - 0.5);
	const float lane = smoothstep(0.53 + 0.07 * p - 0.06 * bead, 0.61 + 0.05 * p - 0.06 * bead, PCS_Noise(float3((h + waver) * 2.6 + 0.5 * PCS_Cloud(mp * 0.7), d.z * 0.12, a_seed + 7.0)) + 0.10 * smoothstep(0.7, 0.0, down));
	return lane * (1.0 - 0.35 * p + 0.25 * bead) * smoothstep(ext + 0.20, ext - 0.10, abs(h)) * smoothstep(-0.05, 0.10, down) * smoothstep(len, len * 0.86, down) * smoothstep(3.0, 2.0, abs(dot(d, a_n))) * smoothstep(0.2, 0.5, l);
}

// a strip of linen over a bandaged wound: around an arm or a leg, a pad elsewhere, held by two strips. Returns how much it hides (and
// raises io_h). 0.9.2: it was a flat sheet, as thin as paper; now thick, in turns laid one over the other, each edge throwing its
// shadow, a loose gauze weave, and the skin shadowed along its edge
float PCS_Wrap(float3 mp, float4 P, float4 A, float4 N, float4 S, inout float io_h)
{
	const float3 d = mp - P.xyz;
	const float  x = abs(P.x);
	const bool   head = P.z > 110.0, arm = !head && P.z > 57.0 && x > 15.5 + max(0.0, 92.0 - P.z) * 0.10, hand = arm && x > 27.6 && P.z < 78.0, leg = P.z < 66.0 && P.z > 8.0;
	const float3 ax = arm ? normalize(float3(sign(P.x) * 0.37, 0.0, -0.93)) : float3(0, 0, 1);
	const float  rag = 0.10 * (PCS_Noise(mp * 2.2) - 0.5) + 0.04 * (PCS_Noise(mp * 9.0) - 0.5);
	const float  u = dot(d, ax);
	float        edge;          // how far inside (negative: outside), model units
	float        along, across;  // the cloth's own axes, for its threads
	float        shade = 1.0, lift = 0.0, ridge = 0.0, gauze = 0.0;
	[branch] if ((arm && !hand) || leg)
	{
		// around the limb, in turns a little aslant: each one laid over the last, its edge a step and a shadow
		const float  wide = clamp(abs(dot(A.xyz, ax)) * min(A.w, 5.0) + 2.0, 2.4, 6.0);
		const float3 off = d - u * ax;
		const float3 e1 = normalize(cross(ax, float3(0.3, 1.0, 0.1))), e2 = cross(ax, e1);
		const float  r = length(off), arc = atan2(dot(off, e1), dot(off, e2)) * max(r, 1.0);
		edge = (wide - abs(u)) + rag;
		edge = min(edge, (dot(off, off) < (arm ? 100.0 : 260.0) ? 9.0 : -9.0));
		edge = min(edge, mp.x * P.x > 0.0 ? 9.0 : -9.0);
		if (arm)
			edge = min(edge, abs(mp.x) - 15.0);
		const float w = 1.35, k = (u + 0.16 * arc) / w, t = frac(k), turn = floor(k);
		along = arc;
		across = (k - 0.5) * w;
		lift = 0.07 * t;                                          // each turn rises over the one before
		shade = lerp(0.58, 1.0, smoothstep(0.0, 0.30, t)) * (0.95 + 0.10 * PCS_Hash(float3(turn, S.y, 1.7)));   // the shadow under its edge
		ridge = smoothstep(0.80, 1.0, t);                         // the edge itself, rolled
	}
	else
	{
		// a folded pad, its corners rounded, and two strips across it that hold it
		const float3 B = cross(N.xyz, A.xyz);
		const float2 at = float2(dot(d, A.xyz), dot(d, B));
		const float  most = head || hand ? 1.6 : 4.8;
		const float2 size = float2(min(A.w + 1.0, most), clamp(N.w + 1.8, 1.4, head || hand ? 1.3 : 3.2));
		const float2 q = abs(at) - size + 0.5;
		const float  pad = 0.5 - (length(max(q, 0.0)) + min(max(q.x, q.y), 0.0)) + 0.5 * rag;
		// the strips that hold it: two, across it, a hand past its sides, their ends frayed
		const float  sw = head || hand ? 0.40 : 0.60, reach = size.y + (head || hand ? 0.8 : 1.8);
		const float  fray = 0.35 * (PCS_Noise(float3(at.x * 7.0, at.y * 0.5, S.y)) - 0.5);
		const float  s1 = min(sw - abs(at.x - size.x * 0.55), reach + fray - abs(at.y)), s2 = min(sw - abs(at.x + size.x * 0.55), reach + fray - abs(at.y));
		const float  strip = max(s1, s2) + 0.3 * rag;
		gauze = smoothstep(-0.04, 0.04, pad) * (1.0 - smoothstep(-0.04, 0.04, strip));
		edge = max(pad, strip) - 9.0 * smoothstep(3.0, 4.0, abs(dot(d, N.xyz)));   // 0.9.29: multiplied, it came near 0 far from the pad too: its shadow ran over the whole body in grey lines
		along = at.x;
		across = at.y;
		const float onStrip = smoothstep(-0.04, 0.04, strip);
		lift = 0.10 * smoothstep(0.0, 1.2, pad) + 0.05 * onStrip;   // the pad bulges; the strips lie over it
		shade = lerp(1.0, 0.70, (1.0 - smoothstep(0.0, 0.14, abs(strip))) * smoothstep(0.0, 0.3, pad));   // a strip's edge on the pad
		ridge = smoothstep(0.35, 0.0, pad) * step(0.0, pad) * (1.0 - onStrip);   // the folded rim
	}
	// the skin along the edge, in its shadow
	const float out_ = -edge;
	if (out_ > 0.0 && out_ < 0.9)
		PCS_Tint(float3(0.72, 0.66, 0.64), 0.55 * smoothstep(0.9, 0.0, out_));
	const float in_ = smoothstep(-0.05, 0.08, edge);
	if (in_ < 0.004)
		return 0.0;
	// the weave: threads both ways, loose, some thicker; and the fluff
	const float wa = sin(along * 21.0 + 1.3 * PCS_Noise(mp * 3.0)), wb = sin(across * 21.0 + 1.3 * PCS_Noise(mp * 3.0 + 7.0));
	const float weave = 0.5 + 0.25 * wa * abs(wb) + 0.25 * wb * abs(wa), fluff = PCS_Noise(mp * 6.5);
	const float dirt = PCS_Cloud(mp * 0.5 + S.y), grime = smoothstep(0.55, 0.80, PCS_Cloud(mp * 0.9 + S.y + 5.0));
	float3      linen = lerp(float3(0.66, 0.58, 0.46), float3(0.88, 0.81, 0.68), saturate(0.30 + 0.9 * (dirt - 0.2)));
	linen = lerp(linen, float3(0.93, 0.90, 0.83), 0.65 * gauze);           // the pad: paler, softer
	linen = lerp(linen, float3(0.58, 0.50, 0.40), 0.25 * grime);           // worn, dirty here and there
	linen *= (0.86 + 0.14 * weave) * (0.94 + 0.08 * fluff) * shade * (1.0 + 0.10 * ridge);
	linen *= lerp(0.84, 1.0, smoothstep(0.0, 0.35, edge));                // thick: its border rounds off, darker
	// the blood that came through: wet and red the first day, then brown, its rim darker where it dried
	const float soak = length(float2(dot(d, A.xyz) / (min(A.w, 5.0) + 0.7), dot(d, cross(N.xyz, A.xyz)) / (N.w + 1.1))) + 0.8 * (PCS_Cloud(mp * 0.9 + 3.0) - 0.5);
	const float stain = smoothstep(1.15, 0.30, soak) * saturate(2.4 - S.x), rim = smoothstep(0.35, 0.0, abs(soak - 0.95)) * saturate(2.4 - S.x) * saturate(S.x * 3.0);
	const float3 blood = lerp(float3(0.36, 0.040, 0.030), float3(0.27, 0.115, 0.075), saturate(S.x));
	linen = lerp(linen, blood * (0.80 + 0.25 * weave), 0.88 * stain);
	linen = lerp(linen, blood * 0.65, 0.55 * rim);
	PCS_Over = lerp(PCS_Over, float4(linen, 1.0), in_);
	PCS_Gloss = lerp(PCS_Gloss, -0.6 + 0.05 * stain * saturate(1.0 - S.x), in_);   // matte; the fresh blood a little wet
	PCS_Core = max(PCS_Core, in_);
	const float thick = 0.24 * smoothstep(-0.05, 0.35, edge);
	io_h = lerp(io_h, thick + lift + 0.035 * ridge + 0.018 * weave + 0.01 * fluff, in_);
	return in_;
}

#if defined(FACEGEN) || defined(FACEGEN_RGB_TINT)
#	define PCS_SKIN
#	include "PCS/Zones.hlsli"
#	include "PCS/Torn.hlsli"
#	include "PCS/Ripped.hlsli"
#	include "PCS/More.hlsli"
#	include "PCS/Forms.hlsli"
#endif

// 0.9.12: a beast's coat (the data's header, y = 1). The blood soaks the fur around the wound and runs down it in clumped streaks
// (the model's z is up), wet and red, then dried brown-black on the scab; once it is closed the coat is parted along it, and healed,
// the hair grows back pale and thin over the scar. A wound already drawn; this only adds the coat over it
void PCS_Fur(float3 mp, float3 d, float4 A, float4 N, float4 S, float lay, float far_, float core, float a0, float a1, float a2, float a3)
{
	const float reach = clamp(A.w * 0.55, 1.0, 30.0) + 1.0 + 2.0 * N.w;
	float3      e = d;
	e.z = e.z > 0.0 ? e.z * 1.6 : e.z * 0.38;       // it runs down far more than up
	const float cloud = PCS_Cloud(mp * (0.55 / max(1.0, reach * 0.15)) + S.y + 11.0);
	const float soak = smoothstep(1.05, 0.25, length(e) / reach + 0.55 * (cloud - 0.5)) * S.z;
	// strands: fine across, long down the coat, gathered into clumps where it is wet
	const float strand = PCS_Noise(float3(mp.x * 4.2, mp.y * 4.2, mp.z * 0.55 + S.y));
	const float clump = smoothstep(0.30, 0.72, PCS_Noise(float3(mp.x * 1.3, mp.y * 1.3, mp.z * 0.22 + S.y * 2.0)));
	const float matted = soak * (0.35 + 0.40 * clump + 0.35 * strand);
	PCS_Paint(lerp(float3(0.30, 0.035, 0.028), float3(0.16, 0.025, 0.020), strand), 0.82 * matted * a0);       // wet, red
	PCS_Paint(lerp(float3(0.17, 0.065, 0.045), float3(0.10, 0.045, 0.035), strand), 0.70 * matted * a1);       // dried, brown-black
	PCS_Gloss += 0.25 * matted * a0;                                                                          // wet fur shines a little
	// parted along the wound, the coat pushed aside; then the hair grown back pale and thin
	const float parted = lay * exp(-pow(far_ / (0.5 + 1.6 * N.w), 2.0)) * (0.6 + 0.4 * strand);
	PCS_Tint(float3(0.86, 0.80, 0.78), 0.35 * parted * (a0 + a1));
	const float bald = lay * exp(-pow(far_ / (0.35 + 1.1 * N.w), 2.0)) * (0.55 + 0.45 * strand);
	PCS_Tint(float3(1.18, 1.10, 1.06), 0.55 * bald * (a2 + 0.8 * a3));
	PCS_Grey = max(PCS_Grey, 0.45 * bald * (a2 + a3));
}

// the height at this point (model units), and the colours kept for PCS_Colour
float PCS_Field(float3 mp, float a_px, float3 a_nrm)
{
	float      height = 0.0;
	const uint n = min((uint)PCSScars[0].z, 128u);
	[loop] for (uint i = 0; i < n; ++i)
	{
		const float4 P = PCSScars[1 + 4 * i];
		const float4 A = PCSScars[2 + 4 * i];
		const float4 N = PCSScars[3 + 4 * i];
		float4       S = PCSScars[4 + 4 * i];
		const bool   wrapped = S.y < 0.0;             // bandaged: its seed told as -(seed + 1), see below (0.9.8: was the kind + 32,
		S.y = wrapped ? -S.y - 1.0 : S.y;             // which left the kinds 0 to 31 only)
		const float3 d = mp - P.xyz;
		const float  kind = P.w;
		[branch] if (kind > 4.5 && kind < 20.5) {
#	if defined(PCS_SKIN)
			height += PCS_Zone(mp, a_nrm, a_px, P, A, N, S);
#	endif
			continue;
		}
		[branch] if (kind > 39.5) {                                                     // 0.9.8: More.hlsli; 100 and more (0.9.9): Forms.hlsli
#	if defined(PCS_SKIN)
			if (kind > 99.5)
				height += PCS_Forms(mp, a_px, P, A, N, S);
			else
				height += PCS_More(mp, a_px, P, A, N, S);
#	else
			PCS_Core = max(PCS_Core, smoothstep(1.15, 0.90, length(float2(dot(d, A.xyz) / max(A.w, 0.1), dot(d, cross(N.xyz, A.xyz)) / max(N.w * 2.0, 0.3)))) * S.z);
#	endif
			continue;
		}
		[branch] if (kind > 28.5 && kind < 30.5) {                                     // 0.9.14: skin torn off wide, a face torn (Ripped.hlsli)
#	if defined(PCS_SKIN)
			height += PCS_Ripped(mp, a_px, P, A, N, S);
#	else
			PCS_Core = max(PCS_Core, smoothstep(1.15, 0.90, length(float2(dot(d, A.xyz) / max(A.w, 0.1), dot(d, cross(N.xyz, A.xyz)) / max(N.w, 0.1)))) * S.z);
#	endif
			continue;
		}
		[branch] if ((kind > 21.5 && kind < 24.5) || (kind > 25.5 && kind < 28.5)) {   // 26 to 28 (0.9.7): flesh torn out, a flap, the muscle bare
#	if defined(PCS_SKIN)
			[branch] if (kind < 23.5 || kind > 25.5)
				height += PCS_Torn(mp, a_px, P, A, N, S);
#		if defined(FACEGEN)
			else if (PCS_Ear(mp, a_px, P, A, N, S))
				PCS_Gone = true;
#		endif
#	else                                             // a tattoo over torn skin
			const float2 at = float2(dot(d, A.xyz) / max(A.w, 0.1), dot(d, cross(N.xyz, A.xyz)) / max(N.w, 0.1));
			if (kind < 23.5 || kind > 25.5)
				PCS_Core = max(PCS_Core, smoothstep(1.15, 0.90, length(at)) * smoothstep(-S.w, -S.w * 0.7, dot(d, N.xyz)) * S.z);
#	endif
			continue;
		}
		const bool   bite = abs(kind - 21.0) < 0.5, split_ = kind > 24.5;
		const bool   chop = abs(kind - 1.0) < 0.5, rakes = abs(kind - 2.0) < 0.5, hole = abs(kind - 3.0) < 0.5 || bite, crush = abs(kind - 4.0) < 0.5;
		const float  reach = max(A.w * 1.5, crush ? S.w * 1.4 : 0.0) + 3.0;
		if (dot(d, d) > reach * reach + S.w * S.w)
			continue;
		const float out_ = dot(d, N.xyz);
		float       lay = smoothstep(-S.w, -S.w * 0.75, out_) * (1.0 - smoothstep(3.0, 5.0, out_)) * S.z;
		const float3 B = cross(N.xyz, A.xyz);
		float       u = dot(d, A.xyz);
		float       half_ = A.w;
		const float wob = 0.06 + 0.012 * min(A.w, 18.0);
		float       v = dot(d, B);
		const float2 flat_ = float2(u, v);
		float       seed = S.y;
		if (rakes) {                                  // four claws side by side, uneven
			const float gap = clamp(A.w * 0.26, 0.6, 1.5);
			const float lane = clamp(round(v / gap - 0.5) + 0.5, -1.5, 1.5);
			v -= lane * gap;
			lay *= max(smoothstep(0.50, 0.36, abs(v) / gap), step(1.0, abs(lane)) * step(0.0, v * lane));   // no line where two claws' halves meet
			seed += lane * 3.7;
			u += (PCS_Hash(float3(lane, S.y, 2.3)) - 0.5) * A.w * 0.35;
			half_ *= 0.68 + 0.32 * PCS_Hash(float3(lane, S.y, 6.1));
		}
		v += 2.0 * wob * (PCS_Noise(float3(u * 0.55, seed, 1.7)) - 0.5) + (chop || crush ? 1.1 : rakes ? 0.7 : 0.35) * min(N.w, 0.3) * (PCS_Noise(float3(u * 2.4, v * 2.4, seed + 5.0)) - 0.5);   // a blade cuts clean, a mace tears
		if (kind < 0.5)
			v -= 0.010 * u * u * 14.0 / max(A.w * 2.0, 14.0);
		const float r = abs(u) / max(half_, 0.1);
		const float t = hole ? 1.0 : saturate(1.0 - pow(r, chop ? 9.0 : 2.6));
		const float close_ = 1.0 - (N.w > 0.35 && !hole && !crush ? 0.62 : 0.38) * saturate((S.x - 0.6) / 2.4);   // it draws together as it heals
		const float w = hole ? close_ * N.w : close_ * N.w * sqrt(t) * (0.70 + 0.60 * PCS_Noise(float3(u * (chop ? 0.9 : 1.3), seed + 3.0, 9.1)));
		const float aa = max(a_px, 0.01);
		float       av = abs(v);
		if (hole) {                                   // a plain point: round; a broad head: three branches
			float2      at = flat_;
			if (bite)                                 // two rows of fangs: four deep, smaller ones between
				at = abs(flat_) - float2(A.w * 0.55, A.w * (0.78 - 0.10 * step(A.w * 0.28, abs(flat_.x))));
			if (bite && abs(flat_.x) < A.w * 0.28)
				at = float2(abs(abs(flat_.x) - A.w * 0.14) * 1.5, at.y * 1.5);
			const float an = atan2(at.y, at.x) + S.y;
			const float star = !bite && frac(S.y * 0.73) > 0.5 ? 0.50 + 1.35 * pow(0.5 + 0.5 * cos(3.0 * an), 5.0) : 1.0;
			av = length(at * float2(1.0, 1.2)) / star + 0.16 * (PCS_Noise(float3(flat_ * 3.0, S.y)) - 0.5);
		}
		const float core = lay * saturate((w - av) / (1.6 * aa) + 0.5) * saturate(2.0 * w / aa) * step(1e-4, t);
		// for the relief: its sides slope over a few pixels, or the light would show them as steps
		const float side = max(2.5 * aa, 0.45 * w);
		const float bed = lay * smoothstep(w + 0.5 * side, w - 0.5 * side, av) * saturate(2.0 * w / aa) * step(1e-4, t);
		const float edge = (av - w * 1.25) / (0.09 + 0.28 * w + 1.2 * aa);
		const float cut_ = step(0.01, N.w);            // a bruise alone has no wound in its middle
		const float rim = cut_ * lay * exp(-edge * edge) * sqrt(t) * (1.0 - core);
		const float far_ = length(float2(max(av - w, 0.0), hole ? 0.0 : max(abs(u) - half_, 0.0)));
		const float halo = cut_ * lay * exp(-pow(far_ / (0.40 + N.w), 2.0));
		const float grain = 0.6 * PCS_Noise(mp * 3.0) + 0.4 * PCS_Noise(mp * 6.7 + 3.1);
		const bool  open_ = N.w > 0.35 || split_;

		const float a = clamp(S.x, 0.0, 3.0);
		const float a0 = saturate(1.0 - a), a1 = saturate(1.0 - abs(a - 1.0)), a2 = saturate(1.0 - abs(a - 2.0)), a3 = saturate(a - 2.0);

		// where a blade leaves the skin: a thin tail
		const float past = (u - half_ * 0.78) / (half_ * 0.62);
		const float tail = kind < 0.5 || split_ ? lay * smoothstep(0.0, 0.12, past) * smoothstep(1.0, 0.55, past) * exp(-pow(v / (0.045 + 0.8 * aa), 2.0)) : 0.0;
		PCS_Paint(float3(0.33, 0.060, 0.048), 0.85 * tail * a0);
		PCS_Paint(float3(0.25, 0.105, 0.072), 0.75 * tail * a1);
		PCS_Tint(float3(1.03, 0.76, 0.74), 0.7 * tail * a2);
		// scraped skin along the edge: an axe's thick blade, a mace, an arrow's shaft
		const float scraped = (chop || crush || hole) && !bite ? cut_ * lay * smoothstep(0.02, 0.05, av - w) * smoothstep(hole ? 0.20 : 0.42, 0.05, av - w) * smoothstep(1.12, 0.98, hole ? 0.0 : r) * (0.45 + 0.9 * grain) : 0.0;
		PCS_Paint(float3(0.38, 0.135, 0.095), 0.62 * scraped * a0);
		PCS_Paint(float3(0.24, 0.10, 0.070), 0.55 * scraped * a1);
		// around it: blood under the skin, less and less; an axe's thick blade bruises
		const float lost = lay * cut_ * exp(-pow(far_ / (0.9 + 1.5 * N.w), 2.0)) * (0.35 + 0.9 * grain) * smoothstep(0.30, 0.62, PCS_Cloud(mp * 0.9 + S.y + 5.0));
		PCS_Tint(float3(0.96, 0.60, 0.60), max(0.75 * halo * (0.5 + grain), 0.60 * lost) * (a0 + 0.7 * a1));
		PCS_Tint(float3(1.04, 0.80, 0.79), max(halo, 0.6 * lost) * 0.40 * a2);
		if (chop)
			PCS_Tint(float3(0.70, 0.52, 0.60), lay * exp(-pow(far_ / (1.2 + 1.6 * N.w), 2.0)) * (0.5 + 0.5 * grain) * (0.75 * a0 + 0.55 * a1));
		if (crush) {                                  // the bruise: red, violet, yellow, gone; only the torn place stays
			const float bd = length(flat_) / max(S.w, 0.5) + 0.90 * (PCS_Cloud(mp * 0.42 + S.y) - 0.5);
			const float o = lay * smoothstep(1.20, 0.30, bd) * (0.62 + 0.76 * PCS_Noise(mp * 8.0));   // soft, and the grain of the skin in it
			const float blot = smoothstep(0.36, 0.64, PCS_Cloud(mp * 0.60 + 7.0 + S.y));
			// the weapon's print in it: the round face of a hammer, the flanges of a mace (two lines, pale between)
			const float bent = 0.9 * (PCS_Cloud(mp * 0.7 + S.y) - 0.5);
			const float fr = length(flat_) + bent, flange = abs(frac((flat_.x + 0.12 * flat_.y * flat_.x + bent) / 1.5) - 0.5) * 1.5;
			const float print = N.w < 0.01 || A.w < 1.9 ? 0.0 : lay * smoothstep(0.40, 0.58, PCS_Cloud(mp * 0.5 + S.y + 13.0)) * (frac(S.y * 0.71) > 0.5 ? exp(-pow((fr - 0.42 * S.w) / 0.42, 2.0)) : exp(-pow((flange - 0.36) / 0.11, 2.0)) * smoothstep(0.50, 0.34, fr / S.w) * smoothstep(1.9, 1.1, abs(flat_.y))) * (0.45 + 0.8 * blot);
			PCS_Blue *= lerp(1.0, float3(0.62, 0.36, 0.42), saturate(0.60 * print) * (a0 + 0.8 * a1));
			PCS_Blue *= lerp(1.0, float3(0.80, 0.52, 0.56), saturate(o * (0.55 + 0.40 * blot) * a0));
			PCS_Blue *= lerp(1.0, float3(0.60, 0.50, 0.68), saturate(o * (0.50 + 0.45 * blot) * a1));
			PCS_Tint(float3(0.90, 0.86, 0.54), o * (0.35 + 0.35 * blot) * a2);
			// 0.9.3: it swells. Up within hours, down in a day or two, as the bruise turns violet: on the skull a lump, round and high; on
			// the face puffed (an eye half shut, a cheek); on the body broad and soft. The skin over it tight: red, and it shines
			const bool  onHead = P.z > 110.0;
			const float when = smoothstep(0.0, 0.06, S.x) * (1.0 - smoothstep(0.30, 1.05, S.x));
			const float sR = onHead ? clamp(S.w * 0.60, 0.9, 2.3) : max(S.w * 0.85, 1.5);
			const float sr = length(flat_) / sR + 0.22 * (PCS_Cloud(mp * 0.8 + S.y + 29.0) - 0.5);
			const float dome = onHead ? exp(-2.0 * sr * sr) : pow(saturate(1.0 - sr * sr), 1.6);
			const float tall = onHead ? 1.00 + 0.18 * sR : 0.25 + 0.08 * S.w;   // a fist's is small, a hammer's large
			const float swell = dome * when * lay;
			height += tall * swell + 0.04 * lay * smoothstep(1.20, 0.30, bd) * a0;
			PCS_Tint(float3(1.0, 0.78, 0.78), 0.40 * swell);                                         // red, tight
			PCS_Blue *= lerp(1.0, float3(0.80, 0.58, 0.64), 0.40 * swell * smoothstep(0.5, 0.0, sr));   // darker on its top
			PCS_Gloss += 0.22 * swell;
		}
		// fresh: the blood that ran, smeared around, then open flesh, dark at the bottom, its cut edge paler
		[branch] if (a0 > 0.02 && N.w > 0.05)
		{
			const float wet = crush || wrapped ? 0.0 : PCS_Blood(mp, d, N.xyz, A.xyz, rakes ? A.w * 0.7 : A.w, S.y) * S.z;
			const float smear = lay * exp(-pow(far_ / (0.25 + 0.9 * N.w), 2.0)) * smoothstep(0.46, 0.66, PCS_Cloud(mp * 1.3 + S.y));
			PCS_Paint(lerp(lerp(float3(0.33, 0.035, 0.030), float3(0.15, 0.022, 0.018), grain), float3(0.20, 0.028, 0.022), saturate(S.x * 2.5)), max(0.80 * wet, 0.66 * smear) * a0);   // a thin film, darker as it dries
		}
		PCS_Paint(lerp(float3(0.34, 0.052, 0.042), float3(0.22, 0.026, 0.024), smoothstep(0.35, 0.65, grain)), core * a0);
		const float deep = core * smoothstep(w * 0.80, w * (open_ ? 0.25 : 0.0), av);
		// 0.9.18: the bottom of the cut a dark, wet red, not black (15/12: "black things in the wounds", bluish under the game's light)
		PCS_Paint(lerp(float3(0.27, 0.040, 0.034), float3(0.19, 0.027, 0.024), grain), (open_ ? 0.88 : 0.55) * deep * a0);
		if (open_)
			PCS_Paint(float3(0.56, 0.27, 0.22), 0.45 * core * exp(-pow((av - w * 0.93) / (0.06 + 0.6 * aa), 2.0)) * a0);
#	if defined(PCS_SKIN)
		[branch] if (open_ && a0 > 0.02 && core > 0.01 && !crush) {                   // deep enough: the yellow fat under the skin, in its walls
			const float3 fat = PCS_Cells(mp * 3.4 + S.y);
			PCS_Paint(float3(0.62, 0.45, 0.25), 0.55 * core * smoothstep(0.42, 0.24, fat.x) * smoothstep(0.35, 0.55, av / max(w, 0.05)) * smoothstep(1.0, 0.88, av / max(w, 0.05)) * a0);
		}
#	endif
		if (crush) {                                  // a tear, not a cut: threads of skin still cross it
			const float thread = smoothstep(0.66, 0.78, PCS_Noise(float3(u * 3.6 + 0.8 * v, S.y, 21.0))) * core;
			PCS_Paint(float3(0.50, 0.215, 0.170), 0.85 * thread * a0);
			height += 0.16 * thread * a0;
		}
		height += a0 * (-min(0.30, 0.9 * N.w) * bed - 0.22 * deep + 0.06 * rim);
		PCS_Gloss += core * a0 * 0.30 * smoothstep(0.55, 0.75, grain) - 0.5 * deep * a0;   // wet in small spots only: in the game a whole wet cut shone white
		// scab
		PCS_Paint(float3(0.29, 0.125, 0.086), core * a1 * (0.75 + 0.25 * grain));
		height += a1 * (0.10 * bed * (0.4 + grain) + 0.03 * rim) * saturate(N.w * 5.0);
		// pink, then pale: told from the skin, so that it fits every race
		PCS_Tint(float3(1.01, 0.69, 0.66), core * (0.45 + 0.55 * grain) * a2);
		PCS_Tint(float3(0.86, 0.78, 0.76), rim * 0.50 * a2);
		PCS_Tint(float3(1.23, 1.205, 1.185), core * 0.72 * a3);
		PCS_Tint(float3(0.84, 0.80, 0.78), rim * 0.45 * a3);
		height += bed * (0.07 * a2 + 0.04 * a3) - rim * 0.03 * a3;
		PCS_Gloss += core * (0.07 * a2 + 0.06 * a3);
		// a wide one closed under strain: faint folds across it
		if (open_) {
			const float f = pow(abs(sin(u * 1.6 + 4.0 * PCS_Noise(float3(u * 0.7, v, S.y)))), 5.0) * lay * exp(-pow(far_ / 0.5, 2.0)) * saturate(a2 + a3);
			PCS_Tint(float3(0.86, 0.78, 0.76), 0.35 * f);
			height -= 0.03 * f;
		}
		[branch] if (PCSScars[0].y > 0.5)
			PCS_Fur(mp, d, A, N, S, lay, far_, core, a0, a1, a2, a3);
		PCS_Core = max(PCS_Core, core);
	}
	// the bandages, over everything
	[loop] for (uint j = 0; j < n; ++j)
		[branch] if (PCSScars[4 + 4 * j].y < 0.0)
		{
			float4 S = PCSScars[4 + 4 * j];
			S.y = -S.y - 1.0;
			PCS_Wrap(mp, PCSScars[1 + 4 * j], PCSScars[2 + 4 * j], PCSScars[3 + 4 * j], S, height);
		}
	return height;
}

#endif  // PCS_FIELD_HLSLI
