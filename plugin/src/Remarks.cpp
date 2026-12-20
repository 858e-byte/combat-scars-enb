// Procedural Combat Scars - people remark on the player's wounds (0.9.27)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Remarks.h"

#include "Dirt.h"
#include "RemarkPick.h"
#include "Scars.h"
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

		// what shows on the player now
		Seen Showing(RE::Actor* a_player, const std::vector<Skin::Mark>& a_marks)
		{
			std::vector<Skin::Mark> shown;
			for (auto& m : a_marks)
				if (Shows(a_player, Rules::PartAt(m.at, m.face, m.head != 0)))
					shown.push_back(m);
			return See(shown, Dirt::Foul());
		}

		// the game's factions (Skyrim.esm)
		bool In(RE::Actor* a_who, std::initializer_list<RE::FormID> a_factions)
		{
			return std::ranges::any_of(a_factions, [&](RE::FormID id) {
				auto* faction = RE::TESForm::LookupByID<RE::TESFaction>(id);
				return faction && a_who->IsInFaction(faction);
			});
		}

		Who WhoIs(RE::Actor* a_who, RE::Actor* a_player, bool a_met)
		{
			Who r;
			r.guard = In(a_who, { 0x086EEE, 0x02BE3B });                                   // IsGuard, GuardDialogue
			r.soldier = In(a_who, { 0x02BF9A, 0x02BF9B });                                 // CWImperial, CWSons
			const auto* cell = a_who->GetParentCell();
			r.inn = cell && cell->IsInteriorCell() && In(a_who, { 0x05091B, 0x0DEE93 });   // JobInnkeeper, JobInnServer, in their inn
			r.trade = !r.inn && In(a_who, { 0x051596, 0x05091D, 0x05091C, 0x051592, 0x0806A8, 0x0806A9, 0x07F6BE });  // merchant, blacksmith, apothecary, fletcher, tailor, jeweler, street vendor
			r.healer = In(a_who, { 0x05159A, 0x0ECC44, 0x0C13FD, 0x0A2526, 0x045F61 });    // JobPriest, the temples of Whiterun, Solitude, Riften, Windhelm's priests
			r.housecarl = In(a_who, { 0x0A2C8D });                                         // PlayerHousecarl
			r.spouse = In(a_who, { 0x0C6472 });                                            // PlayerMarried
			r.follower = a_who->IsPlayerTeammate();
			r.met = a_met;
			auto* base = a_who->GetActorBase();
			auto* mine = a_player->GetActorBase();
			if (auto* bond = base && mine ? RE::BGSRelationship::GetRelationship(base, mine) : nullptr) {
				using L = RE::BGSRelationship::RELATIONSHIP_LEVEL;
				const auto level = bond->level.get();
				r.friendly = level <= L::kFriend;
				r.dislikes = level >= L::kRival && !r.follower && !r.spouse;
			}
			const auto* voice = base ? base->voiceType : nullptr;
			const char* name = voice ? voice->GetFormEditorID() : nullptr;
			r.temper = TemperOf(base ? base->GetFormID() : a_who->GetFormID(), name ? name : "");
			return r;
		}

		// 0.9.39: what a line may ask of the place and of the one who speaks
		unsigned Around(RE::Actor* a_who, RE::Actor* a_player)
		{
			unsigned    b = 0;
			const auto* cell = a_player->GetParentCell();
			const bool  inside = cell && cell->IsInteriorCell();
			b |= inside ? kAsksInside : kAsksOutside;
			for (auto* l = a_player->GetCurrentLocation(); l; l = l->parentLoc) {
				if (inside && l->HasKeywordID(0x0FC1A3))  // LocTypePlayerHouse
					b |= kAsksHome;
				if (l->HasKeywordID(0x013168) || l->HasKeywordID(0x013166) || l->HasKeywordID(0x013167))  // LocTypeCity, Town, Settlement
					b |= kAsksTown;
			}
			if (const auto* sky = RE::Sky::GetSingleton(); !inside && sky && sky->currentWeather && sky->currentWeather->data.flags.any(RE::TESWeather::WeatherDataFlag::kSnow))
				b |= kAsksSnow;
			const auto* race = a_player->GetRace();
			if (const char* id = race ? race->GetFormEditorID() : nullptr; id && std::string_view(id).starts_with("Nord"))
				b |= kAsksNord;
			if (In(a_who, { 0x05091D }))  // JobBlacksmith
				b |= kAsksSmith;
			else if (In(a_who, { 0x05091C }))  // JobApothecary
				b |= kAsksApothecary;
			else if (In(a_who, { 0x051596, 0x0806A8, 0x07F6BE }))  // JobMerchant, Tailor, StreetVendor
				b |= kAsksGoods;
			return b;
		}

		bool Dragonborn()
		{
			auto* rising = RE::TESForm::LookupByID<RE::TESQuest>(0x02610C);  // MQ104, Dragon Rising: the first soul taken
			return rising && rising->IsCompleted();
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
			static std::array<RE::BGSListForm*, std::size(kVoicePlugins)> lists{};
			static bool                                                   looked = false;
			if (!looked) {
				looked = true;
				std::size_t lines = 0;
				if (auto* dh = RE::TESDataHandler::GetSingleton())
					for (std::size_t i = 0; i < lists.size(); ++i)
						if ((lists[i] = dh->LookupForm<RE::BGSListForm>(kVoiceList, kVoicePlugins[i])) != nullptr)
							lines += lists[i]->forms.size();
				logger::info("remarks: {} lines, {} of them voiced{}", std::size(kLines), lines, lines ? "" : " (no voice add-on: text only)");
			}
			const auto part = static_cast<std::size_t>(a_line / kPerPlugin);
			const auto at = static_cast<std::uint32_t>(a_line % kPerPlugin);
			if (a_line < 0 || part >= lists.size() || !lists[part] || at >= lists[part]->forms.size())
				return nullptr;
			return lists[part]->forms[at] ? lists[part]->forms[at]->As<RE::TESTopic>() : nullptr;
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

		Clock::time_point                     g_last{};
		std::unordered_map<RE::FormID, float> g_spokeOn;  // who said a word, the day of the game: once a day each
		std::vector<Pending>                  g_pending;
		Bag                                   g_bag;

		// the nearest who could speak does. a_now: the menu's, whoever spoke today, without luck
		bool Speak(RE::Actor* a_player, const Seen& a_seen, bool a_now)
		{
			auto*       lists = RE::ProcessLists::GetSingleton();
			auto*       cal = RE::Calendar::GetSingleton();
			const float today = cal ? cal->GetDaysPassed() : 0.0f;
			if (!lists)
				return false;
			struct Near
			{
				RE::Actor* who;
				float      far_;
				bool       met;
			};
			std::vector<RE::NiPointer<RE::Actor>> held;
			std::vector<Near>                     near_;
			for (auto& h : lists->highActorHandles) {
				auto a = h.get();
				if (!a || !CanSpeak(a.get(), a_player, 400.0f))
					continue;
				const auto it = g_spokeOn.find(a->GetFormID());
				const bool met = it != g_spokeOn.end() && today >= it->second + 1.0f;
				if (it != g_spokeOn.end() && !met && today >= it->second && !a_now)
					continue;
				near_.push_back({ a.get(), a->GetPosition().GetDistance(a_player->GetPosition()), met });
				held.push_back(a);
			}
			std::ranges::sort(near_, {}, &Near::far_);
			if (near_.empty() || (!a_now && Roll() > 0.6f))  // not every time one could
				return false;
			const auto& set = Settings::Get();
			const auto& one = near_.front();
			const auto  who = WhoIs(one.who, a_player, one.met);
			const auto  have = a_seen.have | Around(one.who, a_player);
			Kind        kind = kKinds;
			int         line = -1;
			for (int i = 0; i < 6 && line < 0; ++i) {  // 0.9.39: none of that kind fits here: another kind, what is seen in the end
				kind = Choose(a_seen, who, Dragonborn(), set.mockery, i < 3 ? Roll() : 0.0f, Roll(), Roll());
				line = g_bag.Next(kind, Rng(), have);
				if (kind == kKinds)
					break;
			}
			g_spokeOn[one.who->GetFormID()] = today;
			if (line < 0)
				return false;  // nothing to say: someone who dislikes the player
			g_last = Clock::now();
			logger::info("remark: kind {}, fits {:#x}{}{}{}{}{}{}{}{}{}", static_cast<int>(kind), have, who.guard ? ", guard" : "", who.soldier ? ", soldier" : "", who.inn ? ", inn" : "", who.trade ? ", trade" : "",
				who.healer ? ", healer" : "", who.follower ? ", follower" : "", who.spouse ? ", spouse" : "", who.friendly ? ", friend" : who.dislikes ? ", dislikes" : "",
				who.temper == Temper::kMocks ? ", mocks" : who.temper == Temper::kCares ? ", cares" : who.temper == Temper::kAdmires ? ", admires" : "");
			Say(one.who, line);
			const Kind answer = Answer(kind, Roll());
			if (answer != kKinds && near_.size() > 1 && near_[1].who->GetPosition().GetDistance(one.who->GetPosition()) < 300.0f)
				g_pending.push_back({ near_[1].who->CreateRefHandle(), g_bag.Next(answer, Rng(), a_seen.have | Around(near_[1].who, a_player)), Clock::now() + 3500ms });
			return true;
		}

		const std::vector<Skin::Mark>* g_marks = nullptr;  // the player's, as Tick last had them (Scars.cpp keeps them)
	}

	void Forget()
	{
		g_spokeOn.clear();
		g_pending.clear();
	}

	void Now()
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player || !player->Is3DLoaded() || !g_marks)
			return;
		const auto seen = Showing(player, *g_marks);
		const bool said = seen.any && Speak(player, seen, true);
		if (!said) {
			logger::info("remark: test, nobody spoke ({})", seen.any ? "nobody near sees the player, or nothing to say" : "no wound shows");
			RE::SendHUDMessage::ShowHUDMessage(seen.any ? (Scars::French() ? "Personne pour parler : il faut quelqu'un à moins de 6 mètres, qui te voit" : "Nobody to speak: someone must be within 6 metres and see you") :
														  (Scars::French() ? "Aucune plaie ne se voit" : "No wound shows"));
		}
	}

	void Tick(const std::vector<Skin::Mark>& a_player)
	{
		g_marks = &a_player;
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
			if (auto who = it->who.get(); who && !who->IsDead() && !who->IsInCombat() && set.remarks)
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
		if (const auto seen = Showing(player, a_player); seen.any)
			Speak(player, seen, false);
	}
}
