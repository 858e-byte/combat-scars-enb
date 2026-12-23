// Procedural Combat Scars - dirt, blood and washing, with the mods that have them (0.9.28)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Dirt and Blood - Dynamic Visuals and Bathing in Skyrim: their spells and globals are only read (and, for Dirt and Blood, the blood level
// raised as its own script does). Infections (Infection.h) need neither: dirt only changes their risk.
#pragma once

#include "Skin.h"

#include <vector>

namespace PCS::Dirt
{
	enum class State { kOff, kMay, kFull, kImmune };  // infections: off, may come, as many as the settings allow, full resistance
	State Now();                                 // any thread
	void Save(SKSE::SerializationInterface* a_intfc);
	void Load(SKSE::SerializationInterface* a_intfc, std::uint32_t a_version, std::uint32_t a_length);
	void Connect();                              // kDataLoaded: which of them is there
	bool Here();                                 // at least one is
	void Forget();                               // a new game, a load
	bool Foul();                                 // 0.9.38: the player is dirty, or ill of a wound. Main thread
	void Bled(int a_level);                      // a blow has just opened the player's skin (Rules::Level)
	float Risk(const Skin::Mark& a_mark);        // of an infection, a day (0 to 1); 0 when they are off. Main thread
	void Tick(std::vector<Skin::Mark>& io_marks);  // main thread, about once a second: the player's marks
}
