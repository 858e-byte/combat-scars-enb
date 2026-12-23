// Combat Scars, ENB edition - when a wound that only heals is painted again (0.3.2)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// On a slow card, with 96 wounds and the time of the game going fast: each small step of each wound painted its skin again, 399 times in
// a minute, 88 % of the graphics card. A new wound, a bandage, a wound that opens again are painted at once; healing waits its turn.
#pragma once
#include <algorithm>
#include <cmath>

namespace PCS::Healing
{
	inline constexpr double kShare = 0.06;                   // of the card's time, about, for all the skins together
	inline constexpr double kLeast = 4.0, kLongest = 30.0;   // seconds between two paintings of one skin for healing alone
	inline constexpr double kWaiting = 5.0;                  // ms of work asked and not done yet: healing waits

	// a_was, a_is: a mark as it was painted, as it is (the 16 numbers of Field.hlsli: [12] age, [13] seed and bandage, [14] strength). True: it
	// changed, and by healing alone. a_moves: a face, whose marks move all the time
	inline bool Only(const float* a_was, const float* a_is, bool a_moves)
	{
		for (int i = 0; i < 16; ++i) {
			if (i >= 12 && i <= 14)
				continue;
			if (a_moves && i < 11 && i != 3 && i != 7)
				continue;
			if (std::abs(a_was[i] - a_is[i]) > (i < 3 ? 0.05f : i == 3 ? 0.5f : i == 7 ? (a_moves ? 0.5f : 0.05f) : 0.011f))
				return false;
		}
		const float age = a_is[12] - a_was[12], seed = a_is[13] - a_was[13], strength = a_is[14] - a_was[14];
		if (age < -0.001f || strength > 0.001f)
			return false;  // open again, or worse
		if (std::abs(seed) > 0.011f) {
			const bool wrapped = a_was[13] < 0.0f, wraps = a_is[13] < 0.0f;
			const bool dirtier = wrapped && wraps && seed < 0.0f;
			const bool fell = wrapped && !wraps && a_is[12] >= 1.9f;                              // healed under it: no bandage any more
			const bool closed = !wrapped && !wraps && a_was[12] < 1.0f && a_is[12] >= 0.98f;      // washed, then a scab: the same without the mark of water
			if (!dirtier && !fell && !closed)
				return false;
		}
		return age > 0.001f || strength < -0.001f || std::abs(seed) > 0.011f;
	}

	// seconds before the same skin is painted again for healing alone. a_ms: what it cost the card; a_skins: how many skins with scars are shown
	inline double Wait(double a_ms, std::size_t a_skins)
	{
		return std::clamp(a_ms * static_cast<double>((std::max)(a_skins, std::size_t{ 1 })) / 1000.0 / kShare, kLeast, kLongest);
	}
}
