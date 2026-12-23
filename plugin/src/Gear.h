// Procedural Combat Scars - an arm sling and splints, shown on those whose deep wounds are bandaged (0.9.41). GearRules.h says who wears what
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Skin.h"

#include <vector>

namespace PCS::Gear
{
	void Update(RE::Actor* a_who, const std::vector<Skin::Mark>& a_marks);  // main thread, about once a second (Scars::Tick)
	void Drop(RE::FormID a_who);                                             // gone, forgotten
	void DropAll();                                                          // a load
	void Try(int a_side);                                                    // 0.9.43: shown on the player without a wound: 0 none, 1 left, 2 right (Scars::TryGear)
	int  Tried();
	bool PoseThere();                                                        // the poses add-on has the arm in a sling (else no sling is shown: the arm would hang)
}
