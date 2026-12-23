// Procedural Combat Scars - conditions for Open Animation Replacer (0.9.27)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// An injury animation mod can play its limp, its hand held on the ribs or its slow walk from what the scars are: PCS_Wound,
// PCS_Bandaged, PCS_Burned, PCS_Poisoned in OAR's editor. OAR asks from its animation threads: it reads a summary the main thread
// publishes (Publish), never the marks themselves.
#pragma once

#include "Places2.h"
#include "Skin.h"

#include <array>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace PCS::Oar
{
	// one part of the body (Rules::Part; 0: anywhere)
	struct Part
	{
		std::uint8_t open = 0;      // 1 + the worst level (Rules::Level) of an open wound there; 0: none
		std::uint8_t unhealed = 0;  // the same for an open wound or a scab
		bool         bandaged = false, burned = false, burnedOpen = false, poisoned = false;
		bool         sling = false;  // 0.9.41: the arm of that side in a sling (GearRules.h)
	};
	// the part or the finer place (0.9.32), + kPlaces on the left side only, + twice that on the right side only (0.9.28)
	struct Summary : std::array<Part, Fine::kPlaces * Fine::kSides>
	{
		// 0.9.32: where the wound that hurts the most is: its part, its finer place (0: none), its side (1 left, 2 right; 0: no such wound)
		int worstPart = 0, worstPlace = 0, worstSide = 0, worstLevel = 0;
	};

	Summary Of(const std::vector<Skin::Mark>& a_marks);                     // main thread
	void    Publish(std::unordered_map<RE::FormID, Summary>&& a_everyone);  // main thread: the player is 0x14
	void    Treating(int a_what, const Skin::Mark& a_mark, RE::FormID a_who = 0x14);                 // 0.9.34, main thread: they put a bandage on it (1), take it off (2), a balm on it (3, 0.9.36)
	void    Tick();                                                         // main thread, about once a second
	void    Forget();                                                       // a load: no gesture goes on
	void    Register();                                                     // kPostLoad: OAR reads its conditions after it
}
