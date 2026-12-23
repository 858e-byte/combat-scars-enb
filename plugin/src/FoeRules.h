// Procedural Combat Scars - what wounds take from an enemy, and whether they give up (0.9.45). No game code: work\remarks tries it apart.
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Malus.h"

namespace PCS::Foes
{
	enum Value : int
	{
		kSpeed,       // SpeedMult: a leg
		kBlows,       // AttackDamageMult: an arm
		kAggression,  // given up: starts no fight
		kConfidence,  // given up: runs from one
		kValues
	};
	inline constexpr float kMostTaken = 0.5f;  // they still walk, and still hurt

	struct Taken
	{
		float speed = 0.0f, blows = 0.0f;
	};
	inline Taken Of(const std::vector<Skin::Mark>& a_marks, float a_strength)
	{
		const auto r = Malus::Of(a_marks, a_strength);
		return { (std::min)(r.part[Malus::kSpeed], kMostTaken), (std::min)(r.part[Malus::kStrength], kMostTaken) };
	}

	enum Way : int
	{
		kFights,
		kYields,
		kRuns
	};
	// could they give up now: a quarter of their health left, and an open wound that is not a scratch
	inline bool AtTheEnd(const std::vector<Skin::Mark>& a_marks, float a_health)
	{
		return a_health > 0.0f && a_health < 0.25f && std::ranges::any_of(a_marks, [](const Skin::Mark& m) { return m.age < 1.0f && m.level >= Rules::kSerious && !Rules::IsBruise(m); });
	}
	// asked once each. a_confidence: the game's, 0 a coward to 4 foolhardy. Two rolls, 0 to 1. On a leg that gives way nobody runs
	inline Way Decide(const std::vector<Skin::Mark>& a_marks, float a_confidence, float a_chance, float a_roll, float a_which)
	{
		constexpr float by[]{ 1.6f, 1.4f, 1.0f, 0.7f, 0.4f };
		if (a_roll >= a_chance * by[std::clamp(static_cast<int>(a_confidence), 0, 4)])
			return kFights;
		return Malus::LegGivesWay(a_marks) || a_which < 0.5f ? kYields : kRuns;
	}
}
