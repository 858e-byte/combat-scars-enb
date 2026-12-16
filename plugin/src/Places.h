// Procedural Combat Scars - where the test cuts go. No game code (tools\skin_test uses them on the real bodies).
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
// Rest pose: +y the front, z up, the arms out along x. 1 unit is about 1.43 cm.
#pragma once

#include "Skin.h"

namespace PCS::Places
{
	struct Spot
	{
		Skin::V3    from, look, way;  // look: a ray that way; zero: the skin nearest to `from`
		float       half, wide, deep;
		bool        chop;
		const char *en, *fr;
	};
	inline constexpr int  kSmall = 5;  // the first five are small
	inline constexpr Spot kAll[]{
		{ { 5.5f, 30, 84 }, { 0, -1, 0 }, { 0.9f, 0, -0.45f }, 3.5f, 0.13f, 3, false, "Small cut: belly", "Petite coupure : ventre" },
		{ { 31, -2, 88 }, { 0, 0, 0 }, { 0, 1, 0.15f }, 2.6f, 0.13f, 3, false, "Small cut: forearm", "Petite coupure : avant-bras" },
		{ { 45, 5, 68 }, { 0, 0, 0 }, { 0.1f, 0.8f, 0.4f }, 1.3f, 0.09f, 2, false, "Small cut: hand", "Petite coupure : main" },
		{ { 9, 30, 52 }, { 0, -1, 0 }, { 0.85f, 0, 0.5f }, 4.0f, 0.15f, 3, false, "Small cut: thigh", "Petite coupure : cuisse" },
		{ { -6, -30, 92 }, { 0, 1, 0 }, { 0.85f, 0, -0.5f }, 4.5f, 0.15f, 3, false, "Small cut: back", "Petite coupure : dos" },
		{ { 0, 30, 88 }, { 0, -1, 0 }, { -0.58f, 0, -0.81f }, 18, 0.42f, 9, false, "Greatsword: across the chest", "Espadon : en travers du torse" },
		{ { 0, -30, 90 }, { 0, 1, 0 }, { 0.62f, 0, -0.78f }, 17, 0.42f, 8, false, "Greatsword: across the back", "Espadon : en travers du dos" },
		{ { 7, 30, 100 }, { 0, -1, 0 }, { 0.9f, 0, -0.4f }, 3.8f, 0.60f, 4, true, "Axe: chest", "Hache : poitrine" },
	};

	inline Skin::Found Find(const Skin::Mesh& m, const Spot& s)
	{
		return Skin::Dot(s.look, s.look) > 0.5f ? Skin::Ray(m, s.from, s.look) : Skin::Closest(m, s.from, {}, 60.0f);
	}

	inline Skin::Mark Start(const Spot& s)
	{
		Skin::Mark k;
		k.half = s.half;
		k.wide = s.wide;
		k.deep = s.deep;
		k.chop = s.chop ? 1 : 0;
		return k;
	}
}
