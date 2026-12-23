// Procedural Combat Scars - a healer tends the player's wounds for gold (0.9.41)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Healer.h"

#include "Scars.h"
#include "Settings.h"

#include <mutex>

namespace PCS::Healer
{
	namespace
	{
		std::mutex g_lock;
		Offer      g_offer;

		const char* T(const char* a_en, const char* a_fr) { return Scars::French() ? a_fr : a_en; }

		// a temple's priest (the factions Remarks.cpp knows), or one who sells potions and ingredients (an apothecary's vendor faction)
		bool Heals(RE::Actor* a)
		{
			bool yes = false;
			a->VisitFactions([&](RE::TESFaction* f, std::int8_t a_rank) {
				if (!f || a_rank < 0)
					return false;
				const auto id = f->GetFormID();
				if (id == 0x05159A || id == 0x0ECC44 || id == 0x0C13FD || id == 0x0A2526 || id == 0x045F61)
					yes = true;  // JobPriest, the temples of Whiterun, Solitude, Riften, Windhelm's priests
				else if (f->IsVendor() && f->vendorData.vendorSellBuyList && !f->vendorData.vendorValues.notBuySell) {
					auto*      data = RE::TESDataHandler::GetSingleton();
					auto*      ingredient = data ? data->LookupForm(0x8CDEB, "Skyrim.esm") : nullptr;
					auto*      potion = data ? data->LookupForm(0x8CDEC, "Skyrim.esm") : nullptr;
					const auto list = f->vendorData.vendorSellBuyList;
					yes = yes || (ingredient && potion && list->HasForm(ingredient) && list->HasForm(potion));
				}
				return yes;  // true: stop
			});
			return yes;
		}

		// the prices: an open wound 10 + 15 a degree, a fading 8 each; x the setting
		void Price(Offer& o)
		{
			const float x = Settings::Get().healerPrice;
			for (auto& v : Scars::List()) {
				if (v.bandage == Rules::No::kFine && v.age < 1.0f) {
					++o.wounds;
					o.woundsPrice += static_cast<int>(std::lround((10.0f + 15.0f * static_cast<float>((std::min)(v.level, 2u))) * x));
				}
				if (v.balm == Rules::No::kFine && v.age >= 1.0f) {
					++o.scars;
					o.scarsPrice += static_cast<int>(std::lround(8.0f * x));
				}
			}
		}
	}

	void Tick()
	{
		Offer o;
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (player && Settings::Get().healers && !player->IsInCombat()) {
			float best = 300.0f;
			if (auto* lists = RE::ProcessLists::GetSingleton())
				for (auto& h : lists->highActorHandles) {
					auto a = h.get();
					if (!a || a->IsDead() || a->IsInCombat() || a->IsHostileToActor(player) || a->IsChild() || !a->Is3DLoaded())
						continue;
					const float far_ = a->GetPosition().GetDistance(player->GetPosition());
					if (far_ < best && Heals(a.get())) {
						best = far_;
						o.who = a->GetFormID();
						o.name = a->GetDisplayFullName() ? a->GetDisplayFullName() : "?";
					}
				}
			if (o.who) {
				Price(o);
				static auto* gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF);
				o.gold = gold ? player->GetItemCount(gold) : 0;
			}
		}
		std::scoped_lock l(g_lock);
		g_offer = std::move(o);
	}

	Offer Now()
	{
		std::scoped_lock l(g_lock);
		return g_offer;
	}

	void Tend(bool a_scars)
	{
		Tick();  // as it is now
		const auto o = Now();
		auto*      player = RE::PlayerCharacter::GetSingleton();
		auto*      healer = o.who ? RE::TESForm::LookupByID<RE::Actor>(o.who) : nullptr;
		auto*      gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF);
		const int  price = a_scars ? o.scarsPrice : o.woundsPrice, n = a_scars ? o.scars : o.wounds;
		if (!player || !healer || !gold || !n)
			return;
		if (o.gold < price) {
			RE::SendHUDMessage::ShowHUDMessage(std::format("{} ({} / {})", T("Not enough gold", "Pas assez d'or"), o.gold, price).c_str());
			return;
		}
		int done = 0;
		for (auto& v : Scars::List())
			if (a_scars ? (v.balm == Rules::No::kFine && v.age >= 1.0f) : (v.bandage == Rules::No::kFine && v.age < 1.0f))
				done += Scars::Treat(v.id, a_scars, a_scars ? 0.6f : 2.0f) ? 1 : 0;  // as a strong balm, as a honey bandage
		if (!done)
			return;
		player->RemoveItem(gold, price, RE::ITEM_REMOVE_REASON::kRemove, nullptr, healer);
		RE::PlaySound("ITMGoldDown");
		RE::SendHUDMessage::ShowHUDMessage(std::format("{} {} ({} {})", healer->GetDisplayFullName(), a_scars ? T("treats your scars", "soigne tes cicatrices") : T("cleans and bandages your wounds", "nettoie et bande tes plaies"), price,
			T("gold", "or")).c_str());
		logger::info("healer: {:08X} {} ({} done) for {} gold", o.who, a_scars ? "treats the scars" : "bandages the wounds", done, price);
		Tick();
	}
}
