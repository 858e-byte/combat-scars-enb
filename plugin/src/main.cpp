// Procedural Combat Scars - SKSE plugin, 0.2
// Copyright (C) 2026 nozarashi001
// Licensed under the GNU General Public License, version 3 or (at your option) any later version.
// This program comes WITHOUT ANY WARRANTY. See LICENSE.txt or <https://www.gnu.org/licenses/>.
//
// ENB edition 0.3.2: healing is painted by its turn, never more than a small share of the graphics card (HealRules.h); fewer mergings, and a slow
// card is given smaller pieces of work
// ENB edition 0.3.1: from the main mod's 0.9.48 to 0.9.52, fewer hitches in big fights and while tending, up to 256 scars on the player, the menu's
// words no longer cut, infections not blocked by another disease, the player's settings in a file of their own; no folder of the PC in the DLL
// ENB edition 0.3.0: all that the main mod gained from 0.9.40 to 0.9.47 (its Render.cpp's spreading over the frames done this edition's way):
// dressings by the wound, dirty bandages, sling and splints, blood washed off, scabs torn open, banes, veterans, paid healers, words in a fight,
// wounded enemies that slow down or yield, settings that save themselves, "only the strongest" (off)
// ENB edition 0.2.7: the separate genital pieces of 3BA, SoftBody... are no longer a skin that blows mark, nor a cover (Scars.cpp IsPrivate)
// ENB edition 0.2.6: from the main mod's 0.9.38 and 0.9.39, people say much more about the wounds, by what struck, where, who they are and what
// they are to the player (RemarkPick.h)
// ENB edition 0.2.5: from the main mod's 0.9.39, a player who is a vampire is marked (their races are not playable ones: every blow was
// refused), vampires and werewolves heal faster and keep fewer scars (Kin.h)
// ENB edition 0.2.4: all that the main mod gained from 0.9.23 to 0.9.37 (below), but what is only for Community Shaders' shaders; the game's
// own bodies and every head, told from the neck or the head's bone, are counted from the ground (Skin.h Lift): their parts were all "feet"
// 0.9.37: our own white roll of bandage in the hand, and what is held no longer drawn faded out
// 0.9.36: the gesture of a balm, its pot in the hand
// 0.9.34: a bandage can be taken off (menu, inventory), PCS_Treating: the gesture of it; the optional Care add-on's objects
// 0.9.33: the neck and the chest told apart (the forehead is the skull's); the test button "poisoned veins" makes a poisoned wound
// 0.9.32: the OAR conditions tell finer places (wrist, elbow, shoulder, thigh, shin, ribs, belly, face, skull) and the worst wound (PCS_Worst)
// 0.9.31: no sprint on a badly wounded leg, if chosen (Sprint.h); a deep wound hurts until it closes, bandaged or not
// 0.9.29: no room left: small old marks near one another melt into one patch of scarred skin (Melt.h)
// 0.9.28: the OAR conditions tell the left side from the right ("left arm"); with Dirt and Blood or Bathing in Skyrim (Dirt.cpp): dirty
// wounds heal slower, serious ones bloody the skin, washing cleans them; infections if chosen, by the
// kind of wound (Infection.h), with a list of diseases that can be added to
// 0.9.27: conditions for Open Animation Replacer (Oar.cpp: PCS_Wound, PCS_Bandaged, PCS_Burned, PCS_Poisoned), read from a summary the main
// thread publishes; people near remark on the player's wounds, text only for now (Remarks.cpp)
// 0.9.26: a cure for poison (any effect that cures it: the game's potions, an antidote, a poultice) takes most of the fever out of
// poisoned open wounds and scabs and pales their veins (Scars::Antidote); Herbal Drinks and Poultices' poultice and Scorched's salve are balms
// 0.9.25: the scars in one texture of three layers, read in t29 (kLayout 7): Bottled Shaders 2.0.17 took t122 to t124 for its fur and night eye, and nothing showed; a tattoo reads a copy of the first layer; a half-minute count of the draws that got the scars, by skin (UBE bodies unseen). 0.9.23: Open Shaders 2.27 takes the scars (InjectCore.h kColourOpen: its FaceGen tint, ACEScg colours in linear lighting); Rogue Shaders 1.5.0 already did. 0.9.22: the fine detail at the screen's own sharpness (Scars.hlsli PCS_Micro, kLayout 6): grain of a crust, a char's cracks, frost's crystals, acid's pits, a raw wound's glints, read from the painting's colour and gloss; lava, shadow, necrotic, arcane, astral and tentacles painted more truly. 0.9.21: a blow placed faster in a crowded fight (a log: 6.5 ms a blow, 4.3 of it reading and posing the skins): half-floats from a table, the posed copy without its texture places, a piece made again (PAD own body) taken as one read already. 0.9.20: a skin made anew by another mod (Procedural Armor Destruction's "PAD own body", at each blow) takes the painting of the one it replaces. 0.9.19: every wound drawn more truly ("not natural"): Plaies120 without the salmon outline, the stripes and the square runs (thin runs from the lower edge), crusts, new skin, grazes, bruises, cold fire, sun, blisters, frost, acid, the gut and the teeth. 0.9.18: the true strength of a blow on others (the health it took), fur shells open along the cut (kLayout 5), a skin that comes back keeps its paint (no more drops of 30 to 50 ms each second). 0.9.17: the shader cache of before asks to be cleared (kLayout 4); documentation. 0.9.16: the code put into Community Shaders 2.0.6, its Lite build and Bottled Shaders 2.0.14 too (none of the marks was drawn with 2.0.6). 0.9.15: a new wound always gets onto a full follower or person (a follower: 48 marks). 0.9.14: extreme gore (Ripped.hlsli): skin torn off wide with the gut, a face torn to the teeth. 0.9.13: a beast struck "on the head" is marked anywhere (it was not at all), no skin inside a mouth, what a beast wears is not its skin. 0.9.12: beasts' own wounds: as large as the beast, blood in the fur, fur parted then grown back pale, seen on the fur shells, mirrored flanks kept whole; no dragon. 0.9.11: marks drawn on beasts (the shader on every skin), a beast's body told from its fur by transparency, maluses twice as strong, a balm refused is said. 0.9.10: blows on armour read faster (pieces kept, rays through their box), the face read again only when its marks change, maluses a share of the value without them, a button to try the care. 0.9.9: the 120 shapes of Plaies120. 0.9.8: nineteen wounds of the catalogue, the bandage told by the seed. 0.9.7: three more gore wounds. 0.9.6: maluses, kinds of wounds. 0.9.5: the weapon's way searched fast, the back from behind, scabs opened again. 0.9.4: an enchanted weapon's element along its cut. 0.9.3: blunt blows swell. 0.9.2: the skin's grain through the wounds, smooth relief. 0.9.1: the skin nearest to the weapon, up to 128 marks, fire and lava apart. 0.8.0: scars on people, bandages drawn, a truer flesh. 0.7.0: the weapon's way. 0.6.0: care (Care.cpp). 0.5.0: many more marks, the true strength of a blow, the axis by the edge or the swing. 0.4.0: torn skin, open flesh, split ears (Torn.hlsli, Rules.h GoreOf). 0.3.0: spells too (Magic.h: which scar; Zones.hlsli: its look). 0.2.0: the blows of weapons, claws and arrows leave scars where they land on bare skin (Hits.cpp, Scars.cpp Take), by the rules of
// Rules.h; they heal with the days of the game. 
#include "Oar.h"
#include "Care.h"
#include "Dirt.h"
#include "Gear.h"
#include "Hits.h"
#include "Menu.h"
#include "Render.h"
#include "Roll.h"
#include "Scars.h"
#include "Settings.h"
#include "Sprint.h"

#include <filesystem>

namespace
{
	class InputSink : public RE::BSTEventSink<RE::InputEvent*>
	{
	public:
		static InputSink* Get()
		{
			static InputSink s;
			return &s;
		}
		RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_events, RE::BSTEventSource<RE::InputEvent*>*) override
		{
			if (!a_events)
				return RE::BSEventNotifyControl::kContinue;
			const auto& s = PCS::Settings::Get();
			for (auto e = *a_events; e; e = e->next) {
				auto button = e->AsButtonEvent();
				if (!button || button->GetDevice() != RE::INPUT_DEVICE::kKeyboard || !button->IsDown())
					continue;
				const int code = static_cast<int>(button->GetIDCode());
				void (*what)() = nullptr;
				if (code <= 0)
					continue;
				if (code == s.careKey)
					what = &PCS::Care::Worst;
				else if (code == s.smallKey)
					what = &PCS::Scars::TestSmall;
				else if (code == s.bigKey)
					what = &PCS::Scars::TestBig;
				else if (code == s.ageKey)
					what = &PCS::Scars::NextAge;
				else if (code == s.clearKey)
					what = []() { PCS::Scars::Remove(0); };
				else
					continue;
				auto ui = RE::UI::GetSingleton();
				if (ui && (ui->GameIsPaused() || ui->IsMenuOpen(RE::Console::MENU_NAME)))
					continue;
				SKSE::GetTaskInterface()->AddTask(what);
			}
			return RE::BSEventNotifyControl::kContinue;
		}
	};

	// the logs of the three sessions before are kept (.1 the last), as Papyrus does: a test is not lost when the game is started again
	void KeepLogs()
	{
		const auto dir = SKSE::log::log_directory();
		if (!dir)
			return;
		const auto      name = [&](int a_n) { return *dir / (a_n ? std::format("ProceduralCombatScarsENB.{}.log", a_n) : std::string("ProceduralCombatScarsENB.log")); };
		std::error_code ec;
		std::filesystem::remove(name(3), ec);
		for (int n = 2; n >= 0; --n)
			if (std::filesystem::exists(name(n), ec))
				std::filesystem::rename(name(n), name(n + 1), ec);
	}

	bool g_twice = false;  // the Community Shaders edition is there too

	void OnMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		switch (a_msg->type) {
		case SKSE::MessagingInterface::kPostLoad:
			// ENB edition: never with the Community Shaders edition (each would mark every wound)
			if (GetModuleHandleW(L"ProceduralCombatScars.dll")) {
				logger::error("Combat Scars (the Community Shaders edition) is installed too: keep only one of the two");
				g_twice = true;
			}
			PCS::Oar::Register();  // OAR reads its conditions right after this message
			break;
		case SKSE::MessagingInterface::kDataLoaded:
			PCS::Render::InstallHooks();
			PCS::Render::SetRefreshTask([]() { PCS::Scars::Tick(); });
			PCS::Render::SetStepTask([]() { PCS::Scars::Step(); });  // 0.9.45
			if (auto input = RE::BSInputDeviceManager::GetSingleton())
				input->AddEventSink(InputSink::Get());
			PCS::Hits::Connect();
			PCS::Care::Connect();
			PCS::Dirt::Connect();
			PCS::Sprint::Install();
			PCS::Menu::Register();
			PCS::Roll::Preload();  // 0.9.49
			PCS::Gear::PoseThere();
			break;
		case SKSE::MessagingInterface::kNewGame:
			PCS::Scars::Forget();
			break;
		case SKSE::MessagingInterface::kPostLoadGame:
			if (static bool told = false; !told && g_twice) {
				told = true;
				RE::SendHUDMessage::ShowHUDMessage(PCS::Scars::French() ? "Combat Scars ENB : l'édition Community Shaders est installée aussi, n'en garde qu'une" :
				                                                          "Combat Scars ENB: the Community Shaders edition is installed too, keep only one");
			}
			PCS::Render::LogStats();
			break;
		default:
			break;
		}
	}
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	KeepLogs();
	SKSE::Init(a_skse);
	PCS::Settings::Get().Load();
	{
		const auto v = SKSE::PluginDeclaration::GetSingleton()->GetVersion();  // xmake.lua's: never told apart from the DLL's own
		logger::info("Combat Scars ENB edition {}.{}.{} loaded (from Procedural Combat Scars 0.9.52)", v.major(), v.minor(), v.patch());
	}
	logger::info("settings: {}", GetFileAttributesA(PCS::Settings::kMine) != INVALID_FILE_ATTRIBUTES ? "ProceduralCombatScarsENB.ini, then the player's own (ProceduralCombatScarsENB_User.ini)" : "ProceduralCombatScarsENB.ini");
	SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
	if (auto ser = SKSE::GetSerializationInterface()) {
		ser->SetUniqueID('PCSx');
		ser->SetSaveCallback(PCS::Scars::Save);
		ser->SetLoadCallback(PCS::Scars::Load);
		ser->SetRevertCallback([](SKSE::SerializationInterface*) { PCS::Scars::Forget(); });
	}
	return true;
}
