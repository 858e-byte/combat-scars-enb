// Procedural Combat Scars - people remark on the player's wounds (0.9.27)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Remarks.h"

#include "Dirt.h"
#include "Foes.h"
#include "RemarkAbout.h"
#include "RemarkPick.h"
#include "Scars.h"
#include "Settings.h"

#include <chrono>
#include <mutex>
#include <random>
#include <string_view>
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
		// 0.9.39: on a skin the game draws now; the face, unless a helmet is over it. Nothing told yet (just loaded): by what is worn
		bool Seen_(RE::Actor* a_player, const Skin::Mark& m)
		{
			const int part = Rules::PartAt(m.at, m.face, m.head != 0);
			if (part == Rules::kHead)
				return Shows(a_player, part);
			return Scars::OnShow(m.id) || Shows(a_player, part);
		}

		// what shows on the player now
		Seen Showing(RE::Actor* a_player, const std::vector<Skin::Mark>& a_marks)
		{
			std::vector<Skin::Mark> shown;
			for (auto& m : a_marks)
				if (Seen_(a_player, m))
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
			// 0.9.39: a topic whose quest does not run says nothing, and no text either (seen in game: two remarks of the voice plugins 2
			// and 3, "voiced", neither heard nor seen). Started, and this once the words are shown
			if (auto* quest = a_topic->ownerQuest; quest && !quest->IsRunning()) {
				const bool started = quest->IsStarting() || quest->Start();
				logger::info("remarks: the voice quest {:08X} '{}' was not running: {}", quest->GetFormID(), quest->GetFormEditorID() ? quest->GetFormEditorID() : "", started ? "started" : "could not be started");
				return false;
			}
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
			if (!voiced || Settings::Get().remarkText)
				RE::SendHUDMessage::ShowHUDMessage(text.c_str());
			logger::info("remark{}: {}", voiced ? " (voiced)" : "", text);
			// 0.9.42: they look at the player as they speak: one sees who it is
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (auto* process = a_who->GetActorRuntimeData().currentProcess; process && player && !a_who->IsInCombat()) {
				RE::NiPoint3 at = player->GetLookingAtLocation();
				process->SetHeadtrackTarget(a_who, at);
			}
		}

		Clock::time_point                     g_last{};
		const std::vector<Skin::Mark>*        g_marks = nullptr;  // the player's, as Tick last had them (Scars.cpp keeps them)

		// 0.9.45: the line of lines.tsv that says just that, for its voice. -1: none
		int LineOf(const std::string& a_en)
		{
			static const auto all = [] {
				std::unordered_map<std::string_view, int> m;
				for (int i = 0; i < static_cast<int>(std::size(kLines)); ++i)
					if (kLines[i].kind == kAbout)
						m.emplace(kLines[i].en, i);
				return m;
			}();
			const auto it = all.find(a_en);
			return it == all.end() ? -1 : it->second;
		}

		// 0.9.41: about one wound that shows (RemarkAbout.h). 0.9.45: voiced, but for the words that name who made it
		bool SayAbout(RE::Actor* a_who, RE::Actor* a_player, bool a_knows)
		{
			if (!g_marks)
				return false;
			std::vector<const Skin::Mark*> shown;
			for (auto& m : *g_marks)
				if (Seen_(a_player, m))
					shown.push_back(&m);
			const auto* m = RemarkAbout::Notable(shown);
			if (!m)
				return false;
			const auto  roll = static_cast<unsigned>(Rng()());
			const bool  voiced = roll % 3 != 0 && Topic(LineOf("Where did you get that scar on your face?")) != nullptr;  // with the voices, who made it is seldom named
			const auto  said = RemarkAbout::About(*m, Rules::PartAt(m->at, m->face, m->head != 0), roll, a_knows, voiced);
			if (const int line = LineOf(said.en); line >= 0) {
				logger::info("remark about scar {}", m->id);
				Say(a_who, line);
				return true;
			}
			const char* name = a_who->GetDisplayFullName();
			const auto  text = std::format("{}: \"{}\"", name && *name ? name : "?", Scars::French() ? said.fr : said.en);
			RE::SendHUDMessage::ShowHUDMessage(text.c_str());
			logger::info("remark about scar {}: {}", m->id, text);
			return true;
		}
		struct Spoke
		{
			float             day = 0.0f;  // of the game: another day, they may say "again"
			Clock::time_point at{};
		};
		std::unordered_map<RE::FormID, Spoke> g_spokeOn;  // who said a word, and when
		// 0.9.42: the wounds just made on the player, for who fights there
		struct Fresh
		{
			Skin::Mark        mark;
			RE::FormID        by = 0;
			Clock::time_point at;
			int               open = 0;  // g_struck: how many open wounds they have
			bool              mine = false;  // g_struck: made by the player
		};
		std::mutex         g_freshLock;
		std::vector<Fresh> g_fresh;
		std::vector<Fresh> g_struck;     // 0.9.44: made by the player on others, or by anyone on a follower; by: who has it
		Clock::time_point  g_lastHurt{}, g_lastMate{};
		Clock::time_point  g_lastFight{};   // the last word said in a fight
		Clock::time_point  g_foughtAt{};    // when the fight that wounded the player was last seen going on
		bool               g_hurtIn = false;  // that fight wounded the player: someone near speaks once it is over
		std::vector<Pending>                  g_pending;
		Bag                                   g_bag;

		// the nearest who could speak does. a_now: the menu's, whoever spoke today, without luck
		// a_only: that one, who has just come up to the player (0.9.39), else the nearest. a_now: the menu's test
		bool Speak(RE::Actor* a_player, const Seen& a_seen, bool a_now, RE::Actor* a_only = nullptr, bool a_after = false)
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
				if (!a || (a_only && a.get() != a_only) || !CanSpeak(a.get(), a_player, 400.0f))
					continue;
				const auto it = g_spokeOn.find(a->GetFormID());
				const bool met = it != g_spokeOn.end() && today >= it->second.day + 1.0f;
				if (it != g_spokeOn.end() && !a_now && !a_after && Clock::now() - it->second.at < std::chrono::duration<float>(Settings::Get().remarkSame))
					continue;
				near_.push_back({ a.get(), a->GetPosition().GetDistance(a_player->GetPosition()), met });
				held.push_back(a);
			}
			std::ranges::sort(near_, {}, &Near::far_);
			if (near_.empty() || (!a_now && !a_after && Roll() > (a_only ? Settings::Get().remarkGreet : Settings::Get().remarkChance)))  // not every time one could
				return false;
			const auto& set = Settings::Get();
			// 0.9.42: the nearest who has something to say, not only the nearest
			for (std::size_t n = 0; n < near_.size(); ++n) {
				const auto& one = near_[n];
				const auto  who = WhoIs(one.who, a_player, one.met);
				const auto  have = a_seen.have | Around(one.who, a_player);
				// 0.9.41: now and then, a word on the one wound that catches the eye (never a mocker's: theirs are the general ones)
				if (set.remarkAbout > 0.0f && who.temper != Temper::kMocks && Roll() < set.remarkAbout && SayAbout(one.who, a_player, who.follower || who.spouse)) {
					g_spokeOn[one.who->GetFormID()] = { today, Clock::now() };
					g_last = Clock::now();
					return true;
				}
				Kind        kind = kKinds;
				int         line = -1;
				for (int i = 0; i < 6 && line < 0; ++i) {  // 0.9.39: none of that kind fits here: another kind, what is seen in the end
					kind = Choose(a_seen, who, Dragonborn(), set.mockery, i < 3 ? Roll() : 0.0f, Roll(), Roll());
					line = g_bag.Next(kind, Rng(), have);
					if (kind == kKinds)
						break;
				}
				if (line < 0)
					continue;  // nothing to say: someone who dislikes the player
				g_spokeOn[one.who->GetFormID()] = { today, Clock::now() };
				g_last = Clock::now();
				logger::info("remark: kind {}, fits {:#x}{}{}{}{}{}{}{}{}{}", static_cast<int>(kind), have, who.guard ? ", guard" : "", who.soldier ? ", soldier" : "", who.inn ? ", inn" : "", who.trade ? ", trade" : "",
					who.healer ? ", healer" : "", who.follower ? ", follower" : "", who.spouse ? ", spouse" : "", who.friendly ? ", friend" : who.dislikes ? ", dislikes" : "",
					who.temper == Temper::kMocks ? ", mocks" : who.temper == Temper::kCares ? ", cares" : who.temper == Temper::kAdmires ? ", admires" : "");
				Say(one.who, line);
				const Kind answer = Answer(kind, Roll());
				if (answer != kKinds && near_.size() > n + 1 && near_[n + 1].who->GetPosition().GetDistance(one.who->GetPosition()) < 300.0f)
					g_pending.push_back({ near_[n + 1].who->CreateRefHandle(), g_bag.Next(answer, Rng(), a_seen.have | Around(near_[n + 1].who, a_player)), Clock::now() + 3500ms });
				return true;
			}
			return false;
		}

		// 0.9.42: a wound just made in a fight: the one who made it taunts, or a follower near calls out. Nobody else is asked to see it: they fight
		void Fight(RE::Actor* a_player)
		{
			std::vector<Fresh> fresh;
			{
				std::scoped_lock l(g_freshLock);
				fresh.swap(g_fresh);
			}
			const auto  now = Clock::now();
			const auto& set = Settings::Get();
			std::erase_if(fresh, [&](const Fresh& f) { return now - f.at > 4s; });  // a menu was open: too late to speak of it
			if (fresh.empty() || a_player->IsDead())
				return;
			g_hurtIn = true;
			g_foughtAt = now;
			if (!set.remarkFight || now - g_lastFight < std::chrono::duration<float>(set.remarkFightGap) || now - g_lastHurt < 4s || now - g_lastMate < 4s)
				return;
			const auto& f = *std::ranges::max_element(fresh, {}, [](const Fresh& x) { return 100.0f * static_cast<float>(x.mark.level) + x.mark.half; });
			const auto person = [&](RE::Actor* a) { return a && a != a_player && !a->IsDead() && a->Is3DLoaded() && !a->IsChild() && a->HasKeywordString("ActorTypeNPC"); };
			const auto away = [&](const RE::NiPointer<RE::Actor>& a) { return a->GetPosition().GetDistance(a_player->GetPosition()); };
			std::vector<RE::NiPointer<RE::Actor>> foes, friends;
			if (auto* lists = RE::ProcessLists::GetSingleton())
				for (auto& h : lists->highActorHandles)
					if (auto a = h.get(); person(a.get()) && away(a) <= 1500.0f) {
						if (a->IsPlayerTeammate())
							friends.push_back(a);
						else if (set.mockery && a->IsInCombat() && a->IsHostileToActor(a_player))
							foes.push_back(a);
					}
			const bool  ally = !friends.empty() && (foes.empty() || Roll() < 0.5f);
			const auto& from = ally ? friends : foes;
			if (from.empty()) {
				logger::info("remark in a fight: nobody to speak (no follower near, no person against you)");
				g_lastFight = now;
				return;
			}
			auto it = std::ranges::min_element(from, {}, away);
			if (!ally)
				if (const auto by = std::ranges::find_if(from, [&](const auto& a) { return a->GetFormID() == f.by; }); by != from.end())
					it = by;
			// how the player stands: many open wounds, little health left
			unsigned have = InFight(f.mark);
			if (g_marks && std::ranges::count_if(*g_marks, [](const Skin::Mark& m) { return m.age < 1.0f && !Rules::IsBruise(m) && m.rate <= 1.01f; }) >= 4)
				have |= kAsksMany;
			if (auto* v = a_player->AsActorValueOwner(); v->GetActorValue(RE::ActorValue::kHealth) < v->GetPermanentActorValue(RE::ActorValue::kHealth) / 3.0f)
				have |= kAsksWeak;
			if (const auto* race = a_player->GetRace(); race && race->GetFormEditorID() && std::string_view(race->GetFormEditorID()).starts_with("Nord"))
				have |= kAsksNord;
			const bool hard = f.mark.level >= Rules::kSerious && !Rules::IsBruise(f.mark);
			const int  line = g_bag.Next(ally ? (hard ? kAllyHard : kAlly) : (hard ? kFoeHard : kFoe), Rng(), have);
			if (line < 0)
				return;
			g_lastFight = now;
			logger::info("remark in a fight: scar {}, {}{}, fits {:#x}", f.mark.id, ally ? "a follower" : "an enemy", hard ? ", serious" : "", have);
			Say(it->get(), line);
		}

		// 0.9.44: the enemy the player has just wounded reacts: by the wound, what made it, and what is left of them
		// 0.9.45: a follower too, whoever did it; and who has given up begs, or cries out as they run
		void Hurt(RE::Actor* a_player)
		{
			std::vector<Fresh> fresh;
			{
				std::scoped_lock l(g_freshLock);
				fresh.swap(g_struck);
			}
			const auto  now = Clock::now();
			const auto& set = Settings::Get();
			std::erase_if(fresh, [&](const Fresh& f) { return now - f.at > 4s; });
			if (fresh.empty() || now - g_lastFight < 4s)  // not over a taunt
				return;
			const auto since = [&](Clock::time_point a_last, float a_gap) { return now - a_last >= std::chrono::duration<float>(a_gap); };
			const bool foes = set.remarkHurt && since(g_lastHurt, set.remarkHurtGap) && since(g_lastMate, 4.0f);
			const bool mates = set.remarkMate && since(g_lastMate, set.remarkMateGap) && since(g_lastHurt, 4.0f);
			if (!foes && !mates)
				return;
			std::ranges::sort(fresh, std::ranges::greater{}, [](const Fresh& x) { return 100.0f * static_cast<float>(x.mark.level) + x.mark.half; });
			for (auto& f : fresh) {
				auto* form = RE::TESForm::LookupByID<RE::Actor>(f.by);
				const RE::NiPointer<RE::Actor> who{ form };
				if (!who || who.get() == a_player || who->IsDead() || !who->Is3DLoaded() || who->IsChild() || !who->HasKeywordString("ActorTypeNPC") ||
					who->GetPosition().GetDistance(a_player->GetPosition()) > 1500.0f || who->AsActorState()->IsBleedingOut())
					continue;
				const bool mate = who->IsPlayerTeammate();
				const int  gave = mate ? 0 : Foes::GaveUp(f.by);
				if (!(mate ? mates : foes && f.mine && who->IsHostileToActor(a_player)))
					continue;
				unsigned have = InFight(f.mark);
				if (f.open >= 4)
					have |= kAsksMany;
				if (auto* v = who->AsActorValueOwner(); v->GetActorValue(RE::ActorValue::kHealth) < v->GetPermanentActorValue(RE::ActorValue::kHealth) / 3.0f)
					have |= kAsksWeak;
				const bool hard = f.mark.level >= Rules::kSerious && !Rules::IsBruise(f.mark);
				const int  line = g_bag.Next(mate ? (f.mine ? kMateYou : hard ? kMateHard : kMate) : gave == 1 ? kYield : gave == 2 ? kFlee : hard ? kHurtHard : kHurt, Rng(), have);
				if (line < 0)
					continue;
				(mate ? g_lastMate : g_lastHurt) = now;
				logger::info("remark of {} wounded: {:08X}, scar {}{}, fits {:#x}", !mate ? "an enemy" : f.mine ? "a follower, by the player," : "a follower", f.by, f.mark.id, hard ? ", serious" : "", have);
				Say(who.get(), line);
				return;
			}
		}
	}

	void Forget()
	{
		g_spokeOn.clear();
		g_pending.clear();
		g_hurtIn = false;
		g_last = g_lastFight = g_lastHurt = g_lastMate = {};
		std::scoped_lock l(g_freshLock);
		g_fresh.clear();
		g_struck.clear();
	}

	void Wounded(const Skin::Mark& a_mark, RE::FormID a_by)
	{
		if (!Settings::Get().remarks)
			return;
		std::scoped_lock l(g_freshLock);
		if (g_fresh.size() < 32)
			g_fresh.push_back({ a_mark, a_by, Clock::now() });
	}

	void Struck(const Skin::Mark& a_mark, RE::FormID a_who, int a_open, RE::FormID a_by)
	{
		if (!Settings::Get().remarks)
			return;
		std::scoped_lock l(g_freshLock);
		if (g_struck.size() < 32)
			g_struck.push_back({ a_mark, a_who, Clock::now(), a_open, a_by == 0x14 });
	}

	void GaveUp(RE::Actor* a_who, bool a_runs)
	{
		if (!Settings::Get().remarks || !Settings::Get().remarkHurt)
			return;
		g_lastHurt = Clock::now();
		Say(a_who, g_bag.Next(a_runs ? kFlee : kYield, Rng(), 0));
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
		if (!set.remarks || !player || !player->Is3DLoaded() || !ui || ui->GameIsPaused())
			return;
		Hurt(player);  // 0.9.44: before the player's own wounds are asked for: they may have none
		if (a_player.empty())
			return;
		Fight(player);
		if (player->IsInCombat()) {
			if (g_hurtIn)
				g_foughtAt = now;
			return;
		}
		// 0.9.42: a fight has just wounded the player: someone near speaks of it soon, whoever spoke before, without the usual wait
		if (g_hurtIn && now - g_foughtAt > 90s)
			g_hurtIn = false;
		const bool after = g_hurtIn && now - g_foughtAt > 4s;
		if (ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME) || (!after && now - g_last < std::chrono::duration<float>((std::max)(20.0f, set.remarkGap))))
			return;
		static Clock::time_point looked{};
		if (now - looked < 3s)
			return;
		looked = now;
		if (const auto seen = Showing(player, a_player); seen.any && Speak(player, seen, false, nullptr, after) && after) {
			g_hurtIn = false;
			logger::info("remark: the first after the fight");
		}
	}

	// 0.9.39: as the game's own people do, one may say a word as the player comes up to them: looked at, near, a moment. Main thread,
	// about once a second (Scars::Tick); its own chance, and the shortest gap (20 s) instead of the setting's
	void Greet(const std::vector<Skin::Mark>& a_player)
	{
		static RE::FormID        on = 0;
		static Clock::time_point since{};
		static std::unordered_map<RE::FormID, Clock::time_point> tried;
		const auto&              set = Settings::Get();
		auto*                    player = RE::PlayerCharacter::GetSingleton();
		auto*                    ui = RE::UI::GetSingleton();
		auto*                    pick = RE::CrosshairPickData::GetSingleton();
		const auto               now = Clock::now();
		RE::NiPointer<RE::TESObjectREFR> ref = pick ? pick->target.get() : nullptr;
		auto*                    who = ref ? ref->As<RE::Actor>() : nullptr;
		if (!who || !set.remarks || set.remarkGreet <= 0.0f || !player || a_player.empty() || player->IsInCombat() || !ui || ui->GameIsPaused() ||
			ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME) || !CanSpeak(who, player, 250.0f)) {
			on = 0;
			return;
		}
		if (who->GetFormID() != on) {
			on = who->GetFormID();
			since = now;
			return;
		}
		if (now - since < 1s || now - g_last < 20s)
			return;
		if (const auto it = tried.find(on); it != tried.end() && now - it->second < 10min)
			return;  // one look is one chance
		if (tried.size() > 256)
			tried.clear();
		tried[on] = now;
		if (const auto seen = Showing(player, a_player); seen.any)
			Speak(player, seen, false, who);
	}
}
