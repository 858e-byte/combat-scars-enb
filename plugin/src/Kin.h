// Procedural Combat Scars - vampires and werewolves heal faster and keep fewer scars (0.9.39). No game code: tools\skin_test compiles it.
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// What someone is gives a pace (x the speed of healing) and the share of the deep wounds that still stay for life. When the pace changes (bitten,
// cured, a slider), every mark keeps the look it has and goes on from there.
#pragma once

#include "Rules.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace PCS::Kin
{
	enum Kin : std::uint32_t  // bits: a hybrid is both
	{
		kHuman = 0,
		kVampire = 1,
		kWerewolf = 2  // werebears too
	};
	struct Gift
	{
		float speed = 1.0f;  // x
		float keeps = 1.0f;  // the share of the marks that would stay for life that do, 0 to 1
	};
	// both: the best of each
	inline Gift Of(std::uint32_t a_kin, const Gift& a_vampire, const Gift& a_werewolf)
	{
		Gift g;
		if (a_kin == (kVampire | kWerewolf))
			g = { (std::max)(a_vampire.speed, a_werewolf.speed), (std::min)(a_vampire.keeps, a_werewolf.keeps) };
		else if (a_kin == kVampire)
			g = a_vampire;
		else if (a_kin == kWerewolf)
			g = a_werewolf;
		return g;
	}
	// each mark has its own luck, the same for good. The player's word on a scar comes first
	inline bool Stays(const Skin::Mark& m, int a_permanent, float a_keeps)
	{
		if (!Rules::Stays(m.level, m.fate, a_permanent))
			return false;
		if (m.fate != Rules::kByRule || a_keeps >= 1.0f)
			return true;
		std::uint32_t h = m.id * 2654435761u;
		h ^= h >> 15;
		h *= 2246822519u;
		h ^= h >> 13;
		return static_cast<float>(h % 10000u) < a_keeps * 10000.0f;
	}
	// from one pace to another, the look kept. One that stayed for life and does not any more starts to fade now, not long ago
	inline void Repace(Skin::Mark& io, float a_today, float a_was, float a_now, bool a_stayed, bool a_stays, bool a_real)
	{
		const float rate = (std::max)(io.rate, 1.0f);
		if (a_now <= 0.0f)
			return;  // nothing moves: its age is kept as it is
		if (a_was <= 0.0f || io.born <= Skin::kNotTold * 0.5f || io.born > a_today + 0.01f) {
			Rules::SetBorn(io, a_today, a_now, a_real);
			return;
		}
		float lived = (a_today - io.born) * a_was * rate;
		if (a_stayed && !a_stays)
			lived = (std::min)(lived, Rules::DaysOf(io.level, a_real).fades);
		io.born = a_today - lived / (a_now * rate);
	}
}
