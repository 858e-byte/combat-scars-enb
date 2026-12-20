// Procedural Combat Scars - people remark on the player's wounds (0.9.27)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Remarks.h"

#include "Magic.h"
#include "Rules.h"
#include "Scars.h"
#include "RemarkLines.h"
#include "Settings.h"

#include <chrono>
#include <random>
#include <unordered_map>

namespace PCS::Remarks
{
	namespace
	{
		using namespace std::chrono_literals;
		using Clock = std::chrono::steady_clock;

		// what shows, by priority: the lines' kinds (RemarkLines.h, from plugin\voices\lines.tsv)
		using What = Kind;
		constexpr What kNothing = kKinds;

		struct Pending
		{
			RE::ActorHandle   who;
			int               line;
			Clock::time_point at;
		};

		std::mt19937& Rng()
		{
			static std::mt19937 r{ std::random_device{}() };
			return r;
		}
		float Roll() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(Rng()); }
		// one of that kind's lines, at random: its row in kLines (the add-on's topic of the same number)
		int Pick(Kind a_kind)
		{
			int n = 0, chosen = -1;
			for (int i = 0; i < static_cast<int>(std::size(kLines)); ++i)
				if (kLines[i].kind == a_kind && std::uniform_int_distribution<int>(0, n++)(Rng()) == 0)
					chosen = i;
			return chosen;
		}

		// may that part be seen: no armour or clothes over it
		bool Shows(RE::Actor* a_player, int a_part)
		{
			using S = RE::BGSBipedObjectForm::BipedObjectSlot;
			const auto worn = [&](S a_slot) { return a_player->GetWornArmor(a_slot) != nullptr; };
			switch (a_part) {
			case Rules::kHead: {
				auto* helmet = a_player->GetWornArmor(S::kHead);
				return !helmet || helmet->IsClothing();  // a hood, a circlet: the face shows
			}
			case Rules::kHands:
				return !worn(S::kHands);
			case Rules::kFeet:
				return !worn(S::kFeet);
			default:
				return !worn(S::kBody);
			}
		}

		// what shows most, on the player now
		What Showing(RE::Actor* a_player, const std::vector<Skin::Mark>& a_marks)
		{
			bool has[kKinds]{};
			int  seen = 0;
			for (auto& m : a_marks) {
				if (m.strength <= 0.05f || Rules::IsBruise(m))
					continue;
				const int part = Rules::PartAt(m.at, m.face, m.head != 0);
				if (!Shows(a_player, part))
					continue;
				seen += m.chop == Rules::kOldScars ? static_cast<int>(m.deep) : 1;  // a patch stands for all it took in
				const bool burn = m.family == Magic::kFire || m.family == Magic::kColdfire || m.family == Magic::kLava || m.family == Magic::kSun || m.family == Magic::kScald;
				if (m.age < 0.5f && m.level >= Rules::kSerious && m.rate <= 1.01f)
					has[kFresh] = true;
				if (burn && m.age < 2.0f)
					has[kBurn] = true;
				if (m.family == Magic::kVenom && m.age < 2.0f && m.care < 0.59f)
					has[kPoison] = true;
				if (m.rate > 1.01f && m.age < 2.0f)
					has[kBandage] = true;
				if (part == Rules::kHead && m.age >= 2.0f && m.level >= Rules::kSerious)
					has[kFace] = true;
			}
			has[kVeteran] = seen >= 8;
			for (int w = 0; w < kReply; ++w)
				if (has[w])
					return static_cast<What>(w);
			return kNothing;
		}

		// someone who could say it: near, sees the player, not busy, not hostile, a person
		bool CanSpeak(RE::Actor* a, RE::Actor* a_player, float a_most)
		{
			if (!a || a == a_player || a->IsDead() || !a->Is3DLoaded() || a->IsInCombat() || a->IsChild() || !a->HasKeywordString("ActorTypeNPC") ||
				a->IsHostileToActor(a_player) || a->GetPosition().GetDistance(a_player->GetPosition()) > a_most)
				return false;
			bool unused = false;
			return a->HasLineOfSight(a_player, unused);
		}

		// the voice add-on's topic for that line, if it is there
		RE::TESTopic* Topic(int a_line)
		{
			static RE::BGSListForm* list = nullptr;
			static bool             looked = false;
			if (!looked) {
				looked = true;
				if (auto* dh = RE::TESDataHandler::GetSingleton())
					list = dh->LookupForm<RE::BGSListForm>(kVoiceList, kVoicePlugin);
				logger::info("remarks: {}", list ? "voiced (ProceduralCombatScars - Voices.esp)" : "text only (no voice add-on)");
			}
			if (!list || a_line < 0 || static_cast<std::size_t>(a_line) >= list->forms.size())
				return nullptr;
			return list->forms[a_line] ? list->forms[a_line]->As<RE::TESTopic>() : nullptr;
		}

		// the game's own ObjectReference.Say: its voice for that voice type, its lips, its subtitle
		bool Voice(RE::Actor* a_who, RE::TESTopic* a_topic)
		{
			auto* skyrimVM = RE::SkyrimVM::GetSingleton();
			auto* vm = skyrimVM ? skyrimVM->GetVMRuntimeData().impl.get() : nullptr;
			if (!vm || !a_topic)
				return false;
			const auto handle = skyrimVM->GetVMRuntimeData().handlePolicy.GetHandleForObject(static_cast<RE::VMTypeID>(RE::Actor::FORMTYPE), a_who);
			if (!handle)
				return false;
			RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback;
			auto args = RE::MakeFunctionArguments(std::move(a_topic), static_cast<RE::Actor*>(nullptr), false);
			return vm->DispatchMethodCall2(handle, "ObjectReference", "Say", args, callback);
		}

		void Say(RE::Actor* a_who, int a_line)
		{
			if (a_line < 0)
				return;
			const auto& row = kLines[a_line];
			const char* name = a_who->GetDisplayFullName();
			const auto  text = std::format("{}: \"{}\"", name && *name ? name : "?", Scars::French() ? row.fr : row.en);
			const bool  voiced = Voice(a_who, Topic(a_line));
			if (!voiced)
				RE::SendHUDMessage::ShowHUDMessage(text.c_str());
			logger::info("remark{}: {}", voiced ? " (voiced)" : "", text);
		}

		Clock::time_point                       g_last{};
		std::unordered_map<RE::FormID, float>   g_spokeOn;  // who said a word, the day of the game: once a day each
		std::vector<Pending>                    g_pending;
	}

	void Tick(const std::vector<Skin::Mark>& a_player)
	{
		const auto& set = Settings::Get();
		auto*       player = RE::PlayerCharacter::GetSingleton();
		auto*       ui = RE::UI::GetSingleton();
		const auto  now = Clock::now();
		// an answer waiting
		for (auto it = g_pending.begin(); it != g_pending.end();) {
			if (now < it->at) {
				++it;
				continue;
			}
			if (auto who = it->who.get(); who && !who->IsDead() && set.remarks)
				Say(who.get(), it->line);
			it = g_pending.erase(it);
		}
		if (!set.remarks || !player || !player->Is3DLoaded() || a_player.empty() || player->IsInCombat() || !ui || ui->GameIsPaused() ||
			ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME) || now - g_last < std::chrono::duration<float>((std::max)(20.0f, set.remarkGap)))
			return;
		static Clock::time_point looked{};
		if (now - looked < 3s)
			return;
		looked = now;
		const What what = Showing(player, a_player);
		if (what == kNothing)
			return;
		auto* lists = RE::ProcessLists::GetSingleton();
		auto* cal = RE::Calendar::GetSingleton();
		const float today = cal ? cal->GetDaysPassed() : 0.0f;
		if (!lists)
			return;
		RE::Actor* speaker = nullptr;
		RE::Actor* other = nullptr;
		float      best = 1e9f;
		for (auto& h : lists->highActorHandles) {
			auto a = h.get();
			if (!a || !CanSpeak(a.get(), player, 400.0f))
				continue;
			const float d = a->GetPosition().GetDistance(player->GetPosition());
			if (auto it = g_spokeOn.find(a->GetFormID()); it != g_spokeOn.end() && today - it->second < 1.0f)
				continue;
			if (d < best) {
				other = speaker;
				speaker = a.get();
				best = d;
			} else if (!other)
				other = a.get();
		}
		if (!speaker || Roll() > 0.6f)  // not every time one could
			return;
		g_last = now;
		g_spokeOn[speaker->GetFormID()] = today;
		Say(speaker, Pick(what));
		if (other && other->GetPosition().GetDistance(speaker->GetPosition()) < 300.0f && Roll() < 0.35f)
			g_pending.push_back({ other->CreateRefHandle(), Pick(kReply), now + 3s });
	}
}
