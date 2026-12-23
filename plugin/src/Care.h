// Procedural Combat Scars - care: potions, bandages, balms, with the objects the game already has
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace PCS::Care
{
	void Connect();  // reads ProceduralCombatScarsENB_Care.ini, listens to what is drunk

	// main thread
	void Worst();                                    // the key: the worst wound, with what is carried
	void Treat(std::uint32_t a_mark, bool a_balm);   // the menu's
	void Unwrap(std::uint32_t a_mark);               // 0.9.34, the menu's: its bandage off (0: all)
	void ChooseUnwrap();                             // 0.9.34: which bandage to take off, asked in a box
	void Others();                                   // 0.9.36, about once a second: followers and people treat their own wounds with what they carry
	void GiveForTest();                              // 0.9.10: two bandages and two balms, to try them
	void TreatFollower(RE::FormID a_who, std::uint32_t a_mark, bool a_balm);  // 0.9.41, the menu's: with what the player carries

	struct Object  // what is carried, for the menu (any thread)
	{
		std::string name;
		bool        balm = false;
		float       power = 1;
		int         count = 0;
	};
	std::vector<Object> Carried();  // as of the last second; asks for it again
}
