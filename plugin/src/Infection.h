// Procedural Combat Scars - how likely a wound is to get infected (0.9.28). No game code: it can be compiled and tried apart.
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Each kind of wound has its own risk a day (Settings, [Infection]): that of a serious, open, unbandaged one, on ordinary skin. How deep it
// is, how it heals, its care and the dirt on the skin change it.
#pragma once

#include "Magic.h"
#include "Rules.h"

#include <array>
#include <cmath>

namespace PCS::Infection
{
	enum Kind : int
	{
		kBite,
		kClaws,   // horns too
		kBlade,
		kArrow,
		kBlunt,   // the skin burst; a bruise never
		kBurn,    // acid too
		kPoison,
		kDark,    // necrotic, blood magic, shadow, occult
		kOther,   // frost, lightning, the rest
		kKinds
	};
	// the word in the INI files, the names in the menu, the risk a day (%)
	inline constexpr struct
	{
		const char *word, *key, *en, *fr;
		float       risk;
	} kInfo[kKinds]{ { "bite", "fBite", "Bites", "Morsures", 10.0f }, { "claws", "fClaws", "Claws, horns", "Griffes, cornes", 8.0f }, { "blade", "fBlade", "Blades, axes", "Lames, haches", 4.0f },
		{ "arrow", "fArrow", "Arrows", "Flèches", 6.0f }, { "blunt", "fBlunt", "Blunt weapons (skin burst)", "Armes contondantes (peau éclatée)", 2.0f }, { "burn", "fBurn", "Burns, acid", "Brûlures, acide", 6.0f },
		{ "poison", "fPoison", "Poison", "Poison", 8.0f }, { "dark", "fDark", "Blood, shadow, necrotic magic", "Magie du sang, d'ombre, nécrotique", 10.0f }, { "other", "fOther", "Frost, lightning, the rest", "Givre, foudre, le reste", 1.0f } };

	inline Kind KindOf(const Skin::Mark& m)
	{
		switch (m.weapon) {  // a blow first: an enchanted blade is a blade
		case Rules::kBite:
			return kBite;
		case Rules::kClaws:
		case Rules::kHorns:
			return kClaws;
		case Rules::kArrow:
			return kArrow;
		case Rules::kMace:
		case Rules::kWarhammer:
		case Rules::kFist:
		case Rules::kHooves:
			return kBlunt;
		case Rules::kDagger:
		case Rules::kSword:
		case Rules::kGreatsword:
		case Rules::kAxe:
		case Rules::kBattleaxe:
			return kBlade;
		default:
			break;
		}
		switch (m.family) {
		case Magic::kFire:
		case Magic::kColdfire:
		case Magic::kLava:
		case Magic::kSun:
		case Magic::kScald:
		case Magic::kAcid:
			return kBurn;
		case Magic::kVenom:
			return kPoison;
		case Magic::kBlood:
		case Magic::kShadow:
		case Magic::kNecrotic:
		case Magic::kOccult:
			return kDark;
		default:
			return kOther;
		}
	}

	struct Rates
	{
		std::array<float, kKinds> risk{};         // % a day, by Kind
		float                     strength = 1;   // x all of them
		float                     bandaged = 0.2f;  // x under a bandage
		float                     filthy = 3;     // x on the dirtiest skin
	};

	// a_dirt: 0 clean to 1 filthy; < 0: no mod tells it. The share of infections in one day, 0 to 0.9
	inline float ADay(const Skin::Mark& m, const Rates& r, float a_dirt)
	{
		if (m.age >= 2.0f || m.strength <= 0.0f || Rules::IsBruise(m))
			return 0.0f;  // closed
		constexpr float deep[]{ 0.3f, 1.0f, 1.8f };
		const bool      gore = m.chop >= Rules::kTorn && m.chop <= Rules::kFaceTorn && m.chop != Rules::kEar && m.chop != Rules::kSplit;
		float           x = r.risk[KindOf(m)] * 0.01f * r.strength * deep[(std::min)(m.level, 2u)];
		x *= gore ? 1.5f : 1.0f;                              // torn flesh
		x *= m.age < 1.0f ? 1.0f : 0.2f;                      // under a scab
		x *= m.rate <= 1.01f ? 1.0f : m.soiled >= Rules::kFoul ? 1.5f : r.bandaged;   // 0.9.41: a foul bandage keeps the dirt on it
		x *= 1.0f - std::clamp(m.care, 0.0f, 1.0f);           // a balm, an antidote
		if (a_dirt >= 0.0f)                                   // washed 0.5, ordinary 1, filthy: the setting
			x *= a_dirt < 0.4f ? 0.5f + a_dirt * 1.25f : 1.0f + (r.filthy - 1.0f) * (std::min)((a_dirt - 0.4f) / 0.6f, 1.0f);
		return std::isfinite(x) ? std::clamp(x, 0.0f, 0.9f) : 0.0f;
	}
	// over that many days, with that much resistance to disease (0 to 1)
	inline float Over(float a_aDay, float a_days, float a_resist)
	{
		return -std::expm1((std::max)(a_days, 0.0f) * std::log1p(-a_aDay)) * (1.0f - std::clamp(a_resist, 0.0f, 1.0f));  // exact for a few seconds too
	}
}
