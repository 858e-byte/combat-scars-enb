// Procedural Combat Scars - old marks that melt into one patch of scarred skin (0.9.29). No game code: tools\skin_test compiles it too.
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// When there is no room left, several small pale marks near one another become one mark: a patch (Rules::kOldScars, More.hlsli 59) with
// as many pale lines as it took marks in. Never one the player keeps, a deep one, a bandaged or open one, a spell's, or one on the head.
#pragma once

#include "Magic.h"
#include "Rules.h"

#include <algorithm>
#include <vector>

namespace PCS::Melt
{
	inline constexpr float kReach = 5.5f;   // how far from the middle one, units
	inline constexpr float kLines = 14.0f;  // of one patch, at most (More.hlsli)

	inline constexpr float kPale = 2.6f;    // the age from which a mark is pale: a pink one is seen too well to change

	// claws leave four: most of them are kept
	inline float Lines(const Skin::Mark& m) { return m.chop == Rules::kOldScars ? m.deep : m.chop == Rules::kRakes ? 3.0f : 1.0f; }

	inline bool May(const Skin::Mark& m)
	{
		if (m.head || m.fate != Rules::kByRule || m.age < kPale || m.rate > 1.01f || m.strength < 0.2f || Rules::IsBruise(m) || Magic::IsZone(m.chop))
			return false;
		if (m.chop == Rules::kOldScars)
			return m.deep < kLines;
		const bool gore = m.chop >= Rules::kTorn && m.chop <= Rules::kFaceTorn;
		return !gore && m.level < Rules::kLasting && m.half <= 9.0f;
	}

	// one patch made, the best there is: how many places it gives back (0: none to make)
	inline int Once(std::vector<Skin::Mark>& io_marks, float a_today, float a_speed, bool a_real)
	{
		std::vector<std::size_t> best;
		float                    bestSpread = 0;
		for (std::size_t i = 0; i < io_marks.size(); ++i) {
			const auto& c = io_marks[i];
			if (!May(c))
				continue;
			const int                                  part = Rules::PartAt(c.at, c.face, false);
			std::vector<std::pair<float, std::size_t>> near_;
			for (std::size_t j = 0; j < io_marks.size(); ++j) {
				const auto& m = io_marks[j];
				const float far_ = Skin::Len(m.at - c.at);
				if (May(m) && m.kind == c.kind && far_ <= kReach && Skin::Dot(m.face, c.face) > 0.5f && Rules::PartAt(m.at, m.face, false) == part)
					near_.emplace_back(far_, j);
			}
			std::ranges::sort(near_);  // the middle one first
			std::vector<std::size_t> take;
			float                    lines = 0, spread = 0;
			bool                     patch = false;
			for (auto& [far_, j] : near_) {
				if (lines + Lines(io_marks[j]) > kLines)
					continue;
				lines += Lines(io_marks[j]);
				spread += far_;
				patch = patch || io_marks[j].chop == Rules::kOldScars;
				take.push_back(j);
			}
			if (take.size() < (patch ? 2u : 3u))
				continue;
			if (take.size() > best.size() || (take.size() == best.size() && spread < bestSpread)) {
				best = std::move(take);
				bestSpread = spread;
			}
		}
		if (best.empty())
			return 0;
		const auto& c = io_marks[best[0]];
		const auto  across = Skin::Cross(c.face, c.way);
		Skin::Mark  p = c;  // its place on the skin, and its number, are the middle one's
		float       lines = 0, along = 0, side = 0, age = 3.0f, strength = 0;
		for (const auto j : best) {
			const auto& m = io_marks[j];
			const auto  d = m.at - c.at;
			const float own = m.chop == Rules::kOldScars ? 1.0f : 0.5f;
			const float u = std::fabs(Skin::Dot(m.way, c.way)), v = std::fabs(Skin::Dot(m.way, across));
			along = (std::max)(along, std::fabs(Skin::Dot(d, c.way)) + own * u * (std::min)(m.half, 7.0f));
			side = (std::max)(side, std::fabs(Skin::Dot(d, across)) + own * v * (std::min)(m.half, 7.0f));
			lines += Lines(m);
			strength += Lines(m) * m.strength;
			age = (std::min)(age, m.age);
		}
		p.chop = Rules::kOldScars;
		p.half = std::clamp(along, 2.5f, 7.0f);
		p.wide = std::clamp(side, 2.0f, 7.0f);
		p.deep = lines;
		p.level = Rules::kLasting;  // a veteran's: it stays, unless the player wants no scar for life
		p.weapon = -1;
		p.family = -1;
		p.place = 0;
		p.rate = 1.0f;
		p.eased = 0;
		p.age = age;
		p.care = std::clamp(1.0f - strength / lines, 0.0f, 0.7f);  // as pale as they were
		p.strength = 1.0f - p.care;
		p.cared = Skin::kNotTold;
		Rules::SetBorn(p, a_today, a_speed, a_real);
		const int freed = static_cast<int>(best.size()) - 1;
		std::ranges::sort(best, std::greater<>{});
		for (const auto j : best)
			io_marks.erase(io_marks.begin() + static_cast<std::ptrdiff_t>(j));
		io_marks.push_back(p);
		return freed;
	}
}
