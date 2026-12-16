// Procedural Combat Scars - the maluses put on the player, and taken off (0.9.6)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// As a temporary modifier of five actor values, what is on now kept here: each second only the difference is put on. The save of
// the game keeps the modifier, ours (record 'PCSA') how much of it is ours: after a load the next second puts it right. Turned off,
// everything is taken off at the next second. Before removing the mod: turn them off, then save.
#include "MalusApply.h"

#include "Settings.h"

#include <mutex>

namespace PCS::Malus
{
	namespace
	{
		constexpr RE::ActorValue kAV[kStats]{ RE::ActorValue::kSpeedMult, RE::ActorValue::kAttackDamageMult, RE::ActorValue::kStaminaRateMult, RE::ActorValue::kMagickaRateMult,
			RE::ActorValue::kHealRateMult };
		std::array<float, kStats> g_on{};  // what is on the player now, in the actor values' own units (negative)
		std::mutex                g_lock;
		Result                    g_now;
	}

	void Update(const std::vector<Skin::Mark>& a_marks)
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player || !player->Is3DLoaded())
			return;
		const auto& set = Settings::Get();
		const auto  r = set.malus ? Of(a_marks, set.malusStrength) : Result{};
		auto*       values = player->AsActorValueOwner();
		bool        walk = false;
		for (int s = 0; s < kStats; ++s) {
			// 0.9.10: a share of the value as it is without ours, not of the base (the log of 14/12: stamina regeneration 40 of a base of 100
			// lost 25 points, 62% instead of 25%)
			const float full = values->GetBaseActorValue(kAV[s]);
			const float without = values->GetActorValue(kAV[s]) - g_on[s];
			const float base = std::isfinite(without) && std::isfinite(full) ? std::clamp(without, 0.0f, (std::max)(full, 0.0f)) : 0.0f;
			const float want = base > 0.0f ? -base * r.part[s] : 0.0f;
			const float step = want - g_on[s];
			if (std::fabs(step) < (std::max)(0.002f, std::fabs(base) * 0.004f))
				continue;
			values->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kTemporary, kAV[s], step);
			if (set.debugLog)
				logger::info("malus: {} {:.0f}% ({:.2f} of {:.2f}), now {:.2f}", kStatNames[s].en, r.part[s] * 100.0f, want, base, values->GetActorValue(kAV[s]));
			g_on[s] = want;
			walk = walk || s == kSpeed;
		}
		if (walk) {  // the walking speed is read again only when the weight carried changes
			values->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kTemporary, RE::ActorValue::kCarryWeight, 0.1f);
			values->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kTemporary, RE::ActorValue::kCarryWeight, -0.1f);
		}
		std::scoped_lock l(g_lock);
		g_now = r;
	}

	Result Current()
	{
		std::scoped_lock l(g_lock);
		return g_now;
	}

	void Reset()
	{
		g_on = {};
		std::scoped_lock l(g_lock);
		g_now = {};
	}

	void Save(SKSE::SerializationInterface* a_intfc)
	{
		if (std::ranges::all_of(g_on, [](float v) { return v == 0.0f; }))
			return;
		if (!a_intfc->OpenRecord('PCSA', 1) || !a_intfc->WriteRecordData(g_on.data(), static_cast<std::uint32_t>(sizeof(g_on))))
			logger::error("save: could not write the maluses");
	}

	void Load(SKSE::SerializationInterface* a_intfc, std::uint32_t a_version, std::uint32_t a_length)
	{
		std::array<float, kStats> on{};
		if (a_version != 1 || a_length != sizeof(on) || a_intfc->ReadRecordData(on.data(), a_length) != a_length)
			return;
		for (auto& v : on)
			v = std::isfinite(v) ? std::clamp(v, -1000.0f, 0.0f) : 0.0f;
		g_on = on;
		logger::info("load: maluses on the player: speed {:.1f}, strength {:.2f}, stamina {:.1f}, magicka {:.1f}, health {:.1f}", on[0], on[1], on[2], on[3], on[4]);
	}
}
