// Procedural Combat Scars - settings (Data\SKSE\Plugins\ProceduralCombatScars.ini, and the menu)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Infection.h"
#include "Kin.h"

namespace PCS
{
	struct Settings
	{
		bool  shaderInject = true;
		float relief = 1.0f;       // x the depth of the marks
		int   detail = 2;          // how fine the scars are painted: 1 coarse (1024), 2 fine (2048), 3 finest (4096: much video memory)
		bool  overlays = true;     // the scar cuts through RaceMenu's overlays (tattoos)
		bool  firstPerson = true;  // and on the first person's arms
		bool  debugLog = true;
		bool  hits = true;         // real blows leave scars
		float often = 1.0f;        // x the chance that a blow does
		float gap = 0.3f;          // seconds between two scars, at least
		int   others = 1;          // scars on people: 0 no, 1 those the player strikes and followers, 2 everyone near
		bool  creatures = true;      // 0.9.10: on animals and monsters too (as people, by iOthers): not on spirits, atronachs, machines
		float spread = 0.7f;       // how often a blow leaves a second wound elsewhere: arms, back, head, legs
		float healing = 1.0f;      // x the speed of healing
		bool  realTime = true;     // healing takes the days it takes in life; false: shortened
		bool  melt = true;         // 0.9.29: no room left: small old marks near one another become one patch (Melt.h)
		int   permanent = 1;       // 0 never, 1 by the wound, 2 always
		// 0.9.39: vampires and werewolves (Kin.h)
		bool      kin = true;
		bool      kinOthers = true;                  // the others too, not only the player
		Kin::Gift vampire{ 4.0f, 0.25f }, werewolf{ 6.0f, 0.15f };
		bool  armour = true;       // an armour on the way stops it (a hole in it lets it through)
		float bladeReach = 20.0f;  // the skin nearest to the weapon is struck when it is that near (units); 0: at random, as in 0.9.0
		int   most = 96;           // scars on the player at most (16 to 128); a person has 16
		bool  face = true;         // scars on the head too (never large ones)
		bool  magic = true;        // spells leave scars
		bool  zones = true;        // large ones too (a fireball, a dragon's breath)
		int   gore = 1;            // 0 none, 1 moderate, 2 strong (to the bone)
		bool  goreFace = true;     // on the face too, split ears included
		bool  potions = true;      // potions and healing spells close the wounds
		bool  fromBag = true;      // a bandage or a balm chosen in the inventory is put on
		bool  othersTreat = true;  // 0.9.36: followers and people treat their own wounds, out of a fight, with what they carry
		bool  clothInHand = true;  // 0.9.34: a roll of cloth in the hand while a bandage is put on, taken off (with our poses)
		bool  remarks = true;      // 0.9.27: people near remark on the player's wounds (text)
		float remarkGap = 90.0f;   // seconds between two remarks, at least
		bool  mockery = true;      // 0.9.38: some mock, rivals are glad of it
		// 0.9.28: with Dirt and Blood or Bathing in Skyrim only (Dirt.h)
		bool  dirtSlows = true;     // a dirty, unbandaged wound heals half as fast
		bool  dirtBlood = true;     // a serious wound bloodies the skin (Dirt and Blood)
		// 0.9.28: infections (Infection.h), off unless chosen
		bool  infects = false;
		float infectStrength = 1.0f;   // x every risk
		float infectBandaged = 0.2f;   // x under a bandage
		float infectFilthy = 3.0f;     // x on the dirtiest skin
		int   infectMost = 1;          // diseases from wounds at the same time, at most
		std::array<float, Infection::kKinds> infectRisk = []() {  // % a day, by kind of wound
			std::array<float, Infection::kKinds> r{};
			for (int k = 0; k < Infection::kKinds; ++k)
				r[k] = Infection::kInfo[k].risk;
			return r;
		}();
		// 0.9.6: which wounds are made at all (the face and gore have their own)
		bool  cuts = true, blunt = true, beasts = true, gaping = true, burns = true, cold = true, lightning = true, rot = true, strange = true;
		// 0.9.6: fresh wounds slow the body down (off unless chosen)
		bool  malus = false;
		float malusStrength = 1.0f;  // x the maluses, 0 to 2
		bool  noSprint = false;      // 0.9.30: no sprint on a badly wounded leg (Sprint.h), off unless chosen
		// 0.9.11: who may be marked, where, how badly: 0 the player, 1 followers, 2 other people, 3 beasts. -1: as the older keys said
		struct Group
		{
			int on = -1;        // marks at all
			int parts = -1;     // bits: 1 head and face, 2 arms, 4 hands, 8 torso, 16 back, 32 legs, 64 feet
			int gore = -1;      // 0 none, 1 moderate, 2 strong, 3 extreme (0.9.14)
			int goreFace = -1;  // gore on the face
			int worst = -1;     // the worst wound: 0 light, 1 serious, 2 lasting
		};
		static constexpr int kGroups = 4;
		std::array<Group, kGroups> groups{};
		// ENB edition 0.2.0: another's skin gets copies of its textures with the scars in them: at most this side (a 4K body read at
		// 2048: a quarter of the memory), and all of them within this video memory (followers first, then the nearest)
		int   enbOthersSide = 2048;
		int   enbOthersMB = 1024;
		bool  enbSpecular = true;  // and a model-space body's specular map: wet wounds shine, crusts are dull
		int   careKey = 0;         // none: his keypad is his favourites'. Treats the worst wound with what is carried
		int   smallKey = 0, bigKey = 0, ageKey = 0, clearKey = 0;  // keypad 1, 2, 3, 0: 79, 80, 81, 82

		static constexpr auto kPath = ".\\Data\\SKSE\\Plugins\\ProceduralCombatScarsENB.ini";

		static Settings& Get()
		{
			static Settings s;
			return s;
		}

		template <class F>
		void Each(F&& f)  // section, key, value
		{
			f("General", "bShaderInject", shaderInject);
			f("General", "fRelief", relief);
			f("General", "iDetail", detail);
			f("General", "bOverlays", overlays);
			f("General", "bFirstPerson", firstPerson);
			f("General", "bDebugLog", debugLog);
			f("Blows", "bEnabled", hits);
			f("Blows", "fChance", often);
			f("Blows", "fSecondsBetween", gap);
			f("Blows", "iOthers", others);
			f("Blows", "bCreatures", creatures);
			f("Blows", "fElsewhere", spread);
			f("Blows", "bArmourProtects", armour);
		f("Blows", "fWeaponReach", bladeReach);
		f("Blows", "iMostScars", most);
			f("Blows", "bFace", face);
			f("Spells", "bEnabled", magic);
			f("Spells", "bLarge", zones);
			f("Gore", "iLevel", gore);
			f("Gore", "bFace", goreFace);
			f("Healing", "fSpeed", healing);
			f("Healing", "bRealTime", realTime);
			f("Healing", "iPermanent", permanent);
			f("Healing", "bMeltOld", melt);
			f("Supernatural", "bEnabled", kin);
			f("Supernatural", "bOthers", kinOthers);
			f("Supernatural", "fVampireSpeed", vampire.speed);
			f("Supernatural", "fVampireScarsKept", vampire.keeps);
			f("Supernatural", "fWerewolfSpeed", werewolf.speed);
			f("Supernatural", "fWerewolfScarsKept", werewolf.keeps);
			f("Care", "bPotionsClose", potions);
			f("Care", "bFromInventory", fromBag);
			f("Care", "iCareKey", careKey);
			f("Care", "bClothInHand", clothInHand);
			f("Care", "bOthersTreat", othersTreat);
			f("Remarks", "bEnabled", remarks);
			f("Remarks", "fSecondsBetween", remarkGap);
			f("Remarks", "bMockery", mockery);
			f("Dirt", "bSlowHealing", dirtSlows);
			f("Dirt", "bWoundsBleed", dirtBlood);
			f("Infection", "bEnabled", infects);
			f("Infection", "fStrength", infectStrength);
			f("Infection", "fBandaged", infectBandaged);
			f("Infection", "fFilthy", infectFilthy);
			f("Infection", "iMost", infectMost);
			for (int k = 0; k < Infection::kKinds; ++k)
				f("Infection", Infection::kInfo[k].key, infectRisk[k]);
		f("Kinds", "bCuts", cuts);
		f("Kinds", "bBlunt", blunt);
		f("Kinds", "bBeasts", beasts);
		f("Kinds", "bGaping", gaping);
		f("Kinds", "bBurns", burns);
		f("Kinds", "bCold", cold);
		f("Kinds", "bLightning", lightning);
		f("Kinds", "bRot", rot);
		f("Kinds", "bStrange", strange);
		for (int g = 0; g < kGroups; ++g) {
			constexpr const char* section[kGroups]{ "Me", "Followers", "People", "Beasts" };
			f(section[g], "iOn", groups[g].on);
			f(section[g], "iParts", groups[g].parts);
			f(section[g], "iGore", groups[g].gore);
			f(section[g], "iGoreFace", groups[g].goreFace);
			f(section[g], "iWorst", groups[g].worst);
		}
		f("ENB", "iOthersMaxSide", enbOthersSide);
		f("ENB", "iOthersVideoMemoryMB", enbOthersMB);
		f("ENB", "bSpecular", enbSpecular);
		f("Malus", "bEnabled", malus);
		f("Malus", "fStrength", malusStrength);
		f("Malus", "bNoSprint", noSprint);
			f("Test", "iSmallCutKey", smallKey);
			f("Test", "iBigCutKey", bigKey);
			f("Test", "iAgeKey", ageKey);
			f("Test", "iClearKey", clearKey);
		}

		void Load()
		{
			Each([](const char* a_section, const char* a_key, auto& io) {
				char b[64]{};
				GetPrivateProfileStringA(a_section, a_key, "", b, sizeof(b), kPath);
				if (!b[0])
					return;
				using T = std::remove_reference_t<decltype(io)>;
				if constexpr (std::is_same_v<T, bool>)
					io = std::strtol(b, nullptr, 0) != 0;
				else if constexpr (std::is_same_v<T, int>)
					io = static_cast<int>(std::strtol(b, nullptr, 0));
				else
					io = std::strtof(b, nullptr);
			});
			auto keep = [](float& io, float a_lo, float a_hi, float a_else) { io = std::isfinite(io) ? std::clamp(io, a_lo, a_hi) : a_else; };
			keep(relief, 0.0f, 3.0f, 1.0f);
			keep(often, 0.0f, 3.0f, 1.0f);
			keep(gap, 0.0f, 600.0f, 0.3f);
			keep(spread, 0.0f, 1.0f, 0.7f);
			keep(healing, 0.0f, 20.0f, 1.0f);
			keep(vampire.speed, 0.1f, 50.0f, 4.0f);
			keep(vampire.keeps, 0.0f, 1.0f, 0.25f);
			keep(werewolf.speed, 0.1f, 50.0f, 6.0f);
			keep(werewolf.keeps, 0.0f, 1.0f, 0.15f);
			keep(malusStrength, 0.0f, 2.0f, 1.0f);
			keep(bladeReach, 0.0f, 60.0f, 20.0f);
			keep(infectStrength, 0.0f, 10.0f, 1.0f);
			keep(infectBandaged, 0.0f, 1.0f, 0.2f);
			keep(infectFilthy, 1.0f, 10.0f, 3.0f);
			infectMost = std::clamp(infectMost, 1, 6);
			for (int k = 0; k < Infection::kKinds; ++k)
				keep(infectRisk[k], 0.0f, 100.0f, Infection::kInfo[k].risk);
			most = std::clamp(most, 16, 128);
			permanent = std::clamp(permanent, 0, 2);
			gore = std::clamp(gore, 0, 3);
			detail = std::clamp(detail, 1, 3);
			others = std::clamp(others, 0, 2);
			enbOthersSide = static_cast<int>(std::bit_floor(static_cast<unsigned>(std::clamp(enbOthersSide, 256, 8192))));
			enbOthersMB = std::clamp(enbOthersMB, 0, 16384);
			for (int g = 0; g < kGroups; ++g) {
				auto& x = groups[g];
				if (x.on < 0)
					x.on = g == 0 ? 1 : g == 3 ? (creatures && others > 0) : others > 0;
				if (x.parts < 0)
					x.parts = face ? 127 : 126;
				if (x.gore < 0)
					x.gore = gore;
				if (x.goreFace < 0)
					x.goreFace = goreFace;
				if (x.worst < 0)
					x.worst = 2;
				x.on = x.on != 0;
				x.parts &= 127;
				x.gore = std::clamp(x.gore, 0, 3);  // 0.9.14: 3 extreme
				x.goreFace = x.goreFace != 0;
				x.worst = std::clamp(x.worst, 0, 2);
			}
		}
		const Group& For(int a_group) const { return groups[std::clamp(a_group, 0, kGroups - 1)]; }

		bool Save()
		{
			bool ok = true;
			Each([&](const char* a_section, const char* a_key, auto& io) {
				using T = std::remove_reference_t<decltype(io)>;
				std::string v;
				if constexpr (std::is_same_v<T, bool>)
					v = io ? "1" : "0";
				else
					v = std::format("{}", io);
				ok = WritePrivateProfileStringA(a_section, a_key, v.c_str(), kPath) && ok;
			});
			return ok;
		}
	};
}
