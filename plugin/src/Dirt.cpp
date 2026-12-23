// Procedural Combat Scars - dirt, blood and washing, with the mods that have them (0.9.28)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Dirt.h"

#include "Infection.h"
#include "Rules.h"
#include "Scars.h"
#include "Settings.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <fstream>
#include <random>
#include <sstream>

namespace PCS::Dirt
{
	namespace
	{
		using namespace std::chrono_literals;
		using Clock = std::chrono::steady_clock;

		constexpr auto kBlood = "Dirt and Blood - Dynamic Visuals.esp"sv;
		constexpr auto kBath = "Bathing in Skyrim.esp"sv;

		// Dirt and Blood: one spell at a time tells the state. [0] clean, then 1 to 4
		std::array<RE::SpellItem*, 5> g_dirt{}, g_blood{};
		RE::TESGlobal*                g_bloodChance = nullptr;  // 0: the player wants no blood from that mod
		bool                          g_hasBlood = false;
		// Bathing in Skyrim: the player's dirt, 0 to 1
		RE::TESGlobal *g_bathOn = nullptr, *g_bathDirt = nullptr, *g_bathDirty = nullptr;
		bool           g_hasBath = false;

		struct Disease
		{
			RE::SpellItem* spell = nullptr;
			std::uint32_t  from = 0;  // bits: Infection::Kind
		};
		std::vector<Disease> g_sick;
		// 0.9.52: those the player has from a wound (kept in the save, record 'PCSD'): only they count for "at the same time, at most"
		std::vector<RE::SpellItem*> g_ours;
		std::atomic<State>          g_state{ State::kOff };
		float                       g_spared = 1.0f, g_over = 0.0f;  // since the last word in the log: the chance that nothing came, the days

		// what was seen at the last look
		float             g_day = -1.0f;      // the day of the game; < 0: no look yet
		int               g_grime = -1;       // Dirt and Blood's level, dirt or blood
		float             g_bathPeak = -1.0f;
		float             g_washedOn = -10.0f;
		int               g_bled = 0;
		Clock::time_point g_bledAt{}, g_said{};

		const char* T(const char* a_en, const char* a_fr) { return Scars::French() ? a_fr : a_en; }
		void        Tell(const char* a_text) { RE::SendHUDMessage::ShowHUDMessage(a_text); }
		float       Roll()
		{
			static std::mt19937 rng{ std::random_device{}() };
			return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng);
		}

		int Level(RE::Actor* a_who, const std::array<RE::SpellItem*, 5>& a_of)  // 0: none of 1 to 4
		{
			for (int n = 4; n > 0; --n)
				if (a_who->HasSpell(a_of[n]))
					return n;
			return 0;
		}

		// the blood of a wound, on the skin as that mod shows it. It may have raised its level for the same blow: at least that much, no more
		void Bleed(RE::Actor* a_player, int a_level)
		{
			if (!g_hasBlood || (g_bloodChance && g_bloodChance->value <= 0.0f))
				return;
			const int dirt = Level(a_player, g_dirt), blood = Level(a_player, g_blood);
			if (!dirt && !blood && !a_player->HasSpell(g_dirt[0]))
				return;  // not started in this game
			const int want = (std::max)(a_level >= Rules::kLasting ? 3 : 2, dirt);
			if (blood >= want)
				return;
			a_player->AddSpell(g_blood[want]);
			for (auto* all : { &g_dirt, &g_blood })
				for (auto* s : *all)
					if (s != g_blood[want] && a_player->HasSpell(s))
						a_player->RemoveSpell(s);
			logger::info("dirt: the wound bleeds, Dirt and Blood's blood {} -> {}", blood, want);
		}

		// washed since the last look: their dirt only goes down by water or soap
		bool Washed(RE::Actor* a_player)
		{
			bool washed = false;
			if (g_hasBlood) {
				const int now = (std::max)(Level(a_player, g_dirt), Level(a_player, g_blood));
				washed = g_grime > now && now <= 1;
				g_grime = now;
			}
			if (g_hasBath && g_bathOn->value > 0.0f) {
				const float now = g_bathDirt->value;
				if (g_bathPeak >= 0.0f && now <= g_bathPeak - 0.2f) {  // it goes down by steps, while one washes
					washed = true;
					g_bathPeak = now;
				} else
					g_bathPeak = (std::max)(g_bathPeak, now);
			}
			return washed;
		}

		bool Dirty(RE::Actor* a_player)
		{
			return (g_hasBlood && Level(a_player, g_dirt) >= 3) || (g_hasBath && g_bathOn->value > 0.0f && g_bathDirt->value >= g_bathDirty->value);
		}

		// how dirty the skin is, 0 to 1; -1: no mod tells it. Blood on it counts for half
		float HowDirty(RE::Actor* a_player)
		{
			float d = -1.0f;
			if (g_hasBlood && (a_player->HasSpell(g_dirt[0]) || Level(a_player, g_dirt) || Level(a_player, g_blood)))
				d = (std::max)(0.25f * static_cast<float>(Level(a_player, g_dirt)), 0.125f * static_cast<float>(Level(a_player, g_blood)));
			if (g_hasBath && g_bathOn->value > 0.0f)
				d = (std::max)(d, std::clamp(g_bathDirt->value, 0.0f, 1.0f));
			return d;
		}

		Infection::Rates RatesNow()
		{
			const auto&      s = Settings::Get();
			Infection::Rates r;
			r.risk = s.infectRisk;
			r.strength = s.infectStrength;
			r.bandaged = s.infectBandaged;
			r.filthy = s.infectFilthy;
			return r;
		}

		std::string Trim(std::string s)
		{
			const auto from = s.find_first_not_of(" \t\r"), to = s.find_last_not_of(" \t\r");
			return from == s.npos ? "" : s.substr(from, to - from + 1);
		}

		// [Diseases] of ProceduralCombatScarsENB_Care.ini: "Plugin|0xID = bite claws ..." (which wounds give it; all)
		void ReadDiseases()
		{
			std::ifstream in("Data\\SKSE\\Plugins\\ProceduralCombatScarsENB_Care.ini");
			auto*         data = RE::TESDataHandler::GetSingleton();
			std::string   line;
			bool          ours = false;
			int           absent = 0, bad = 0;
			g_sick.clear();
			while (std::getline(in, line)) {
				line = Trim(line.substr(0, line.find(';')));
				if (line.empty())
					continue;
				if (line[0] == '[') {
					ours = line == "[Diseases]";
					continue;
				}
				if (!ours)
					continue;
				const auto bar = line.find('|'), eq = line.find('=', bar == line.npos ? 0 : bar);
				if (bar == line.npos || eq == line.npos) {
					++bad;
					continue;
				}
				Disease            one;
				std::istringstream words(line.substr(eq + 1));
				for (std::string w; words >> w;) {
					std::ranges::transform(w, w.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
					bool known = w == "all";
					if (known)
						one.from = ~0u;
					for (int k = 0; k < Infection::kKinds; ++k)
						if (w == Infection::kInfo[k].word) {
							one.from |= 1u << k;
							known = true;
						}
					if (!known) {
						++bad;
						logger::info("dirt: [Diseases] '{}' not understood", w);
					}
				}
				one.spell = data->LookupForm<RE::SpellItem>(static_cast<RE::FormID>(std::strtoul(line.c_str() + bar + 1, nullptr, 0)), Trim(line.substr(0, bar)));
				if (!one.spell)
					++absent;
				else if (one.from)
					g_sick.push_back(one);
			}
			logger::info("dirt: {} disease(s) a wound may give, {} not in this game, {} not understood", g_sick.size(), absent, bad);
		}

		// 0.9.52: how things stand, for the menu and the log. An illness that came from elsewhere (a wolf, a trap) counted as one of a wound's:
		// with the setting at one, nothing could be caught any more, and nothing said so
		void Say(RE::Actor* a_player, float a_resist, int a_ours)
		{
			const auto& set = Settings::Get();
			g_state = !set.infects ? State::kOff : a_ours >= set.infectMost ? State::kFull : a_resist >= 1.0f ? State::kImmune : State::kMay;
			std::string now = "off in the settings";
			if (set.infects) {
				std::string ill;
				for (auto& s : g_sick)
					if (a_player->HasSpell(s.spell))
						ill += std::format("{}{} ({})", ill.empty() ? "" : ", ", s.spell->GetName(), std::ranges::contains(g_ours, s.spell) ? "of a wound" : "not of a wound");
				now = std::format("on, x {:.2f}, {} at most, resistance to disease {:.0f}%, ill of: {}{}", set.infectStrength, set.infectMost, a_resist * 100.0f, ill.empty() ? "nothing" : ill,
					g_state == State::kFull ? " - no other until it is cured" : g_state == State::kImmune ? " - immune" : "");
			}
			static std::string last;
			if (now != last)
				logger::info("infection: {}", now);
			last = std::move(now);
		}

		void Infect(RE::Actor* a_player, const std::vector<Skin::Mark>& a_marks, float a_days)
		{
			const auto& set = Settings::Get();
			std::erase_if(g_ours, [&](auto* s) { return !a_player->HasSpell(s); });  // cured
			auto*       values = a_player->AsActorValueOwner();
			const float resist = (values ? values->GetActorValue(RE::ActorValue::kResistDisease) : 0.0f) / 100.0f;
			Say(a_player, resist, static_cast<int>(g_ours.size()));
			if (!set.infects || g_state == State::kFull || a_days <= 0.0f)
				return;
			const float dirt = HowDirty(a_player);
			const auto  rates = RatesNow();
			int         open = 0;
			for (auto& m : a_marks) {  // each wound has its own luck
				const float day = Infection::ADay(m, rates, dirt);
				if (day <= 0.0f)
					continue;
				++open;
				const float now = Infection::Over(day, a_days, resist);
				g_spared *= 1.0f - now;
				if (Roll() >= now)
					continue;
				const auto                 kind = Infection::KindOf(m);
				std::vector<RE::SpellItem*> may;
				for (auto& s : g_sick)
					if ((s.from & (1u << kind)) && !a_player->HasSpell(s.spell))
						may.push_back(s.spell);
				if (may.empty())
					continue;
				auto* sick = may[(std::min)(static_cast<std::size_t>(Roll() * static_cast<float>(may.size())), may.size() - 1)];
				a_player->AddSpell(sick);
				g_ours.push_back(sick);
				g_spared = 1.0f;
				g_over = 0.0f;
				const auto& at = Rules::kPartNames[Rules::PartAt(m.at, m.face, m.head != 0)];
				logger::info("dirt: scar {} ({}, {}) is infected: {} ({:.1f}% a day, dirt {:.2f})", m.id, Infection::kInfo[kind].word, at.en, sick->GetName(), day * 100.0f, dirt);
				Tell(std::format("{} ({}): {}", T("A wound is infected", "Une plaie s'est infectée"), T(at.en, at.fr), sick->GetName()).c_str());
				return;  // one at a time
			}
			g_over += a_days;
			if (g_over >= 1.0f) {
				if (g_spared < 1.0f)
					logger::info("infection: none in {:.1f} day(s) of the game: the chance was {:.0f}% ({} wound(s) that may, dirt {:.2f})", g_over, (1.0f - g_spared) * 100.0f, open, dirt);
				g_spared = 1.0f;
				g_over = 0.0f;
			}
		}
	}

	void Connect()
	{
		auto* data = RE::TESDataHandler::GetSingleton();
		if (!data)
			return;
		constexpr std::array<RE::FormID, 5> dirt{ 0x80C, 0x806, 0x807, 0x808, 0x838 }, blood{ 0, 0x809, 0x80A, 0x80B, 0x839 };
		g_hasBlood = true;
		for (std::size_t i = 0; i < dirt.size(); ++i) {
			g_dirt[i] = data->LookupForm<RE::SpellItem>(dirt[i], kBlood);
			g_blood[i] = data->LookupForm<RE::SpellItem>(blood[i] ? blood[i] : dirt[0], kBlood);
			g_hasBlood = g_hasBlood && g_dirt[i] && g_blood[i];
		}
		g_bloodChance = data->LookupForm<RE::TESGlobal>(0x82A, kBlood);
		g_bathOn = data->LookupForm<RE::TESGlobal>(0x00C, kBath);
		g_bathDirt = data->LookupForm<RE::TESGlobal>(0xDA8, kBath);
		g_bathDirty = data->LookupForm<RE::TESGlobal>(0xDAB, kBath);
		g_hasBath = g_bathOn && g_bathDirt && g_bathDirty;
		ReadDiseases();
		logger::info("dirt: Dirt and Blood {}, Bathing in Skyrim {}", g_hasBlood ? "found" : "not there", g_hasBath ? "found" : "not there");
	}

	bool Here() { return g_hasBlood || g_hasBath; }

	bool Foul()
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		return player && (Dirty(player) || (Settings::Get().infects && std::ranges::any_of(g_sick, [&](auto& s) { return player->HasSpell(s.spell); })));
	}

	void Forget()
	{
		g_day = -1.0f;
		g_grime = -1;
		g_bathPeak = -1.0f;
		g_washedOn = -10.0f;
		g_bled = 0;
		g_ours.clear();
		g_spared = 1.0f;
		g_over = 0.0f;
	}

	State Now() { return g_state; }

	void Save(SKSE::SerializationInterface* a_intfc)
	{
		std::vector<RE::FormID> ids;
		for (auto* s : g_ours)
			ids.push_back(s->GetFormID());
		if (!ids.empty() && (!a_intfc->OpenRecord('PCSD', 1) || !a_intfc->WriteRecordData(ids.data(), static_cast<std::uint32_t>(ids.size() * 4))))
			logger::error("save: could not write the diseases of the wounds");
	}

	void Load(SKSE::SerializationInterface* a_intfc, std::uint32_t a_version, std::uint32_t a_length)
	{
		if (a_version != 1 || a_length % 4 || a_length > 1024)
			return;
		std::vector<RE::FormID> ids(a_length / 4);
		ids.resize(a_intfc->ReadRecordData(ids.data(), a_length) / 4);
		for (const auto was : ids) {
			RE::FormID id = 0;
			if (a_intfc->ResolveFormID(was, id))
				if (auto* s = RE::TESForm::LookupByID<RE::SpellItem>(id); s && !std::ranges::contains(g_ours, s))
					g_ours.push_back(s);
		}
	}

	void Bled(int a_level)
	{
		if (!g_hasBlood || !Settings::Get().dirtBlood || a_level < Rules::kSerious)
			return;
		if (!g_bled)
			g_bledAt = Clock::now();
		g_bled = (std::max)(g_bled, a_level);
	}

	void Tick(std::vector<Skin::Mark>& io_marks)
	{
		const auto& set = Settings::Get();
		if (!Here() && !set.infects) {
			g_day = -1.0f;
			g_state = State::kOff;
			if (auto* who = RE::PlayerCharacter::GetSingleton())
				Say(who, 0.0f, 0);  // off: once in the log
			return;
		}
		auto* player = RE::PlayerCharacter::GetSingleton();
		auto* cal = RE::Calendar::GetSingleton();
		if (!player || !cal || !player->Is3DLoaded() || player->IsDead())
			return;
		if (g_bled && Clock::now() - g_bledAt > 3s) {  // after that mod's own script, which answers the same blow
			Bleed(player, g_bled);
			g_bled = 0;
		}
		const float today = cal->GetDaysPassed();
		const bool  washed = Washed(player);
		const float days = g_day >= 0.0f && std::isfinite(today) ? today - g_day : 0.0f;
		if (g_day < 0.0f || days < 0.0f || !std::isfinite(today))
			g_day = std::isfinite(today) ? today : -1.0f;
		if (washed && today - g_washedOn >= 0.5f) {
			int n = 0;
			for (auto& m : io_marks)
				if (m.age < 1.0f && !Rules::IsBruise(m)) {
					Rules::Close(m, 60.0f, today, Scars::Pace(), set.realTime);
					m.cause |= Skin::Mark::kWashed;  // 0.9.41: the blood that ran from it too
					++n;
				}
			if (n) {
				g_washedOn = today;
				logger::info("dirt: washed, {} open wound(s) cleaned", n);
				Tell(T("Your wounds are clean", "Tes plaies sont propres"));
			}
		}
		if (const auto now = Clock::now(); now - g_said > 2s) {  // how it stands, without waiting for half an hour of the game
			g_said = now;
			Infect(player, io_marks, 0.0f);
		}
		if (days < 0.02f)  // by half hours of the game: a second's worth is lost in a float after some hundred days
			return;
		g_day = today;
		if (set.dirtSlows && set.healing > 0.0f && Dirty(player))
			for (auto& m : io_marks)  // half the speed; not under a bandage
				if (m.age < 2.0f && m.rate <= 1.01f && !Rules::IsBruise(m) && m.born > Skin::kNotTold * 0.5f)
					m.born = (std::min)(today, m.born + 0.5f * days);
		if (set.infects)
			Infect(player, io_marks, days);
	}

	float Risk(const Skin::Mark& a_mark)
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		return player && Settings::Get().infects ? Infection::ADay(a_mark, RatesNow(), HowDirty(player)) : 0.0f;
	}
}
