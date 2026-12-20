// Procedural Combat Scars - what fresh wounds take from the body (0.9.6, off unless chosen). No game code: tools\skin_test runs it.
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// By the place of the wound (legs: walking; arms and hands: the strength of blows; trunk: stamina; head: magicka), and by its element
// (a burn tires, frost numbs, lightning takes the mind, poison is a fever, blood and death heal badly). Open wounds and scabs only:
// healed ones weigh nothing. In parts of a hundred, so that it means the same at 200 health and at 20 000; 25 at most for each.
#pragma once

#include "Magic.h"
#include "Rules.h"
#include "Skin.h"

#include <array>
#include <vector>

namespace PCS::Malus
{
	enum Stat : int
	{
		kSpeed,     // SpeedMult
		kStrength,  // AttackDamageMult
		kStamina,   // StaminaRateMult
		kMagicka,   // MagickaRateMult
		kHealth,    // HealRateMult
		kStats
	};
	inline constexpr Rules::Name kStatNames[kStats]{ { "walking speed", "vitesse de marche" }, { "strength of blows", "force des coups" }, { "stamina regeneration", "récupération de vigueur" },
		{ "magicka regeneration", "récupération de magie" }, { "health regeneration", "récupération de vie" } };
	inline constexpr float kEach = 0.12f, kMost = 0.40f;  // 0.9.11: 0.06 and 0.25 were not felt (a cut leg: 4 to 15% of the walk)

	struct Result
	{
		std::array<float, kStats>         part{};   // 0..kMost x strength: what is taken away
		std::array<std::uint32_t, kStats> worst{};  // the mark that takes the most of it
		std::array<float, kStats>         worstPart{};
	};

	// how much a mark weighs now: open 1, its scab less and less, nothing once pink
	inline float Weight(const Skin::Mark& m)
	{
		if (m.age >= 2.0f || m.strength <= 0.0f)
			return 0.0f;
		float w = m.age < 1.0f ? 1.0f : 2.0f - m.age;
		constexpr float level[]{ 0.35f, 0.65f, 1.0f };
		w *= level[(std::min)(m.level, 2u)];
		w *= Magic::IsZone(m.chop) ? std::clamp(m.half / 9.0f, 0.5f, 2.0f) : std::clamp(m.half / 7.0f, 0.5f, 1.5f);
		if (m.rate > 1.01f)
			w *= 0.5f;  // bandaged
		if (Rules::IsBruise(m))
			w *= 0.5f;
		return w * (1.0f - std::clamp(m.care, 0.0f, 1.0f));
	}

	// 0.9.31: a leg that will not run: an open, serious wound there (Sprint.h). A bandage takes one degree off (Rules::Bandage): a serious one
	// is light then, and lets go; a deep one is still serious, and hurts until it is a scab. 0: none, 1: one without a bandage, 2: all bandaged
	inline int LegGivesWay(const std::vector<Skin::Mark>& a_marks)
	{
		int hurt = 0;
		for (auto& m : a_marks) {
			if (m.age >= 1.0f || m.level < Rules::kSerious || m.strength <= 0.0f || Rules::IsBruise(m))
				continue;
			if (const int part = Rules::PartAt(m.at, m.face, m.head != 0); part == Rules::kLegs || part == Rules::kFeet) {
				if (m.rate <= 1.01f)
					return 1;
				hurt = 2;
			}
		}
		return hurt;
	}

	inline Result Of(const std::vector<Skin::Mark>& a_marks, float a_strength)
	{
		Result r;
		std::array<float, kStats> sum{};
		for (auto& m : a_marks) {
			const float w = Weight(m) * kEach * a_strength;
			if (w <= 0.0f)
				continue;
			std::array<float, kStats> add{};
			const bool  element = m.family >= 0;
			const float body = element ? 0.5f : 1.0f;
			switch (Rules::PartAt(m.at, m.face, m.head != 0)) {
			case Rules::kLegs:
			case Rules::kFeet:
				add[kSpeed] += w * body;
				break;
			case Rules::kArms:
			case Rules::kHands:
				add[kStrength] += w * body;
				break;
			case Rules::kHead:
				add[kMagicka] += w * body;
				break;
			default:
				add[kStamina] += w * body;
				break;
			}
			switch (m.family) {
			case Magic::kFire:
			case Magic::kColdfire:
			case Magic::kLava:
			case Magic::kSun:
			case Magic::kScald:
			case Magic::kAcid:
				add[kStamina] += w;
				break;
			case Magic::kFrost:
				add[kSpeed] += 0.5f * w;
				add[kStrength] += 0.5f * w;
				break;
			case Magic::kShock:
				add[kMagicka] += w;
				break;
			case Magic::kVenom:
				add[kStamina] += 0.8f * w;
				add[kMagicka] += 0.3f * w;
				break;
			case Magic::kBlood:
			case Magic::kNecrotic:
				add[kHealth] += w;
				break;
			case Magic::kShadow:
			case Magic::kArcane:
			case Magic::kAstral:
			case Magic::kOccult:
			case Magic::kTime:
				add[kMagicka] += 0.6f * w;
				break;
			default:
				break;
			}
			for (int s = 0; s < kStats; ++s)
				if (add[s] > 0.0f) {
					sum[s] += add[s];
					if (add[s] > r.worstPart[s]) {
						r.worstPart[s] = add[s];
						r.worst[s] = m.id;
					}
				}
		}
		const float most = kMost * (std::min)(a_strength, 2.0f);
		for (int s = 0; s < kStats; ++s)
			r.part[s] = (std::min)(sum[s], most);
		return r;
	}
}
