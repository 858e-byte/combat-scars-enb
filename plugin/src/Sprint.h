// Procedural Combat Scars - no sprint on a badly wounded leg (0.9.30, off unless chosen)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The sprint key is not heard while a leg or a foot has an open, serious wound (Malus.h LegGivesWay: a bandage frees it from a serious one, not from a deep one). At the game's own
// question "is this event yours?" (SprintHandler::CanProcess), so that mods that change how the key works are stopped too.
#pragma once

#include "Skin.h"

#include <vector>

namespace PCS::Sprint
{
	void Install();                                    // kDataLoaded
	void Update(const std::vector<Skin::Mark>& a_marks);  // main thread, about once a second: the player's marks
}
