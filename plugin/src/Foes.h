// Procedural Combat Scars - the wounded fight as wounded: enemies slower, weaker, some give up (0.9.45)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Skin.h"

#include <vector>

namespace PCS::Foes
{
	struct One
	{
		RE::Actor*                     who;
		const std::vector<Skin::Mark>* marks;
	};
	void Tick(const std::vector<One>& a_there);  // main thread, about once a second: everyone wounded who is there, but the player
	int  GaveUp(RE::FormID a_who);               // 0 no, 1 yielded, 2 runs. Main thread
	void Reset();                                // a new game, a load: nothing is on anyone
	void Save(SKSE::SerializationInterface* a_intfc);
	void Load(SKSE::SerializationInterface* a_intfc, std::uint32_t a_version, std::uint32_t a_length);  // record 'PCSB'
}
