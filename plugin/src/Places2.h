// Procedural Combat Scars - where a wound is, more finely than Rules::Part, and which one hurts the most (0.9.32). No game code.
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// For the conditions of Open Animation Replacer (Oar.cpp): a wrist is not held as an elbow is. Told from the rest pose, as Rules::PartAt:
// the arms hang half down there (elbow about z 91, wrist 73), one faces +y, the right side is +x.
#pragma once

#include "Rules.h"

#include <vector>

namespace PCS::Fine
{
	enum Place : int  // after Rules::Part
	{
		kWrist = Rules::kParts,  // the hand too
		kElbow,                  // the forearm
		kShoulder,               // the upper arm
		kThigh,
		kShin,                   // from the knee down, the foot too
		kRibs,
		kBelly,
		kFace,
		kSkull,                  // the forehead too
		kNeck,                   // 0.9.33: a bitten neck had the hand on the face
		kChest,                  // 0.9.33: the front, above the ribs
		kPlaces
	};
	inline constexpr int kSides = 3;  // both, left, right: a place + kPlaces x its side

	inline int Side(const Skin::Mark& m) { return m.at.x < 0.0f ? 1 : 2; }

	// 0: no finer place there (the back)
	inline int Of(const Skin::Mark& m)
	{
		const int part = Rules::PartAt(m.at, m.face, m.head != 0);
		if ((part == Rules::kTorso || part == Rules::kBack) && m.at.z > 110.0f && std::fabs(m.at.x) < 7.0f)
			return kNeck;
		switch (part) {
		case Rules::kHands:
			return kWrist;
		case Rules::kArms:
			return m.at.z > 97.0f ? kShoulder : m.at.z > 78.0f ? kElbow : kWrist;
		case Rules::kLegs:
			return m.at.z > 42.0f ? kThigh : kShin;
		case Rules::kFeet:
			return kShin;
		case Rules::kTorso:
			return m.at.z > 93.0f && m.face.y > 0.4f ? kChest : m.at.z > 84.0f ? kRibs : kBelly;
		case Rules::kHead: {
			// from the head's bone: the eyes at 4, the chin at -4, the forehead from 6 up. Some heads are told from the ground instead
			const float z = m.at.z > 60.0f ? m.at.z - 120.3f : m.at.z;
			return z < -5.0f ? kNeck : z > 6.0f || m.face.y <= 0.25f ? kSkull : kFace;
		}
		default:
			return 0;
		}
	}

	// the wound that hurts the most: open, serious or worse; the deeper, then the larger, then the older one. Null: none
	inline const Skin::Mark* Worst(const std::vector<Skin::Mark>& a_marks)
	{
		const Skin::Mark* worst = nullptr;
		const auto        hurts = [](const Skin::Mark& m) { return 100.0f * static_cast<float>(m.level) + std::round((std::min)(m.half, 20.0f)); };
		for (auto& m : a_marks) {
			if (m.age >= 1.0f || m.level < Rules::kSerious || m.strength <= 0.0f || Rules::IsBruise(m))
				continue;
			if (!worst || hurts(m) > hurts(*worst) || (hurts(m) == hurts(*worst) && m.id < worst->id))
				worst = &m;
		}
		return worst;
	}
}
