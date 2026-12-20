// Procedural Combat Scars - people remark on the player's wounds (0.9.27)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// No plugin, no dialogue: a person near, who sees the player and is not busy, says a word about what shows (a fresh wound, a burn,
// poisoned veins, a bandage, a scarred face, a body of scars), and sometimes another answers. Text only for now (the HUD's corner):
// a voice needs a way to play a sound file without a plugin, not there yet.
#pragma once

#include "Skin.h"

#include <vector>

namespace PCS::Remarks
{
	void Tick(const std::vector<Skin::Mark>& a_player);  // main thread, about once a second
}
