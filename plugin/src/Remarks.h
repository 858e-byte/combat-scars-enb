// Procedural Combat Scars - people remark on the player's wounds (0.9.27)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// No dialogue: a person near, who sees the player and is not busy, says a word about what shows, as what they are (a guard, an innkeeper, a
// follower, a spouse, a rival, a stranger who mocks or worries), and sometimes another answers. Which: RemarkPick.h; the words:
// plugin\voices\lines.tsv. In text (the HUD's corner), or voiced by the optional Voices add-on.
#pragma once

#include "Skin.h"

#include <vector>

namespace PCS::Remarks
{
	void Tick(const std::vector<Skin::Mark>& a_player);  // main thread, about once a second
	void Greet(const std::vector<Skin::Mark>& a_player);  // 0.9.39: someone the player comes up to and looks at. Main thread
	void Wounded(const Skin::Mark& a_mark, RE::FormID a_by);  // 0.9.42: a wound just made on the player, by whom (0: not known). Any thread
	// 0.9.44: a wound the player has just made on someone, who has that many open; 0.9.45: or anyone on a follower (a_by: who made it). Any thread
	void Struck(const Skin::Mark& a_mark, RE::FormID a_who, int a_open, RE::FormID a_by);
	void GaveUp(RE::Actor* a_who, bool a_runs);       // 0.9.45: an enemy yields, or runs: they say so. Main thread
	void Now();                                       // the menu's: the nearest person speaks, without waiting. Main thread
	void Forget();                                    // a new game, a load
}
