// Procedural Combat Scars - which remark fits: what shows, who speaks, what they are to the player (0.9.38). No game code: it can be tried apart.
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// First whether the one who speaks answers as what they are (a guard, a spouse, a rival, a mocker...), then, if not, what they see. The
// words of people speak of an open wound: without one, only what shows is spoken of (a bandage, a scab, a bruise, a scarred face).
#pragma once

#include "Magic.h"
#include "Places2.h"
#include "RemarkLines.h"
#include "Rules.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <random>
#include <string_view>
#include <vector>

namespace PCS::Remarks
{
	using Weights = std::array<float, kKinds>;

	struct Seen
	{
		Weights of{};          // how much each kind of wound shows; 0: not there
		bool    hurt = false;  // an open wound, serious or worse, not bandaged
		bool    any = false;
		unsigned have = 0;     // 0.9.39: Need, as the wounds tell it
	};

	// 0.9.39: what made it, as a line may ask
	inline unsigned Struck(const Skin::Mark& m)
	{
		unsigned b = m.weapon >= 0 ? kAsksBleeds : 0u;
		switch (m.weapon) {
		case Rules::kDagger:
		case Rules::kSword:
		case Rules::kGreatsword:
			return b | kAsksBlade | kAsksSteel;
		case Rules::kAxe:
		case Rules::kBattleaxe:
			return b | kAsksAxe | kAsksSteel;
		case Rules::kArrow:
			return b | kAsksArrow | kAsksSteel;
		case Rules::kMace:
		case Rules::kWarhammer:
			return b | kAsksHammer | kAsksSteel;
		case Rules::kFist:
			return b | kAsksFist;
		case Rules::kHooves:
			return b | kAsksHooves;
		case Rules::kBite:
			return b | kAsksBite;
		case Rules::kClaws:
			return b | kAsksClaws;
		default:
			return b;
		}
	}
	// 0.9.42: in a fight, of the wound just made: what struck and where
	inline unsigned InFight(const Skin::Mark& m)
	{
		unsigned b = Struck(m);
		if (Rules::IsBruise(m))
			b &= ~static_cast<unsigned>(kAsksBleeds);
		switch (m.family) {  // 0.9.44
		case Magic::kFire:
		case Magic::kColdfire:
		case Magic::kLava:
		case Magic::kSun:
		case Magic::kScald:
			b |= kAsksFire;
			break;
		case Magic::kFrost:
			b |= kAsksFrost;
			break;
		case Magic::kShock:
			b |= kAsksShock;
			break;
		default:
			break;
		}
		switch (Rules::PartAt(m.at, m.face, m.head != 0)) {
		case Rules::kHead:
			return b | kAsksHead;
		case Rules::kArms:
		case Rules::kHands:
			return b | kAsksArm;
		case Rules::kLegs:
		case Rules::kFeet:
			return b | kAsksLeg;
		default:
			return b;
		}
	}
	inline bool Fits(const LineRow& a_line, unsigned a_have) { return (a_line.yes & ~a_have) == 0 && (a_line.no & a_have) == 0; }

	// a_marks: only those that show. a_foul: dirt or an infection
	inline Seen See(const std::vector<Skin::Mark>& a_marks, bool a_foul)
	{
		Seen              r;
		const Skin::Mark* worst = nullptr;
		unsigned          lightly = 0;
		int               seen = 0;
		const auto        size = [](const Skin::Mark& m) { return 100.0f * static_cast<float>(m.level) + (std::min)(m.half, 20.0f); };
		for (auto& m : a_marks) {
			if (m.strength <= 0.05f)
				continue;
			if (Rules::IsBruise(m)) {
				if (m.age < 1.0f) {
					r.of[kBruise] = 0.7f;
					lightly |= Struck(m);
				}
				continue;
			}
			seen += m.chop == Rules::kOldScars ? static_cast<int>(m.deep) : 1;  // a patch stands for all it took in
			const bool bandaged = m.rate > 1.01f, serious = m.level >= Rules::kSerious;
			if (bandaged && m.age < 2.0f) {
				r.of[kBandage] = 1.0f;
				continue;  // what is under it is not seen
			}
			if (m.family == Magic::kVenom && m.age < 2.0f && m.care < 0.59f)
				r.of[kPoison] = 2.5f;
			if (m.age < 1.0f) {
				switch (m.family) {
				case Magic::kFire:
				case Magic::kColdfire:
				case Magic::kLava:
				case Magic::kSun:
				case Magic::kScald:
					r.of[kBurn] = 1.8f;
					break;
				case Magic::kFrost:
					r.of[kFrost] = 1.8f;
					break;
				case Magic::kShock:
					r.of[kShock] = 1.8f;
					break;
				case Magic::kAcid:
					r.of[kAcid] = 1.8f;
					break;
				default:
					break;
				}
				if (m.weapon == Rules::kBite || m.weapon == Rules::kClaws)
					r.of[kBeast] = 1.5f;
				if (serious) {
					if (!worst || size(m) > size(*worst))
						worst = &m;
				} else {
					r.of[kLight] = 0.7f;
					lightly |= Struck(m);
				}
			} else if (m.age < 2.0f)
				r.of[kHealing] = 0.8f;
			else {
				r.have |= kAsksScars;
				if (serious && Rules::PartAt(m.at, m.face, m.head != 0) == Rules::kHead)
					r.of[kFace] = 0.8f;
			}
		}
		if (seen >= 8)
			r.of[kVeteran] = 0.8f;
		if (worst) {
			r.hurt = true;
			r.of[kLight] = r.of[kHealing] = r.of[kBruise] = 0.0f;  // nobody speaks of a scratch beside that
			r.have |= Struck(*worst);
			if (r.have & kAsksBleeds)  // a burn does not bleed
				r.of[kFresh] = 1.0f;
			switch (worst->weapon) {  // 0.9.39: what struck
			case Rules::kArrow:
				r.of[kArrow] = 1.4f;
				break;
			case Rules::kDagger:
			case Rules::kSword:
			case Rules::kGreatsword:
				r.of[kBlade] = 1.2f;
				break;
			case Rules::kAxe:
			case Rules::kBattleaxe:
				r.of[kAxe] = 1.4f;
				break;
			case Rules::kMace:
			case Rules::kWarhammer:
			case Rules::kFist:
			case Rules::kHooves:
				r.of[kBlunt] = 1.4f;
				break;
			default:
				break;
			}
			const bool gore = worst->chop >= Rules::kTorn && worst->chop <= Rules::kFaceTorn && worst->chop != Rules::kEar && worst->chop != Rules::kSplit;
			if (worst->level >= Rules::kLasting || gore)
				r.of[kDeep] = gore ? 2.0f : 1.2f;
			if (a_foul)
				r.of[kInfected] = 1.5f;
			int at = kKinds;
			switch (Rules::PartAt(worst->at, worst->face, worst->head != 0)) {
			case Rules::kHead:
				at = kHead;
				break;
			case Rules::kArms:
			case Rules::kHands:
				at = kArm;
				break;
			case Rules::kLegs:
			case Rules::kFeet:
				at = kLeg;
				break;
			case Rules::kBack:
				at = kBack;
				break;
			default:
				at = kBody;
			}
			if (Fine::Of(*worst) == Fine::kNeck)
				at = kHead;
			r.of[at] = 1.2f;
			r.have |= at == kHead ? kAsksHead : at == kArm ? kAsksArm : at == kLeg ? kAsksLeg : 0u;
		} else
			r.have |= lightly;
		r.any = std::ranges::any_of(r.of, [](float w) { return w > 0.0f; });
		return r;
	}

	enum class Temper
	{
		kPlain,
		kMocks,
		kCares,
		kAdmires
	};
	struct Who
	{
		// what they do
		bool guard = false, soldier = false, inn = false, trade = false, healer = false;
		// what they are to the player
		bool   follower = false, housecarl = false, spouse = false, friendly = false, dislikes = false;
		bool   met = false;  // spoke of a wound another day
		Temper temper = Temper::kPlain;
	};

	// a stranger has always the same temper: told by their voice, else by who they are
	inline Temper TemperOf(std::uint32_t a_id, std::string_view a_voice)
	{
		const auto has = [&](std::string_view a_word) { return a_voice.find(a_word) != a_voice.npos; };
		std::uint32_t h = a_id * 2654435761u;
		h ^= h >> 15;
		const std::uint32_t r = (h * 2246822519u >> 8) % 100;
		if (has("Brute") || has("Drunk") || has("Condescending") || has("SlyCynical") || has("Grumpy") || has("ElfHaughty") || has("Shrill"))
			return r < 75 ? Temper::kMocks : Temper::kPlain;
		if (has("Kindly"))
			return Temper::kCares;
		if (has("YoungEager"))
			return r < 50 ? Temper::kAdmires : r < 75 ? Temper::kCares : Temper::kMocks;
		return r < 33 ? Temper::kMocks : r < 68 ? Temper::kCares : r < 80 ? Temper::kAdmires : Temper::kPlain;
	}

	// a_rolls: 0 to 1, three of them. a_mock: the setting. kKinds: nothing to say
	inline Kind Choose(const Seen& a_seen, const Who& a_who, bool a_dragonborn, bool a_mock, float a_role, float a_which, float a_wound)
	{
		if (!a_seen.any || (a_who.dislikes && (!a_seen.hurt || !a_mock)))
			return kKinds;
		if (a_seen.hurt) {
			struct Way
			{
				Kind  kind;
				float often;
			};
			std::array<Way, 16> ways{};
			int                 n = 0;
			const auto          may = [&](bool a_is, Kind a_kind, float a_often) {
                if (a_is)
                    ways[n++] = { a_kind, a_often };
			};
			const bool near_ = a_who.follower || a_who.housecarl || a_who.spouse || a_who.friendly;
			if (a_who.dislikes)
				may(true, kDislike, 0.85f);
			else {
				may(a_who.housecarl, kHousecarl, 0.7f);
				may(a_who.spouse, kSpouse, a_who.follower ? 0.35f : 0.8f);
				may(a_who.follower && !a_who.housecarl, kFollower, 0.6f);
				may(a_who.friendly && !a_who.follower && !a_who.housecarl && !a_who.spouse, kFriend, 0.55f);
				may(a_who.guard, kGuard, 0.5f);
				may(a_who.soldier && !a_who.guard, kSoldier, 0.5f);
				may(a_who.inn, kInn, 0.5f);
				may(a_who.trade, kTrade, 0.4f);
				may(a_who.healer, kHealer, 0.7f);
				may(a_who.met && !a_who.follower, kAgain, 0.35f);
				may(!near_ && !a_who.healer && a_who.temper == Temper::kMocks && a_mock, kMock, 0.5f);
				may(!near_ && !a_who.healer && a_who.temper == Temper::kCares, kKind, 0.5f);
				may(!near_ && a_who.temper == Temper::kAdmires, kAdmire, 0.5f);
				may(a_dragonborn, kDragonborn, 0.15f);
			}
			// one of them at all? Then which
			float none = 1.0f, all = 0.0f;
			for (int i = 0; i < n; ++i) {
				none *= 1.0f - ways[i].often;
				all += ways[i].often;
			}
			if (n && a_role >= none) {
				float r = a_which * all;
				for (int i = 0; i < n; ++i)
					if ((r -= ways[i].often) <= 0.0f)
						return ways[i].kind;
				return ways[n - 1].kind;
			}
			if (a_who.dislikes)
				return kKinds;  // no worry from them
		}
		float all = 0.0f;
		for (float w : a_seen.of)
			all += w;
		float r = a_wound * all;
		int   last = kKinds;
		for (int k = 0; k < kKinds; ++k)
			if (a_seen.of[k] > 0.0f) {
				last = k;
				if ((r -= a_seen.of[k]) <= 0.0f)
					break;
			}
		return static_cast<Kind>(last);
	}

	// does another person near answer that, and how; kKinds: no. What is said to the player by their own is not answered
	inline Kind Answer(Kind a_said, float a_roll)
	{
		switch (a_said) {
		case kMock:
			return a_roll < 0.6f ? kReplyMock : kKinds;
		case kDislike:
		case kHealer:
		case kFollower:
		case kFriend:
		case kSpouse:
		case kHousecarl:
		case kInn:
		case kTrade:
			return kKinds;
		default:
			return a_roll < 0.35f ? kReply : kKinds;
		}
	}

	// every line of a kind that fits is said once before one comes again. -1: none fits
	class Bag
	{
	public:
		template <class Rng>
		int Next(Kind a_kind, Rng& a_rng, unsigned a_have)
		{
			std::vector<int> all, left;
			for (int i = 0; i < static_cast<int>(std::size(kLines)); ++i)
				if (kLines[i].kind == a_kind && Fits(kLines[i], a_have)) {
					all.push_back(i);
					if (!said[i])
						left.push_back(i);
				}
			if (all.empty())
				return -1;
			if (left.empty()) {
				for (int i : all) {
					said[i] = false;
					if (i != last || all.size() == 1)
						left.push_back(i);
				}
			}
			last = left[std::uniform_int_distribution<std::size_t>(0, left.size() - 1)(a_rng)];
			said[last] = true;
			return last;
		}

	private:
		std::array<bool, std::size(kLines)> said{};
		int                                 last = -1;
	};
}
