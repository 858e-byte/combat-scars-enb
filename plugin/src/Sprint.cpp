// Procedural Combat Scars - no sprint on a badly wounded leg (0.9.30, off unless chosen)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Sprint.h"

#include "Malus.h"
#include "Scars.h"
#include "Settings.h"

#include <atomic>
#include <chrono>

namespace PCS::Sprint
{
	namespace
	{
		using namespace std::chrono_literals;

		std::atomic<int> g_hurt{ 0 };  // Malus::LegGivesWay

		// the player's own legs: not a horse's, nor a werewolf's
		bool OnFoot(RE::PlayerCharacter* a_player)
		{
			auto* race = a_player->GetRace();
			return Scars::HasPersonsBody(race) && !a_player->IsOnMount();  // 0.9.39: a vampire's too, no one plays it
		}
		bool Stopped()
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			return player && Settings::Get().noSprint && g_hurt.load() != 0 && OnFoot(player);
		}

		struct CanProcessHook
		{
			static bool thunk(RE::SprintHandler* a_this, RE::InputEvent* a_event)
			{
				if (!func(a_this, a_event))
					return false;
				const auto* button = a_event ? a_event->AsButtonEvent() : nullptr;
				if (!button || !button->IsPressed() || !Stopped())
					return true;  // the key let go always goes through: nothing stays held
				if (button->IsDown()) {
					static std::chrono::steady_clock::time_point told{};
					if (const auto now = std::chrono::steady_clock::now(); now - told > 8s) {
						told = now;
						SKSE::GetTaskInterface()->AddTask([]() {
							const bool bandaged = g_hurt.load() == 2, fr = Scars::French();
							RE::SendHUDMessage::ShowHUDMessage(bandaged ? (fr ? "Ta jambe te fait encore trop mal pour sprinter : laisse la plaie se refermer" : "Your leg still hurts too much to sprint: let the wound close") :
							                                              (fr ? "Ta jambe te fait trop mal pour sprinter : soigne la plaie" : "Your leg hurts too much to sprint: treat the wound"));
						});
					}
				}
				return false;
			}
			static inline REL::Relocation<decltype(thunk)> func;
		};
	}

	void Install()
	{
		REL::Relocation<std::uintptr_t> vtbl{ RE::SprintHandler::VTABLE[0] };
		CanProcessHook::func = vtbl.write_vfunc(0x1, CanProcessHook::thunk);
	}

	void Update(const std::vector<Skin::Mark>& a_marks)
	{
		const int hurt = Malus::LegGivesWay(a_marks);
		if (hurt != g_hurt.exchange(hurt) && Settings::Get().noSprint)
			logger::info("sprint: {}", hurt == 1 ? "stopped, a leg has an open, serious wound" : hurt ? "stopped, a deep wound of a leg, bandaged but still open" : "free again");
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (player && Stopped())  // wounded while sprinting: it ends
			player->GetPlayerFlags().isSprinting = false;
	}
}
