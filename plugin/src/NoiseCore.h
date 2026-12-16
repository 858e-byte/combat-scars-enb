// Procedural Combat Scars - the noise of the scars, worked out once into two small 3D textures (t123, t124). No game code.
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Worked out in the shader at each pixel, it made every one of Community Shaders' hundreds of variants take minutes to compile.
// Both repeat without a seam: the last texel of each way is the first again, so any address mode of the sampler will do.
#pragma once

#include <cmath>
#include <cstdint>
#include <thread>
#include <vector>

namespace PCS::Noise
{
	inline constexpr int kSide = 128, kTexels = kSide + 1;  // of each texture
	inline constexpr int kNoiseCells = 32;                  // t123.x: plain noise, this many cells
	inline constexpr int kCloudCells = 16;                  // t123.y: three sizes of it, from this many cells
	inline constexpr int kPointCells = 8;                   // t124: scattered points, one in each of this many cells
	inline constexpr float kFar = 1.3f;                     // t124: the distance that is 1

	inline float Hash(int x, int y, int z, int s)
	{
		std::uint32_t h = static_cast<std::uint32_t>(x) * 73856093u ^ static_cast<std::uint32_t>(y) * 19349663u ^ static_cast<std::uint32_t>(z) * 83492791u ^ static_cast<std::uint32_t>(s) * 2654435761u;
		h ^= h >> 15;
		h *= 2246822519u;
		h ^= h >> 13;
		h *= 3266489917u;
		h ^= h >> 16;
		return static_cast<float>(h & 0xFFFFFF) / 16777215.0f;
	}

	inline float Value(float x, float y, float z, int a_cells, int s)
	{
		const int   i = static_cast<int>(std::floor(x)), j = static_cast<int>(std::floor(y)), k = static_cast<int>(std::floor(z));
		auto        ease = [](float f) { return f * f * f * (f * (6 * f - 15) + 10); };
		const float u = ease(x - i), v = ease(y - j), w = ease(z - k);
		auto        at = [&](int a, int b, int c) { return Hash((i + a) % a_cells, (j + b) % a_cells, (k + c) % a_cells, s); };
		auto        mix = [](float a, float b, float t) { return a + (b - a) * t; };
		return mix(mix(mix(at(0, 0, 0), at(1, 0, 0), u), mix(at(0, 1, 0), at(1, 1, 0), u), v), mix(mix(at(0, 0, 1), at(1, 0, 1), u), mix(at(0, 1, 1), at(1, 1, 1), u), v), w);
	}

	struct Textures
	{
		std::vector<std::uint16_t> noise;   // 2 a texel
		std::vector<std::uint16_t> points;  // 4 a texel: nearest, second, its own number, 0
	};

	inline std::uint16_t Unorm(float v) { return static_cast<std::uint16_t>(std::lround((v < 0 ? 0 : v > 1 ? 1 : v) * 65535.0f)); }

	inline Textures Make()
	{
		Textures          t;
		const std::size_t n = static_cast<std::size_t>(kTexels) * kTexels * kTexels;
		t.noise.resize(n * 2);
		t.points.resize(n * 4);
		std::vector<float> px(kPointCells * kPointCells * kPointCells * 4);
		for (int c = 0; c < kPointCells; ++c)
			for (int b = 0; b < kPointCells; ++b)
				for (int a = 0; a < kPointCells; ++a)
					for (int q = 0; q < 4; ++q)
						px[((c * kPointCells + b) * kPointCells + a) * 4 + q] = q < 3 ? 0.15f + 0.7f * Hash(a, b, c, 10 + q) : Hash(a, b, c, 20);
		auto slice = [&](int z0, int z1) {
			for (int z = z0; z < z1; ++z)
				for (int y = 0; y < kTexels; ++y)
					for (int x = 0; x < kTexels; ++x) {
						const std::size_t at = (static_cast<std::size_t>(z) * kTexels + y) * kTexels + x;
						const float       fx = static_cast<float>(x % kSide) / kSide, fy = static_cast<float>(y % kSide) / kSide, fz = static_cast<float>(z % kSide) / kSide;
						t.noise[at * 2] = Unorm(Value(fx * kNoiseCells, fy * kNoiseCells, fz * kNoiseCells, kNoiseCells, 1));
						float sum = 0, a = 0.5f;
						int   cells = kCloudCells;
						for (int o = 0; o < 3; ++o, a *= 0.5f, cells *= 2)
							sum += a * Value(fx * cells, fy * cells, fz * cells, cells, 2 + o);
						t.noise[at * 2 + 1] = Unorm(sum / 0.875f);
						const float gx = fx * kPointCells, gy = fy * kPointCells, gz = fz * kPointCells;
						const int   i = static_cast<int>(gx), j = static_cast<int>(gy), k = static_cast<int>(gz);
						float       d1 = 9, d2 = 9, own = 0;
						for (int c = -1; c <= 1; ++c)
							for (int b = -1; b <= 1; ++b)
								for (int e = -1; e <= 1; ++e) {
									const int    u = i + e, v = j + b, w = k + c;
									auto         wrap = [](int q) { return (q + kPointCells) % kPointCells; };
									const float* p = &px[((wrap(w) * kPointCells + wrap(v)) * kPointCells + wrap(u)) * 4];
									const float  dx = u + p[0] - gx, dy = v + p[1] - gy, dz = w + p[2] - gz, d = std::sqrt(dx * dx + dy * dy + dz * dz);
									if (d < d1) {
										d2 = d1;
										d1 = d;
										own = p[3];
									} else if (d < d2)
										d2 = d;
								}
						t.points[at * 4] = Unorm(d1 / kFar);
						t.points[at * 4 + 1] = Unorm(d2 / kFar);
						t.points[at * 4 + 2] = Unorm(own);
					}
		};
		std::vector<std::thread> team;
		const int                many = 4;
		for (int i = 0; i < many; ++i)
			team.emplace_back(slice, kTexels * i / many, kTexels * (i + 1) / many);
		for (auto& w : team)
			w.join();
		return t;
	}
}
