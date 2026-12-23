// Procedural Combat Scars - a healer near (a temple's priest, an apothecary) tends the player's wounds for gold (0.9.41). The care page shows the
// offer; no dialogue is added (no plugin needed)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>

namespace PCS::Healer
{
	struct Offer  // for the menu (any thread)
	{
		RE::FormID  who = 0;  // 0: no healer near
		std::string name;
		int         wounds = 0, woundsPrice = 0;  // open wounds to clean and bandage
		int         scars = 0, scarsPrice = 0;    // scabs and marks a salve would fade
		int         gold = 0;                     // what the player has
	};
	void  Tick();        // main thread, about once a second: who is near, what it would cost
	Offer Now();         // any thread
	void  Tend(bool a_scars);  // main thread, the menu's: paid, done
}
