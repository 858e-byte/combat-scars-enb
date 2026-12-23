// Procedural Combat Scars - what a deep wound is held with (0.9.41): an arm sling, a splint on a forearm or a shin. No game code: tools\skin_test
// compiles it. Gear.cpp shows them; Oar.cpp tells the pose of the arm in its sling (PCS_Sling)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Rules.h"
#include "Skin.h"

#include <algorithm>
#include <vector>

namespace PCS::GearRules
{
	enum Piece : int
	{
		kSling,      // the arm in a sling: a deep wound of the arm or the hand, bandaged
		kArmSplint,  // a deep wound of the forearm, bandaged: two slats of wood tied round it
		kLegSplint,  // a deep wound of the shin, bandaged
		kPieces
	};
	struct Wear
	{
		bool on[kPieces][2]{};  // [piece][0 left, 1 right]
		bool any() const
		{
			for (auto& p : on)
				if (p[0] || p[1])
					return true;
			return false;
		}
	};
	// what bandaged wounds call for, while they are open or scabs. The rest pose: the arms hang, the elbow about 86 units up, the knee about 34
	// 0.9.43 (never seen in game: the wounds they needed are too rare): a deep wound of the forearm or the shin gets its splint too,
	// not only one open to the bone
	inline Wear Wants(const std::vector<Skin::Mark>& a_marks)
	{
		Wear w;
		for (auto& m : a_marks) {
			if (m.rate <= 1.01f || m.age >= 1.95f || m.head || m.strength <= 0.0f || Rules::IsBruise(m))
				continue;
			const int  part = Rules::PartAt(m.at, m.face, false), side = m.at.x < 0.0f ? 0 : 1;
			const bool bone = m.chop == Rules::kBone;
			const bool deep = (std::min)(m.level + m.eased, 2u) >= Rules::kLasting || bone || m.chop == Rules::kTorn || m.chop == Rules::kMuscle || m.chop == Rules::kFlap || m.chop == Rules::kFlayed;
			if (part == Rules::kArms || part == Rules::kHands) {
				w.on[kSling][side] = w.on[kSling][side] || deep;
				w.on[kArmSplint][side] = w.on[kArmSplint][side] || ((bone || deep) && part == Rules::kArms && m.at.z < 86.0f);
			}
			if ((part == Rules::kLegs || part == Rules::kFeet) && (bone || deep) && m.at.z < 34.0f && m.at.z > 6.0f)
				w.on[kLegSplint][side] = true;
		}
		return w;
	}
}
