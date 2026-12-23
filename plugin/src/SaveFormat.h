// Procedural Combat Scars - the co-save record 'PCSM', with no game code (tools\skin_test compiles it too).
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
// Count (u32), size of one mark (u32), then each mark field by field. Version 2 (0.2.0) adds its fields at the end of each mark:
// the size tells which are there, so that a save of the 0.1 is read too.
#pragma once

#include "Skin.h"

namespace PCS::SaveFormat
{
	inline constexpr std::uint32_t kVersion = 4, kMost = 256;  // 0.9.34 adds a field and keeps 4: the size of one mark tells, an older DLL still reads it

	template <class F>
	void Fields(Skin::Mark& m, F&& f)
	{
		f(m.kind);
		f(m.v);
		f(m.w);
		f(m.ends);
		f(m.span);
		f(m.turn);
		f(m.at);
		f(m.way);
		f(m.face);
		f(m.half);
		f(m.wide);
		f(m.deep);
		f(m.age);
		f(m.seed);
		f(m.strength);
		f(m.chop);
		f(m.id);
		f(m.place);
	}
	template <class F>
	void More(Skin::Mark& m, F&& f)  // version 2
	{
		f(m.level);
		f(m.fate);
		f(m.weapon);
		f(m.head);
		f(m.born);
	}
	template <class F>
	void Most(Skin::Mark& m, F&& f)  // version 3
	{
		f(m.from);
		f(m.family);
	}
	template <class F>
	void Care(Skin::Mark& m, F&& f)  // version 4
	{
		f(m.rate);
		f(m.care);
		f(m.cared);
	}
	template <class F>
	void Dressing(Skin::Mark& m, F&& f)  // 0.9.34
	{
		f(m.eased);
	}
	template <class F>
	void Story(Skin::Mark& m, F&& f)  // 0.9.41: what made it
	{
		f(m.by);
		f(m.with);
		f(m.where);
		f(m.when);
		f(m.cause);
		f(m.wrapped);
	}
	inline std::uint32_t SizeOfOne(int a_version)
	{
		Skin::Mark    m;
		std::uint32_t n = 0;
		auto          add = [&](auto& x) { n += static_cast<std::uint32_t>(sizeof(x)); };
		Fields(m, add);
		if (a_version >= 2)
			More(m, add);
		if (a_version >= 3)
			Most(m, add);
		if (a_version >= 4)
			Care(m, add);
		if (a_version >= 5)
			Dressing(m, add);
		if (a_version >= 6)
			Story(m, add);
		return n;
	}

	inline std::vector<std::uint8_t> Write(std::vector<Skin::Mark> a_marks)
	{
		std::vector<std::uint8_t> out;
		auto                      put = [&](const auto& x) {
			const auto* p = reinterpret_cast<const std::uint8_t*>(&x);
			out.insert(out.end(), p, p + sizeof(x));
		};
		if (a_marks.size() > kMost)
			a_marks.resize(kMost);
		put(static_cast<std::uint32_t>(a_marks.size()));
		put(SizeOfOne(6));
		for (auto& m : a_marks) {
			Fields(m, [&](auto& x) { put(x); });
			More(m, [&](auto& x) { put(x); });
			Most(m, [&](auto& x) { put(x); });
			Care(m, [&](auto& x) { put(x); });
			Dressing(m, [&](auto& x) { put(x); });
			Story(m, [&](auto& x) { put(x); });
		}
		return out;
	}

	// what cannot be right is left out, never guessed; o_bad says how many
	inline std::vector<Skin::Mark> Read(const std::vector<std::uint8_t>& a_in, int& o_bad)
	{
		std::vector<Skin::Mark> out;
		std::size_t             at = 0;
		o_bad = 0;
		auto take = [&](auto& x) {
			if (a_in.size() - at < sizeof(x))
				return false;
			std::memcpy(&x, a_in.data() + at, sizeof(x));
			at += sizeof(x);
			return true;
		};
		std::uint32_t n = 0, size = 0;
		if (!take(n) || !take(size) || n > kMost || size < SizeOfOne(1) || size > 4096) {
			o_bad = a_in.empty() ? 0 : 1;
			return out;
		}
		for (std::uint32_t i = 0; i < n; ++i) {
			Skin::Mark        m;
			const std::size_t start = at;
			if (a_in.size() - at < size) {
				o_bad += static_cast<int>(n - i);
				break;
			}
			Fields(m, [&](auto& x) { take(x); });
			if (size >= SizeOfOne(2))
				More(m, [&](auto& x) { take(x); });
			if (size >= SizeOfOne(3))
				Most(m, [&](auto& x) { take(x); });
			if (size >= SizeOfOne(4))
				Care(m, [&](auto& x) { take(x); });
			if (size >= SizeOfOne(5))
				Dressing(m, [&](auto& x) { take(x); });
			if (size >= SizeOfOne(6))
				Story(m, [&](auto& x) { take(x); });
			at = start + size;
			const float all[]{ m.w[0], m.w[1], m.w[2], m.span, m.turn[0], m.turn[1], m.half, m.wide, m.deep, m.age, m.seed, m.strength, m.born, m.rate, m.care, m.cared };
			const bool  fine = std::all_of(std::begin(all), std::end(all), [](float x) { return std::isfinite(x); }) && Skin::Sane(m.at) && std::fabs(Skin::Len(m.way) - 1) < 0.05f &&
			                  std::fabs(Skin::Len(m.face) - 1) < 0.05f && m.half > 0.05f && m.half < 80 && std::isfinite(Skin::Dot(m.from, m.from)) && m.wide > 0 && m.wide < 10 && (m.chop <= 30 || (m.chop >= 40 && m.chop < 220));  // 26 to 28 (0.9.7), 29 and 30 (0.9.14), 40 to 58 (0.9.8), 100 to 219 (0.9.9)
			if (!fine) {
				++o_bad;
				continue;
			}
			m.age = std::clamp(m.age, 0.0f, 3.0f);
			m.strength = std::clamp(m.strength, 0.0f, 1.0f);
			m.deep = m.chop >= 5 && m.chop < 21 ? std::clamp(m.deep, 0.0f, 511.0f) : std::clamp(m.deep, 0.5f, 20.0f);  // a spell's reach + 8 x covered + 256: along a cut (0.9.4)
			m.family = m.family < -1 || m.family > 63 ? -1 : m.family;
			m.level = (std::min)(m.level, 2u);
			m.rate = std::clamp(m.rate, 1.0f, 6.0f);
			m.care = std::clamp(m.care, 0.0f, 1.0f);
			m.head = m.head ? 1 : 0;
			m.eased = m.eased == 1 && m.rate > 1.01f ? 1 : 0;
			m.fate = m.fate > 2 ? 0 : m.fate;
			for (auto* text : { m.by.data(), m.with.data(), m.where.data() })
				text[39] = 0;  // always ended
			m.when.back() = 0;
			m.cause &= Skin::Mark::kSilver | Skin::Mark::kWashed;
			m.wrapped = std::isfinite(m.wrapped) ? m.wrapped : Skin::kNotTold;
			out.push_back(m);
		}
		return out;
	}
}
