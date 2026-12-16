// Procedural Combat Scars - two drawings worked out once, when the game starts (t125): ferns of lightning, the cracks of a burnt skin.
// No game code. Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A Lichtenberg figure is a tree: a few strong limbs out of a dense heart, each edged with short barbs (the photographs of
// PMC6400646 and PMC8226253 were looked at, none is used). It is grown here, branch by branch; noise only ever gave a web of threads.
#pragma once

#include "NoiseCore.h"

#include <algorithm>

namespace PCS::Fern
{
	inline constexpr int kSide = 1024, kMips = 6, kCell = kSide / 2;  // four ferns, two by two

	struct Texture
	{
		std::vector<std::uint8_t> level[kMips];  // RGBA: the branches, their blur, how far from the heart, the cracks
	};

	struct Random
	{
		std::uint32_t s;
		float         operator()()
		{
			s = s * 1664525u + 1013904223u;
			std::uint32_t h = s ^ (s >> 16);
			h *= 2246822519u;
			h ^= h >> 13;
			return static_cast<float>(h & 0xFFFFFF) / 16777216.0f;
		}
	};

	struct Canvas
	{
		std::vector<float> on = std::vector<float>(static_cast<std::size_t>(kCell) * kCell), far_ = on;

		void Dab(float x, float y, float r, float k, float f)
		{
			const int x0 = (std::max)(0, static_cast<int>(x - r - 1.5f)), x1 = (std::min)(kCell - 1, static_cast<int>(x + r + 2.5f));
			const int y0 = (std::max)(0, static_cast<int>(y - r - 1.5f)), y1 = (std::min)(kCell - 1, static_cast<int>(y + r + 2.5f));
			for (int j = y0; j <= y1; ++j)
				for (int i = x0; i <= x1; ++i) {
					const float d = std::sqrt((i - x) * (i - x) + (j - y) * (j - y));
					const float a = std::clamp((r - d) / (0.35f * r + 1.0f) + 0.5f, 0.0f, 1.0f) * k;
					auto&       at = on[static_cast<std::size_t>(j) * kCell + i];
					if (a > at) {
						at = a;
						far_[static_cast<std::size_t>(j) * kCell + i] = f;
					}
				}
		}
	};

	// one branch, and what grows on it; a_f: how far from the heart it starts, 0 to 1
	inline void Grow(Canvas& c, Random& u, float x, float y, float a_dir, float a_len, float a_wide, int a_depth, float a_f)
	{
		float       dir = a_dir, turn = 0, next = a_len * (0.06f + 0.06f * u());
		const float step = (std::max)(0.8f, a_wide * 0.4f);
		int         side = u() < 0.5f ? 1 : -1;
		for (float l = 0; l < a_len; l += step) {
			const float t = l / a_len;
			turn = 0.86f * turn + (u() - 0.5f) * 0.16f;
			dir += turn * step * 0.10f + (a_dir - dir) * 0.012f * step;
			x += std::cos(dir) * step;
			y += std::sin(dir) * step;
			const float f = (std::min)(1.0f, a_f + t * a_len / (kCell * 0.5f));
			c.Dab(x, y, a_wide * (1.0f - 0.78f * t) * (0.80f + 0.45f * u()), (1.0f - 0.45f * t) * (0.82f + 0.18f * u()), f);
			if (a_depth > 0 && l > next) {
				const float left = 1.0f - t, open = 0.55f + 0.55f * u();
				const bool  limb = a_depth > 1 && u() < 0.30f;
				Grow(c, u, x, y, dir + side * open, (limb ? a_len * (0.30f + 0.30f * u()) : a_len * (0.09f + 0.13f * u())) * (0.35f + 0.65f * left), a_wide * (limb ? 0.62f : 0.42f) * (0.5f + 0.5f * left), limb ? a_depth - 1 : a_depth - 2, f);
				side = -side;
				next = l + a_len * (a_depth > 1 ? 0.022f + 0.030f * u() : 0.05f + 0.06f * u());
			}
		}
	}

	inline void Blur(std::vector<float>& io, int r)
	{
		std::vector<float> t(io.size());
		for (int pass = 0; pass < 4; ++pass) {  // twice each way
			for (int j = 0; j < kCell; ++j) {
				float sum = 0;
				for (int i = -r; i < kCell; ++i) {
					if (i + r < kCell)
						sum += io[static_cast<std::size_t>(j) * kCell + i + r];
					if (i - r - 1 >= 0)
						sum -= io[static_cast<std::size_t>(j) * kCell + i - r - 1];
					if (i >= 0)
						t[static_cast<std::size_t>(i) * kCell + j] = sum / (2 * r + 1);  // turned: the next pass goes the other way
				}
			}
			io.swap(t);
		}
	}

	// the cracks of a crust: plates of two sizes, bent; repeats every kCell texels. 1: in a crack
	inline float Cracks(float x, float y)
	{
		const float bx = x + 0.55f * (Noise::Value(x * 2, y * 2, 0.5f, 16, 31) - 0.5f) + 0.22f * (Noise::Value(x * 5, y * 5, 0.5f, 40, 32) - 0.5f);
		const float by = y + 0.55f * (Noise::Value(x * 2, y * 2, 0.5f, 16, 33) - 0.5f) + 0.22f * (Noise::Value(x * 5, y * 5, 0.5f, 40, 34) - 0.5f);
		const auto  net = [&](float a_x, float a_y, int a_cells, int a_s) {
			const int i = static_cast<int>(std::floor(a_x)), j = static_cast<int>(std::floor(a_y));
			float     d1 = 9, d2 = 9;
			for (int b = -1; b <= 1; ++b)
				for (int a = -1; a <= 1; ++a) {
					const int   u = ((i + a) % a_cells + a_cells) % a_cells, v = ((j + b) % a_cells + a_cells) % a_cells;
					const float dx = i + a + 0.1f + 0.8f * Noise::Hash(u, v, 0, a_s) - a_x, dy = j + b + 0.1f + 0.8f * Noise::Hash(u, v, 1, a_s) - a_y, d = std::sqrt(dx * dx + dy * dy);
					if (d < d1) {
						d2 = d1;
						d1 = d;
					} else if (d < d2)
						d2 = d;
				}
			return d2 - d1;
		};
		const float wide = 0.5f + 0.9f * Noise::Value(x * 1.0f, y * 1.0f, 2.5f, 8, 35);
		const float big = std::clamp(1.0f - net(bx, by, 8, 41) / (0.17f * wide), 0.0f, 1.0f);
		const float fine = std::clamp(1.0f - net(bx * 3, by * 3, 24, 42) / (0.16f * wide), 0.0f, 1.0f);
		return (std::max)(big, 0.55f * fine * (wide > 0.85f ? 1.0f : 0.4f));
	}

	inline Texture Make()
	{
		Texture t;
		t.level[0].resize(static_cast<std::size_t>(kSide) * kSide * 4);
		const auto cell = [&](int n) {
			Canvas      c;
			Random      u{ 7919u * static_cast<std::uint32_t>(n + 3) };
			const float mid = kCell * 0.5f;
			const int   limbs = 4 + n % 3;
			float       dir = u() * 6.2832f;
			for (int i = 0; i < limbs; ++i) {
				dir += 6.2832f / limbs * (0.70f + 0.60f * u());
				Grow(c, u, mid + std::cos(dir) * 3, mid + std::sin(dir) * 3, dir, kCell * (0.24f + 0.19f * u()), 6.5f + 2.5f * u(), 3, 0.0f);
			}
			for (int i = 0; i < 26; ++i)  // the heart: dense, feathered
				Grow(c, u, mid + (u() - 0.5f) * 22, mid + (u() - 0.5f) * 22, u() * 6.2832f, kCell * (0.03f + 0.07f * u()), 3.2f + 2.0f * u(), 1, 0.0f);
			auto soft = c.on;
			Blur(soft, 7);
			for (int j = 0; j < kCell; ++j)
				for (int i = 0; i < kCell; ++i) {
					const std::size_t from = static_cast<std::size_t>(j) * kCell + i;
					auto*             p = &t.level[0][((static_cast<std::size_t>(j) + (n / 2) * kCell) * kSide + i + (n % 2) * kCell) * 4];
					const auto        b = [](float v) { return static_cast<std::uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
					p[0] = b(c.on[from]);
					p[1] = b(soft[from] * 1.5f);
					p[2] = b(c.far_[from]);
					p[3] = b(Cracks(i * 8.0f / kCell, j * 8.0f / kCell));
				}
		};
		std::vector<std::thread> team;
		for (int n = 0; n < 4; ++n)
			team.emplace_back(cell, n);
		for (auto& w : team)
			w.join();
		for (int m = 1; m < kMips; ++m) {
			const int s = kSide >> m, w = s * 2;
			t.level[m].resize(static_cast<std::size_t>(s) * s * 4);
			for (int j = 0; j < s; ++j)
				for (int i = 0; i < s; ++i)
					for (int k = 0; k < 4; ++k) {
						const auto at = [&](int a, int b) { return static_cast<int>(t.level[m - 1][((static_cast<std::size_t>(j) * 2 + b) * w + i * 2 + a) * 4 + k]); };
						t.level[m][(static_cast<std::size_t>(j) * s + i) * 4 + k] = static_cast<std::uint8_t>((at(0, 0) + at(1, 0) + at(0, 1) + at(1, 1) + 2) / 4);
					}
		}
		return t;
	}
}
