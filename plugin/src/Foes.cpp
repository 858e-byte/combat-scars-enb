// Procedural Combat Scars - the wounded fight as wounded: enemies slower, weaker, some give up (0.9.45)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// As the player's maluses (MalusApply.cpp): temporary modifiers, what is on each kept here and in the save (record 'PCSB'), only the
// difference put on. Healed, gone, dead or turned off: taken off at the next second. Who gave up starts no fight for three days of the
// game; struck again, they run. Never a follower, nor anyone the story needs.
#include "Foes.h"

#include "FoeRules.h"
#include "Remarks.h"
#include "Settings.h"

#include <array>
#include <cmath>
#include <random>
#include <unordered_map>
#include <unordered_set>

namespace PCS::Foes
{
	namespace
	{
		constexpr RE::ActorValue kAV[kValues]{ RE::ActorValue::kSpeedMult, RE::ActorValue::kAttackDamageMult, RE::ActorValue::kAggression, RE::ActorValue::kConfidence };
		constexpr float          kDays = 3.0f;
		struct State
		{
			std::array<float, kValues> on{};  // what is on them now, in the values' own units (negative)
			int                        way = kFights;
			float                      until = 0.0f;  // the day of the game they are as before again
		};
		std::unordered_map<RE::FormID, State> g_on;
		std::unordered_set<RE::FormID>        g_asked;  // whether they give up: once each

		float Roll()
		{
			static std::mt19937 r{ std::random_device{}() };
			return std::uniform_real_distribution<float>(0.0f, 1.0f)(r);
		}
		float Today()
		{
			auto* cal = RE::Calendar::GetSingleton();
			return cal ? cal->GetDaysPassed() : 0.0f;
		}

		void Put(RE::Actor* a_who, State& io, int a_value, float a_part)
		{
			auto*       values = a_who->AsActorValueOwner();
			const float without = values->GetActorValue(kAV[a_value]) - io.on[a_value];
			const float want = a_part > 0.0f && std::isfinite(without) && without > 0.0f ? -without * a_part : 0.0f;
			const float step = want - io.on[a_value];
			if (step == 0.0f || (want != 0.0f && std::fabs(step) < std::fabs(without) * 0.01f))
				return;
			values->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kTemporary, kAV[a_value], step);
			io.on[a_value] = want;
			if (a_value == kSpeed) {  // the speed is read again only when the weight carried changes
				values->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kTemporary, RE::ActorValue::kCarryWeight, 0.1f);
				values->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kTemporary, RE::ActorValue::kCarryWeight, -0.1f);
			}
			if (Settings::Get().debugLog)
				logger::info("wounded {:08X} '{}': {} {:.2f} of {:.2f}", a_who->GetFormID(), a_who->GetDisplayFullName() ? a_who->GetDisplayFullName() : "?",
					a_value == kSpeed ? "speed" : a_value == kBlows ? "blows" : a_value == kAggression ? "aggression" : "confidence", want, without);
		}
		bool Nothing(const State& s)
		{
			return s.way == kFights && std::ranges::all_of(s.on, [](float v) { return v == 0.0f; });
		}

		// someone who may give up: a person like another, who fights the player's side
		bool MayGiveUp(RE::Actor* a, RE::Actor* a_player)
		{
			auto* base = a->GetActorBase();
			return base && a->IsInCombat() && a->IsHostileToActor(a_player) && a->HasKeywordString("ActorTypeNPC") && !a->HasKeywordString("ActorTypeUndead") && !a->HasKeywordString("ActorTypeDaedra") &&
			       !a->HasKeywordString("ActorTypeGhost") && !a->IsChild() && !a->IsGuard() && !a->IsEssential() && !a->IsProtected() && !base->IsUnique() && !a->IsSummoned() && !a->IsCommandedActor() &&
			       !a->AsActorState()->IsBleedingOut();
		}

		void GiveUp(RE::Actor* a, State& io, Way a_way)
		{
			io.way = a_way;
			io.until = Today() + kDays;
			Put(a, io, kConfidence, 1.0f);
			if (a_way == kYields) {
				Put(a, io, kAggression, 1.0f);
				if (auto* lists = RE::ProcessLists::GetSingleton()) {
					for (auto& h : lists->highActorHandles)  // the player's own leave them alone too
						if (auto mate = h.get(); mate && mate->IsPlayerTeammate() && mate->GetActorRuntimeData().currentCombatTarget.get().get() == a)
							mate->StopCombat();
					lists->StopCombatAndAlarmOnActor(a, false);
				}
				a->StopCombat();
				a->DrawWeaponMagicHands(false);
			}
			logger::info("wounded {:08X} '{}': {}", a->GetFormID(), a->GetDisplayFullName() ? a->GetDisplayFullName() : "?", a_way == kYields ? "yields" : "runs");
			Remarks::GaveUp(a, a_way == kRuns);
		}
	}

	void Tick(const std::vector<One>& a_there)
	{
		const auto& set = Settings::Get();
		auto*       player = RE::PlayerCharacter::GetSingleton();
		if (!player)
			return;
		std::unordered_set<RE::FormID> seen;
		if (set.foes)
			for (auto& [who, marks] : a_there) {
				if (!who || who->IsDead() || who->IsPlayerTeammate())
					continue;
				const auto id = who->GetFormID();
				seen.insert(id);
				const auto t = Of(*marks, set.foeStrength);
				if (t.speed <= 0.0f && t.blows <= 0.0f && !g_on.contains(id) && set.foeYield <= 0.0f)
					continue;
				auto& s = g_on[id];
				Put(who, s, kSpeed, t.speed);
				Put(who, s, kBlows, t.blows);
				if (s.way == kFights && set.foeYield > 0.0f && !g_asked.contains(id) && MayGiveUp(who, player)) {
					auto*       v = who->AsActorValueOwner();
					const float full = v->GetPermanentActorValue(RE::ActorValue::kHealth);
					if (full > 0.0f && AtTheEnd(*marks, v->GetActorValue(RE::ActorValue::kHealth) / full)) {
						if (g_asked.size() > 1024)
							g_asked.clear();
						g_asked.insert(id);
						if (const auto way = Decide(*marks, v->GetActorValue(RE::ActorValue::kConfidence), set.foeYield, Roll(), Roll()); way != kFights)
							GiveUp(who, s, way);
					}
				}
			}
		const float today = Today();
		for (auto it = g_on.begin(); it != g_on.end();) {
			auto&      s = it->second;
			auto*      who = RE::TESForm::LookupByID<RE::Actor>(it->first);
			const bool over = !set.foes || (who && who->IsPlayerTeammate()) || today >= s.until;
			if (!who || who->IsDead()) {
				it = g_on.erase(it);
				continue;
			}
			if (!seen.contains(it->first)) {
				Put(who, s, kSpeed, 0.0f);
				Put(who, s, kBlows, 0.0f);
			}
			if (s.way != kFights && over) {
				Put(who, s, kAggression, 0.0f);
				Put(who, s, kConfidence, 0.0f);
				s.way = kFights;
			}
			if (Nothing(s))
				it = g_on.erase(it);
			else
				++it;
		}
	}

	int GaveUp(RE::FormID a_who)
	{
		const auto it = g_on.find(a_who);
		return it == g_on.end() ? 0 : it->second.way;
	}

	void Reset()
	{
		g_on.clear();
		g_asked.clear();
	}

	// each: who, the four values, how they gave up, until when
	void Save(SKSE::SerializationInterface* a_intfc)
	{
		std::vector<std::uint32_t> out;
		for (auto& [id, s] : g_on) {
			if (Nothing(s))
				continue;
			out.push_back(id);
			for (float v : s.on)
				out.push_back(std::bit_cast<std::uint32_t>(v));
			out.push_back(static_cast<std::uint32_t>(s.way));
			out.push_back(std::bit_cast<std::uint32_t>(s.until));
		}
		if (!out.empty() && (!a_intfc->OpenRecord('PCSB', 1) || !a_intfc->WriteRecordData(out.data(), static_cast<std::uint32_t>(out.size() * 4))))
			logger::error("save: could not write what wounds take from the others");
	}

	void Load(SKSE::SerializationInterface* a_intfc, std::uint32_t a_version, std::uint32_t a_length)
	{
		constexpr std::size_t kEach = 3 + kValues;
		if (a_version != 1 || a_length % (kEach * 4) || a_length > (1u << 20))
			return;
		std::vector<std::uint32_t> in(a_length / 4);
		in.resize(a_intfc->ReadRecordData(in.data(), a_length) / 4);
		for (std::size_t i = 0; i + kEach <= in.size(); i += kEach) {
			RE::FormID now = 0;
			if (!a_intfc->ResolveFormID(in[i], now) || !now)
				continue;
			State s;
			for (int v = 0; v < kValues; ++v) {
				const float x = std::bit_cast<float>(in[i + 1 + v]);
				s.on[v] = std::isfinite(x) ? std::clamp(x, -1000.0f, 0.0f) : 0.0f;
			}
			s.way = std::clamp(static_cast<int>(in[i + 1 + kValues]), 0, 2);
			const float until = std::bit_cast<float>(in[i + 2 + kValues]);
			s.until = std::isfinite(until) ? until : 0.0f;
			g_on[now] = s;
		}
		logger::info("load: wounds weigh on {} other(s)", g_on.size());
	}
}
