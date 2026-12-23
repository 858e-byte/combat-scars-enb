// Procedural Combat Scars - when one of the 120 shapes of Plaies120 is made (0.9.9). No game code.
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Each shape has its causes (kCause): a slash never leaves a horseshoe, a mace never a burn. Among the shapes whose causes match the
// blow (or the spell), one is drawn. Care's own (stitches, cautery, an infected wound) are never left by a blow: the menu's only, for now.
#pragma once

#include "FormsData.h"
#include "Magic.h"
#include "Rules.h"

namespace PCS::Forms
{
	enum Cause : std::uint32_t
	{
		kCut = 1u << 0, kPierce = 1u << 1, kBlunt = 1u << 2, kClaw = 1u << 3, kBite = 1u << 4, kHorn = 1u << 5, kHoof = 1u << 6, kHeavy = 1u << 7, kAxe = 1u << 8,
		kLight = 1u << 9, kHead = 1u << 10, kFire = 1u << 11, kLava = 1u << 12, kFrost = 1u << 13, kShock = 1u << 14, kPoison = 1u << 15, kAcid = 1u << 16,
		kBlood = 1u << 17, kDrain = 1u << 18, kSacred = 1u << 19, kStone = 1u << 20, kContact = 1u << 21, kCare = 1u << 22, kPlant = 1u << 23, kTentacle = 1u << 24
	};
	// what each of the 120 can come from (index.csv, by its name and matter)
	inline constexpr std::uint32_t kCause[kModels]{
		// contusions and pressures
		kBlunt, kBlunt, kBlunt, kBlunt, kBlunt | kHoof, kBlunt, kBlunt, kBlunt, kBlunt, kBlunt,
		// fine cuts (18 a half moon: an axe's; 19 three points: claws too)
		kCut, kCut, kCut, kCut, kCut, kCut, kCut, kCut, kCut | kAxe, kCut | kClaw,
		// grazes (light blows), thorns, a buckle, punctures, splinters
		kLight, kLight, kLight, kLight, kLight, kPlant, kBlunt | kLight, kPierce, kPierce, kPierce | kStone,
		// beasts: talons, jaws, incisors, a sucker, a thorn, antlers, claws, scales, a crown of punctures, a pincer
		kClaw, kBite, kBite, kTentacle, kPlant, kHorn, kClaw, kTentacle, kBite, kClaw,
		// spells: frost, blood, drain, sacred
		kFrost, kBlood, kDrain, kSacred, kFrost, kSacred, kBlood | kPoison, kFrost, kDrain, kSacred | kShock,
		// burns: 51, 54, 56, 57 by contact (hot iron, a chain, a grid, a chevron): a blow that carries fire
		kFire | kLava, kContact, kFire, kFire | kLava, kContact, kFire, kContact, kContact, kFire, kFire,
		// gore: punctures and tearing out (68 the scalp: the head only)
		kPierce, kPierce | kHorn, kPierce, kStone | kFire, kBite, kClaw | kHeavy, kClaw, kBite, kHead | kCut | kBlunt | kClaw, kCut | kHeavy | kClaw,
		// gore: fractures and changes (79 infected: care's)
		kBlunt, kBlunt | kHeavy, kAxe | kHeavy, kCut, kFire, kLava, kFrost, kAcid, kDrain, kCare,
		// gore: the face (the head only) and rough care
		kHead | kPierce | kBite, kHead | kCut, kHead | kCut | kClaw, kCare, kCare, kHead | kBlunt, kCare, kCare, kHead | kBlunt | kCut, kCare,
		// gore: tears
		kBite | kClaw, kCut, kCut | kHeavy | kBite, kCut | kClaw, kPierce | kCut, kCut | kAxe, kClaw, kCut | kAxe, kCut | kClaw, kBite,
		// gore: bites and impacts (107 a horseshoe: hooves only)
		kBite, kBite, kClaw, kBlunt, kBlunt | kStone, kBlunt, kBite, kHoof, kClaw, kBlunt | kStone,
		// gore: corrosion and magic
		kFire, kLava, kAcid, kFrost, kStone | kDrain, kPoison, kDrain, kLava, kAcid, kFire | kShock };

	inline bool        Is(std::uint32_t a_shape) { return a_shape >= kFirst && a_shape < kFirst + kModels; }
	inline bool        IsBruise(std::uint32_t a_shape) { return a_shape >= kFirst && a_shape < kFirst + 10u; }
	inline const char* Name(std::uint32_t a_shape) { return Is(a_shape) ? kAll[a_shape - kFirst].name : ""; }
	inline bool        Gore(std::uint32_t a_shape) { return a_shape >= kFirst + 60u; }

	// one of those from a_from to a_to (models) whose causes meet a_bits; a_head: the head's own, else none of them. 0: none
	inline std::uint32_t Pick(std::uint32_t a_bits, std::uint32_t a_from, std::uint32_t a_to, bool a_head, float a_roll)
	{
		std::uint32_t fit[kModels]{}, n = 0;
		for (std::uint32_t m = a_from; m < a_to; ++m) {
			const auto c = kCause[m];
			if ((c & kCare) || ((c & kHead) != 0) != a_head || !(c & a_bits & ~kHead))
				continue;
			fit[n++] = m;
		}
		return n ? kFirst + fit[(std::min)(n - 1, static_cast<std::uint32_t>(a_roll * static_cast<float>(n)))] : 0u;
	}

	// what a blow is, in causes
	inline std::uint32_t BitsOf(int a_weapon, std::uint32_t a_hint, bool a_stab, float a_score)
	{
		using namespace Rules;
		std::uint32_t b = 0;
		switch (a_weapon) {
		case kDagger: b = kCut; break;
		case kSword: b = kCut; break;
		case kGreatsword: b = kCut | kHeavy; break;
		case Rules::kAxe: b = kCut | Forms::kAxe; break;
		case kBattleaxe: b = kCut | Forms::kAxe | kHeavy; break;
		case kMace: b = kBlunt; break;
		case kWarhammer: b = kBlunt | kHeavy; break;
		case kClaws: b = kClaw; break;
		case kArrow: b = kPierce; break;
		case kFist: b = kBlunt; break;
		case Rules::kBite: b = Forms::kBite; break;
		case kHorns: b = kHorn | kPierce; break;
		case kHooves: b = kHoof | kBlunt; break;
		default: break;
		}
		if (a_stab)
			b |= kPierce;
		if (a_score < 0.20f)
			b |= kLight;
		if (a_hint == kHintPlant)
			b = kPlant | kLight;
		if (a_hint == kHintTentacle)
			b |= kTentacle;
		return b;
	}

	// a blow, not gore: how often, then which. a_bruise: the skin did not open (a mace's, or through an armour)
	inline std::uint32_t PickBlow(int a_weapon, std::uint32_t a_hint, std::uint32_t a_shape, bool a_bruise, bool a_stab, float a_score, float a_roll, float a_which)
	{
		auto bits = BitsOf(a_weapon, a_hint, a_stab, a_score);
		if (a_bruise || a_shape == Rules::kCrush)
			return a_roll < 0.40f ? Pick((bits & kTentacle) ? kTentacle | kBlunt : kBlunt, 0, 10, false, a_which) : 0u;   // only what stays under the skin
		const float often = (bits & (kClaw | kBite | kHorn | kHoof | kPlant | kTentacle)) ? 0.30f : 0.25f;
		return a_roll < often ? Pick(bits, 10, 60, false, a_which) : 0u;   // never a bruise for an open wound
	}
	// gore: half the time, one of the 120 (the head's own on the head)
	inline std::uint32_t PickGore(int a_weapon, std::uint32_t a_hint, bool a_head, float a_roll, float a_which)
	{
		return a_roll < 0.50f ? Pick(BitsOf(a_weapon, a_hint, false, 1.0f), 60, kModels, a_head, a_which) : 0u;
	}
	// a spell: its family, in causes
	inline std::uint32_t SpellBits(int a_family)
	{
		using namespace Magic;
		switch (a_family) {
		case Magic::kFire: case kColdfire: return Forms::kFire;
		case Magic::kLava: return Forms::kLava | Forms::kFire;
		case kScald: return Forms::kFire;
		case kSun: return kSacred;
		case Magic::kFrost: return Forms::kFrost;
		case Magic::kShock: return Forms::kShock;
		case kVenom: return kPoison;
		case Magic::kAcid: return Forms::kAcid;
		case Magic::kBlood: return Forms::kBlood;
		case kShadow: case kNecrotic: case kTime: return kDrain;
		case kOccult: return kTentacle;
		case Magic::kStone: return Forms::kStone;
		default: return 0;
		}
	}
	// a small spell: a fifth (a quarter for fire) of them, one of the 120; gore at its strongest, a strong one: its corrosion and magic
	inline std::uint32_t PickSpell(int a_family, float a_score, int a_gore, float a_roll, float a_which)
	{
		const auto bits = SpellBits(a_family);
		if (!bits)
			return 0;
		if (a_gore >= 2 && a_score >= 0.80f && a_roll < 0.30f)
			if (const auto k = Pick(bits, 60, kModels, false, a_which))
				return k;
		return a_roll < ((bits & (kFire | kLava)) ? 0.25f : 0.20f) ? Pick(bits, 0, 60, false, a_which) : 0u;
	}
	// fire carried by a blow (an atronach's fist, a burning weapon) onto what is not a cut: a burn by contact, half the time
	inline std::uint32_t PickContact(int a_family, float a_roll, float a_which)
	{
		return (a_family == Magic::kFire || a_family == Magic::kLava) && a_roll < 0.50f ? Pick(kContact, 50, 60, false, a_which) : 0u;
	}

	// the side of the model's square, in units of the skin
	inline float SquareFor(std::uint32_t a_kind, const Rules::Size& a_was)
	{
		if (IsBruise(a_kind))
			return std::clamp((std::max)(a_was.deep, a_was.half) * 0.9f, 2.5f, 6.0f);
		if (Gore(a_kind))
			return std::clamp(a_was.half * 1.25f, 3.5f, 8.0f);
		return std::clamp(a_was.half * 0.9f, 2.5f, 7.0f);
	}
}
