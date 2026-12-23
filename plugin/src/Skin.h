// Procedural Combat Scars - where a scar sits on a skin, and how it follows it. No game code: tools\skin_test compiles this file.
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Everything is in the mesh's rest pose, which the bodies (game, 3BA, HIMBO, UBE), their hands, their feet and the first person's
// arms share. A scar is tied to a TRIANGLE of the skin it was made on (its three vertices and the place between them): OBody,
// RaceMenu and the weight move the vertices without changing their order, so the scar follows, as a tattoo does. On another skin
// (the hand's, an armour's, the first person's, another body) it is laid on the nearest place that faces the same way.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace PCS::Skin
{
	struct V3
	{
		float x = 0, y = 0, z = 0;
		constexpr V3 operator+(const V3& o) const { return { x + o.x, y + o.y, z + o.z }; }
		constexpr V3 operator-(const V3& o) const { return { x - o.x, y - o.y, z - o.z }; }
		constexpr V3 operator*(float s) const { return { x * s, y * s, z * s }; }
	};
	inline float Dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
	inline V3    Cross(const V3& a, const V3& b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
	inline float Len(const V3& a) { return std::sqrt(Dot(a, a)); }
	inline V3    Unit(const V3& a)
	{
		const float l = Len(a);
		return l > 1e-8f ? a * (1.0f / l) : V3{ 0, 0, 0 };
	}
	inline bool Sane(const V3& a) { return std::fabs(a.x) < 2000.0f && std::fabs(a.y) < 2000.0f && std::fabs(a.z) < 2000.0f; }

	struct Mesh
	{
		std::string                               name;
		std::vector<V3>                           pos;
		std::vector<std::array<std::uint16_t, 3>> tris;
		std::vector<float>                        uv;  // two a vertex: where it is on the skin's texture (empty: not known)
		V3                                        lift;  // ENB edition 0.2.4: added to `pos` by Lift (below); its bones know the vertices without it
		// the same skin, however shaped: its count of vertices and of triangles
		std::uint64_t Kind() const { return (static_cast<std::uint64_t>(pos.size()) << 32) | tris.size(); }
	};

	// ENB edition 0.2.4: the game's own bodies, hands, feet and armours tell their vertices from the neck (feet at z -120, neck at 0),
	// where 3BA, HIMBO and UBE tell them from the ground (feet at 0, neck at 120). Everything here (the parts of the body, the bandages,
	// the spells' zones, the test places) counts from the ground. The shift is the one in the game's files (NiSkinData's transform)
	inline constexpr V3    kFromNeck{ 0.0f, -1.5475f, 120.3436f };
	// A head is told from its own bone in the game, whatever the body (-11 to 11), and from the ground it is at 109 to 132
	inline constexpr float kBelow = -3.0f, kHeadBelow = 60.0f;  // no body's skin, no head told from the ground is that low
	// not for a beast
	inline void Lift(Mesh& io, bool a_head)
	{
		double sum = 0;
		for (auto& p : io.pos)
			sum += p.z;
		if (io.pos.empty() || sum / static_cast<double>(io.pos.size()) > (a_head ? kHeadBelow : kBelow))
			return;
		for (auto& p : io.pos)
			p = p + kFromNeck;
		io.lift = kFromNeck;
	}

	inline constexpr float kNotTold = -1e6f;  // a save of the 0.1

	struct Mark  // what is kept in the save
	{
		std::uint64_t                kind = 0;       // Mesh::Kind of the skin it was made on
		std::array<std::uint16_t, 3> v{};            // its triangle
		std::array<float, 3>         w{};            // the place in it
		std::array<std::uint16_t, 2> ends{};         // two vertices of the skin, before and after it: the way it runs and how much it
		float                        span = 0;       // stretches are told by them (one small triangle turns and stretches too much)
		std::array<float, 2>         turn{};         // from the way between these two to its own: cosine, sine, around `face`
		V3                           at, way, face;  // the same in the rest pose, as last seen (for another skin)
		float                        half = 3, wide = 0.2f, deep = 3, age = 0, seed = 0, strength = 1;
		std::uint32_t                chop = 0;  // its shape: Rules::Shape (0 a blade's, 1 an axe's, 2 claws, 3 an arrow's, 4 a mace's)
		std::uint32_t                id = 0;
		std::uint32_t                place = 0;  // 1 + which of the test places (its name in the menu); 0: a blow's
		// version 2 of the save
		std::uint32_t                level = 2, fate = 0;  // Rules::Level, Rules::Fate
		std::int32_t                 weapon = -1;          // Rules::Weapon
		// version 3: a spell's zone (Magic.h). For it `half` is the radius, `wide` how strong, `deep` its reach + 8 x what was covered
		V3                           from{ 0, 1, 0 };      // the side it came from (rest pose)
		std::int32_t                 family = -1;          // Magic::Family
		std::uint32_t                head = 0;             // 1: on the head (its rest pose may be told elsewhere than the body's)
		// version 4: care
		float                        rate = 1;             // a bandaged one heals faster
		float                        care = 0;             // how much of it balms have taken away: 1 is all
		float                        cared = kNotTold;     // the day of the last balm
		float                        born = kNotTold;      // the day of the game it was made (before the first day for an old one)
		// 0.9.34
		std::uint32_t                eased = 0;            // 1: its bandage took one degree off; off while still open, it comes back
		// 0.9.41 (save: Story): what made it, as the menu tells it. Names cut to fit, UTF-8, ended by a 0; empty: not known (a mark of before)
		std::array<char, 40>         by{}, with{}, where{};  // who struck, with what, in what place
		std::array<char, 32>         when{};               // the day of the game, as its calendar says it
		std::uint32_t                cause = 0;            // Cause bits: what weakens a werewolf's healing of it
		float                        wrapped = kNotTold;   // 0.9.41: the day its bandage was put on (Rules::Soiled)
		// not saved: worked out as it heals
		float                        soiled = 0;           // 0.9.41: how dirty its bandage is, 0 clean to 3 foul
		enum Cause : std::uint32_t { kSilver = 1, kWashed = 2 };  // kWashed: the blood that ran from it washed off (water, rain, a bath)
	};
	// a name into one of those, cut on a whole character
	template <std::size_t N>
	inline void Name(std::array<char, N>& o, std::string_view a_text)
	{
		o.fill(0);
		std::size_t n = (std::min)(a_text.size(), N - 1);
		while (n > 0 && n < a_text.size() && (static_cast<unsigned char>(a_text[n]) & 0xC0) == 0x80)
			--n;  // not in the middle of a character
		std::memcpy(o.data(), a_text.data(), n);
	}
	template <std::size_t N>
	inline std::string Said(const std::array<char, N>& a) { return std::string(a.data(), strnlen(a.data(), N)); }

	struct Placed  // what the shader needs
	{
		V3    at, way, face;
		float half = 0, wide = 0;
	};

	struct Found
	{
		int                  tri = -1;
		std::array<float, 3> w{};
		V3                   at;
		float                dist = std::numeric_limits<float>::max();
	};

	inline V3 TriNormal(const Mesh& m, const std::array<std::uint16_t, 3>& t)
	{
		return Cross(m.pos[t[1]] - m.pos[t[0]], m.pos[t[2]] - m.pos[t[0]]);  // its length: twice the surface
	}

	// the nearest place on one triangle
	inline std::array<float, 3> Nearest(const V3& p, const V3& a, const V3& b, const V3& c)
	{
		const V3    ab = b - a, ac = c - a, ap = p - a;
		const float d1 = Dot(ab, ap), d2 = Dot(ac, ap);
		if (d1 <= 0 && d2 <= 0)
			return { 1, 0, 0 };
		const V3    bp = p - b;
		const float d3 = Dot(ab, bp), d4 = Dot(ac, bp);
		if (d3 >= 0 && d4 <= d3)
			return { 0, 1, 0 };
		const float vc = d1 * d4 - d3 * d2;
		if (vc <= 0 && d1 >= 0 && d3 <= 0) {
			const float v = d1 / (d1 - d3);
			return { 1 - v, v, 0 };
		}
		const V3    cp = p - c;
		const float d5 = Dot(ab, cp), d6 = Dot(ac, cp);
		if (d6 >= 0 && d5 <= d6)
			return { 0, 0, 1 };
		const float vb = d5 * d2 - d1 * d6;
		if (vb <= 0 && d2 >= 0 && d6 <= 0) {
			const float w = d2 / (d2 - d6);
			return { 1 - w, 0, w };
		}
		const float va = d3 * d6 - d5 * d4;
		if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) {
			const float w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
			return { 0, 1 - w, w };
		}
		const float s = va + vb + vc;
		if (std::fabs(s) < 1e-12f)
			return { 1, 0, 0 };
		return { va / s, vb / s, vc / s };
	}

	// the place of the skin nearest to a_p, facing a_face (zero: any way), at most a_max away
	inline Found Closest(const Mesh& m, const V3& a_p, const V3& a_face, float a_max)
	{
		Found f;
		f.dist = a_max;
		const bool ask = Dot(a_face, a_face) > 0.01f;
		for (std::size_t i = 0; i < m.tris.size(); ++i) {
			const auto& t = m.tris[i];
			const V3 &  a = m.pos[t[0]], &b = m.pos[t[1]], &c = m.pos[t[2]];
			if ((std::min)({ a.x, b.x, c.x }) - a_p.x > f.dist || a_p.x - (std::max)({ a.x, b.x, c.x }) > f.dist ||
				(std::min)({ a.y, b.y, c.y }) - a_p.y > f.dist || a_p.y - (std::max)({ a.y, b.y, c.y }) > f.dist ||
				(std::min)({ a.z, b.z, c.z }) - a_p.z > f.dist || a_p.z - (std::max)({ a.z, b.z, c.z }) > f.dist)
				continue;
			if (ask && Dot(Unit(TriNormal(m, t)), a_face) < 0.2f)
				continue;
			const auto  w = Nearest(a_p, a, b, c);
			const V3    q = a * w[0] + b * w[1] + c * w[2];
			const float d = Len(q - a_p);
			if (d < f.dist)
				f = { static_cast<int>(i), w, q, d };
		}
		return f;
	}

	// the first place a ray meets, coming from outside
	inline Found Ray(const Mesh& m, const V3& a_from, const V3& a_dir)
	{
		Found f;
		for (std::size_t i = 0; i < m.tris.size(); ++i) {
			const auto& t = m.tris[i];
			const V3    e1 = m.pos[t[1]] - m.pos[t[0]], e2 = m.pos[t[2]] - m.pos[t[0]], h = Cross(a_dir, e2);
			const float det = Dot(e1, h);
			if (std::fabs(det) < 1e-10f)
				continue;
			const V3    s = a_from - m.pos[t[0]];
			const float u = Dot(s, h) / det;
			if (u < 0 || u > 1)
				continue;
			const V3    q = Cross(s, e1);
			const float v = Dot(a_dir, q) / det;
			if (v < 0 || u + v > 1)
				continue;
			const float d = Dot(e2, q) / det;
			if (d > 0 && d < f.dist)
				f = { static_cast<int>(i), { 1 - u - v, u, v }, a_from + a_dir * d, d };
		}
		return f;
	}

	// the way the skin faces around a place: the mean over a_r units, so that a small bump does not tilt a long cut
	inline V3 Facing(const Mesh& m, const V3& a_at, const V3& a_near, float a_r)
	{
		V3 sum;
		for (const auto& t : m.tris) {
			const V3 c = (m.pos[t[0]] + m.pos[t[1]] + m.pos[t[2]]) * (1.0f / 3.0f) - a_at;
			if (std::fabs(c.x) > a_r || std::fabs(c.y) > a_r || std::fabs(c.z) > a_r || Dot(c, c) > a_r * a_r)
				continue;
			const V3 n = TriNormal(m, t);
			if (Dot(Unit(n), a_near) > 0.1f)
				sum = sum + n;
		}
		const V3 r = Unit(sum);
		return Dot(r, r) > 0.5f ? r : a_near;
	}
	inline float FacingReach(float a_half) { return std::clamp(a_half * 0.6f, 1.0f, 7.0f); }

	// ties a_mark (its sizes set) to the place a_f of a_m; a_way: about the way it runs
	inline bool Tie(const Mesh& m, const Found& a_f, const V3& a_way, Mark& io_mark)
	{
		if (a_f.tri < 0)
			return false;
		const auto& t = m.tris[a_f.tri];
		const V3    n = Unit(TriNormal(m, t));
		if (Dot(n, n) < 0.5f)
			return false;
		const V3 face = Facing(m, a_f.at, n, FacingReach(io_mark.half));
		V3       way = Unit(a_way - face * Dot(a_way, face));
		if (Dot(way, way) < 0.5f)
			way = Unit(Cross(face, std::fabs(face.z) < 0.9f ? V3{ 0, 0, 1 } : V3{ 1, 0, 0 }));
		// the two vertices: near its line, a little way off on each side, facing about the same way
		const V3             across = Cross(face, way);
		std::array<float, 2> best{ 1e9f, 1e9f };
		float                reach = std::clamp(io_mark.half * 0.8f, 1.2f, 5.0f);
		for (int more = 0; more < 4 && (best[0] > 1e8f || best[1] > 1e8f); ++more, reach *= 1.6f) {  // wide triangles: look further
			best = { 1e9f, 1e9f };
			for (std::size_t i = 0; i < m.pos.size(); ++i) {
				const V3    d = m.pos[i] - a_f.at;
				const float u = Dot(d, way), v = Dot(d, across), o = Dot(d, face);
				const int   k = u > 0 ? 1 : 0;
				if (std::fabs(u) < reach * 0.4f || std::fabs(u) > reach * 1.8f || std::fabs(v) > std::fabs(u) * 0.6f || std::fabs(o) > reach)
					continue;
				const float cost = std::fabs(std::fabs(u) - reach) + 1.5f * std::fabs(v) + 0.7f * std::fabs(o);
				if (cost < best[k]) {
					best[k] = cost;
					io_mark.ends[k] = static_cast<std::uint16_t>(i);
				}
			}
		}
		if (best[0] > 1e8f || best[1] > 1e8f) {  // the edge of a skin (a wrist, a neck): its own triangle's longest side
			float longest = 0;
			for (int k = 0; k < 3; ++k)
				if (const float l = Len(m.pos[t[k]] - m.pos[t[(k + 1) % 3]]); l > longest) {
					longest = l;
					io_mark.ends = { t[k], t[(k + 1) % 3] };
				}
		}
		const V3 line = m.pos[io_mark.ends[1]] - m.pos[io_mark.ends[0]];
		const V3 flat = Unit(line - face * Dot(line, face));
		io_mark.span = Len(line);
		io_mark.turn = { Dot(way, flat), Dot(way, Cross(face, flat)) };
		if (io_mark.span < 0.1f || Dot(flat, flat) < 0.5f)
			return false;
		io_mark.kind = m.Kind();
		io_mark.v = t;
		io_mark.w = a_f.w;
		io_mark.at = a_f.at;
		io_mark.way = way;
		io_mark.face = face;
		return true;
	}

	// a way told on a triangle of one shape of the mesh (the body as it stands in the world), told on the same one of another (at rest)
	inline V3 Carry(const Mesh& a_from, const Mesh& a_to, int a_tri, const V3& a_v)
	{
		const auto& t = a_from.tris[a_tri];
		const V3    e1 = a_from.pos[t[1]] - a_from.pos[t[0]], e2 = a_from.pos[t[2]] - a_from.pos[t[0]];
		const float a = Dot(e1, e1), b = Dot(e1, e2), c = Dot(e2, e2), d1 = Dot(a_v, e1), d2 = Dot(a_v, e2), det = a * c - b * b;
		if (det < 1e-12f)
			return {};
		return Unit((a_to.pos[t[1]] - a_to.pos[t[0]]) * ((d1 * c - d2 * b) / det) + (a_to.pos[t[2]] - a_to.pos[t[0]]) * ((d2 * a - d1 * b) / det));
	}

	// a place at random, by the surface, on the side a_toward is (a_roll, a_roll2: 0..1)
	// a_in: only where it says so (middle, normal of the triangle)
	// 0.9.48: the shares worked out once for several draws (a blow asked them up to 24 times, two or three passes each)
	class Scatterer
	{
	public:
		template <class F>
		Scatterer(const Mesh& a_mesh, const V3& a_toward, F&& a_in) :
			m(&a_mesh), share(a_mesh.tris.size())
		{
			for (std::size_t i = 0; i < share.size(); ++i) {
				const auto& t = m->tris[i];
				const V3    n = TriNormal(*m, t);
				const float s = Dot(n, a_toward) - 0.25f * Len(n);
				share[i] = s > 0.0f && a_in((m->pos[t[0]] + m->pos[t[1]] + m->pos[t[2]]) * (1.0f / 3.0f), n) ? s : 0.0f;
				all += share[i];
			}
		}
		Found Draw(float a_roll, float a_roll2) const
		{
			float at = a_roll * all;
			for (std::size_t i = 0; i < share.size(); ++i)
				if ((at -= share[i]) <= 0 && share[i] > 0) {
					Found       f;
					const auto& t = m->tris[i];
					f.tri = static_cast<int>(i);
					f.w = { 0.5f, 0.5f * a_roll2, 0.5f * (1 - a_roll2) };
					f.at = m->pos[t[0]] * f.w[0] + m->pos[t[1]] * f.w[1] + m->pos[t[2]] * f.w[2];
					f.dist = 0;
					return f;
				}
			return {};
		}

	private:
		const Mesh*        m;
		std::vector<float> share;
		float              all = 0;
	};
	template <class F>
	inline Found ScatterIn(const Mesh& m, const V3& a_toward, float a_roll, float a_roll2, F&& a_in)
	{
		return Scatterer(m, a_toward, a_in).Draw(a_roll, a_roll2);
	}

	// the skin a mark is to be tied to instead of its own: none while a skin of its own kind is among a_skins, else the largest one larger
	// than its own that has it. 0.9.48: its own is looked for first: asking every skin for each took about 11 of the 17 ms of a blow (a log)
	inline const Mesh* Better(const std::vector<const Mesh*>& a_skins, const Mark& m)
	{
		for (auto* s : a_skins)
			if (s->Kind() == m.kind)
				return nullptr;
		const Mesh* best = nullptr;
		for (auto* s : a_skins)
			if (s->pos.size() > (m.kind >> 32) && (!best || s->pos.size() > best->pos.size()) && Closest(*s, m.at, m.face, 1.2f).tri >= 0)
				best = s;
		return best;
	}

	inline Found Scatter(const Mesh& m, const V3& a_toward, float a_roll, float a_roll2)
	{
		return ScatterIn(m, a_toward, a_roll, a_roll2, [](const V3&, const V3&) { return true; });
	}

	// the rim of an ear of a head: the place that stands out most on that side (a_side: -1, 1), above the jaw. tri -1: none
	inline Found Ear(const Mesh& m, int a_side)
	{
		float lo = 1e9f, hi = -1e9f, out = 0;
		for (const auto& p : m.pos) {
			lo = (std::min)(lo, p.z);
			hi = (std::max)(hi, p.z);
		}
		// the neck may be as wide as the ears: only between a third and three quarters of the height
		const float from = lo + 0.42f * (hi - lo), to = lo + 0.80f * (hi - lo);
		std::size_t best = m.pos.size();
		for (std::size_t i = 0; i < m.pos.size(); ++i)
			if (const auto& p = m.pos[i]; p.z > from && p.z < to && p.x * a_side > out) {
				out = p.x * a_side;
				best = i;
			}
		Found f;
		if (best == m.pos.size())
			return f;
		for (std::size_t i = 0; i < m.tris.size(); ++i)
			for (int k = 0; k < 3; ++k)
				if (m.tris[i][k] == best && Dot(Unit(TriNormal(m, m.tris[i])), { static_cast<float>(a_side), 0, 0 }) > 0.1f) {
					f.tri = static_cast<int>(i);
					f.w = { 0.1f, 0.1f, 0.1f };
					f.w[k] = 0.8f;
					const auto& t = m.tris[i];
					f.at = m.pos[t[0]] * f.w[0] + m.pos[t[1]] * f.w[1] + m.pos[t[2]] * f.w[2];
					f.dist = 0;
					return f;
				}
		return f;
	}

	// where the mark is now on a_m. On the skin it was made on: exactly, whatever the body's shape (its at, way, face are brought up
	// to date). On another: the nearest place. False: not on this one
	// a_follow: false, the mark is only read: two skins of the same kind but shaped apart (a foot and its tattoo) would pull it to and fro
	inline bool Place(const Mesh& m, Mark& io_mark, Placed& o_to, bool a_follow = true)
	{
		const bool own = m.Kind() == io_mark.kind && io_mark.v[0] < m.pos.size() && io_mark.v[1] < m.pos.size() && io_mark.v[2] < m.pos.size() &&
		                 io_mark.ends[0] < m.pos.size() && io_mark.ends[1] < m.pos.size() && io_mark.span > 0.1f;
		if (own) {
			const V3 &a = m.pos[io_mark.v[0]], &b = m.pos[io_mark.v[1]], &c = m.pos[io_mark.v[2]];
			const V3  n = Unit(Cross(b - a, c - a));
			if (Dot(n, n) > 0.5f) {
				const V3 at = a * io_mark.w[0] + b * io_mark.w[1] + c * io_mark.w[2];
				const V3 face = Facing(m, at, n, FacingReach(io_mark.half));
				const V3 line = m.pos[io_mark.ends[1]] - m.pos[io_mark.ends[0]];
				const V3 flat = Unit(line - face * Dot(line, face));
				const V3 way = Unit(flat * io_mark.turn[0] + Cross(face, flat) * io_mark.turn[1]);
				if (Dot(way, way) > 0.5f) {
					const float s = std::clamp(Len(line) / io_mark.span, 0.75f, 1.45f);  // it stretches with the skin, within reason
					if (a_follow) {
						io_mark.at = at;
						io_mark.way = way;
						io_mark.face = face;
					}
					o_to = { at, way, face, io_mark.half * s, io_mark.wide * (0.5f + 0.5f * s) };
					return true;
				}
			}
		}
		// another skin: the hand next to the arm, the body of an armour, the first person's arms, another body
		const auto f = Closest(m, io_mark.at, io_mark.face, 1.6f);
		if (f.tri >= 0) {
			const V3 n = Unit(TriNormal(m, m.tris[f.tri]));
			const V3 face = Facing(m, f.at, n, FacingReach(io_mark.half));
			const V3 way = Unit(io_mark.way - face * Dot(io_mark.way, face));
			if (Dot(way, way) > 0.5f) {
				o_to = { f.at, way, face, io_mark.half, io_mark.wide };
				return true;
			}
		}
		// a long cut whose middle is elsewhere but whose end comes here: the same plane
		const V3 across = Cross(io_mark.face, io_mark.way);
		for (const V3& p : m.pos) {
			const V3    d = p - io_mark.at;
			const float out = Dot(d, io_mark.face);
			if (std::fabs(Dot(d, io_mark.way)) < io_mark.half && std::fabs(Dot(d, across)) < 1.5f && out > -io_mark.deep && out < 4.0f) {
				o_to = { io_mark.at, io_mark.way, io_mark.face, io_mark.half, io_mark.wide };
				return true;
			}
		}
		return false;
	}
}
