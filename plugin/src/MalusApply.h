// Procedural Combat Scars - the maluses put on the player, and taken off (0.9.6)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Malus.h"

namespace PCS::Malus
{
	void   Update(const std::vector<Skin::Mark>& a_marks);  // main thread, about once a second
	Result Current();                                        // for the menu (any thread)
	void   Reset();                                          // a new game, a revert: nothing is on the player
	void   Save(SKSE::SerializationInterface* a_intfc);
	void   Load(SKSE::SerializationInterface* a_intfc, std::uint32_t a_version, std::uint32_t a_length);  // record 'PCSA'
}
