// Procedural Combat Scars - a remark about one wound that shows: its kind, where it is, how far healed (0.9.41). 0.9.45: every sentence
// without a name is a line of voices\lines.tsv (kind about, written by work\remarks\about.cpp), so that it has its voice. No game code: tools\skin_test compiles it
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Magic.h"
#include "Rules.h"
#include "Skin.h"

#include <format>
#include <string>
#include <vector>

namespace PCS::RemarkAbout
{
	struct Noun
	{
		const char *en, *fr;  // with its article: "that cut", "cette entaille"
		bool        plural = false, masculine = false;
		bool        burn = false;  // it does not bleed: raw
	};
	struct Said
	{
		std::string en, fr;
	};

	inline std::string Cap(std::string a)
	{
		if (!a.empty() && a[0] >= 'a' && a[0] <= 'z')
			a[0] = static_cast<char>(a[0] - 'a' + 'A');
		else if (a.starts_with("ç"))  // ç
			a.replace(0, 2, "Ç");
		return a;
	}

	// what it is, as someone looking at it would call it
	inline Noun What(const Skin::Mark& m)
	{
		if (Rules::IsBruise(m))
			return { "that bruise", "ce bleu", false, true };
		if (m.age >= 2.0f)
			return { "that scar", "cette cicatrice" };
		switch (m.family) {
		case Magic::kFire: case Magic::kColdfire: case Magic::kLava: case Magic::kSun: case Magic::kScald:
			return { "that burn", "cette brûlure", false, false, true };
		case Magic::kFrost:
			return { "that frostbite", "cette gelure", false, false, true };
		case Magic::kShock:
			return { "that burn from the lightning", "cette brûlure de foudre", false, false, true };
		case Magic::kAcid: case Magic::kVenom:
			return { "that burn", "cette brûlure", false, false, true };
		default:
			break;
		}
		switch (m.chop) {
		case Rules::kRakes: case Rules::kTalons:
			return { "those claw marks", "ces griffures", true };
		case Rules::kFangs: case Rules::kWideBite: case Rules::kSnake:
			return { "that bite", "cette morsure" };
		case Rules::kHole: case Rules::kArrowGraze: case Rules::kIceSpike:
			return { "that wound", "cette plaie" };
		case Rules::kTorn: case Rules::kBone: case Rules::kMuscle: case Rules::kFlayed: case Rules::kFlap: case Rules::kGouge: case Rules::kFaceTorn:
			return { "that nasty wound", "cette vilaine plaie" };
		default:
			return { "that cut", "cette entaille" };
		}
	}

	// where: "on your arm", "au bras"
	inline std::pair<const char*, const char*> Where(int a_part)
	{
		switch (a_part) {
		case Rules::kHead: return { "on your face", "au visage" };
		case Rules::kArms: return { "on your arm", "au bras" };
		case Rules::kHands: return { "on your hand", "à la main" };
		case Rules::kTorso: return { "on your chest", "sur la poitrine" };
		case Rules::kBack: return { "on your back", "dans le dos" };
		case Rules::kLegs: return { "on your leg", "à la jambe" };
		case Rules::kFeet: return { "on your foot", "au pied" };
		default: return { "there", "là" };
		}
	}

	// a_spoken: only what has a voice: nobody is named. a_pick: any number, the same one says the same thing. a_knows: someone close, who would know who made it (a follower, a spouse)
	inline Said About(const Skin::Mark& m, int a_part, unsigned a_pick, bool a_knows, bool a_spoken = false)
	{
		const Noun        n = What(m);
		const auto [we, wf] = Where(a_part);
		const std::string en = std::format("{} {}", n.en, we), fr = std::format("{} {}", n.fr, wf);
		const auto        pick = [&](std::initializer_list<Said> a) { return *(a.begin() + a_pick % a.size()); };
		const bool        pl = n.plural;
		const std::string by = Skin::Said(m.by);
		if (m.rate > 1.01f && m.age < 1.95f) {  // bandaged
			if (m.soiled >= Rules::kFoul)
				return pick({ { std::format("That bandage {} needs changing, friend.", we), std::format("Ton bandage {} est à changer, l'ami.", wf) },
					{ std::format("That bandage {} has seen better days. Change it.", we), std::format("Ce bandage {} a fait son temps. Change-le.", wf) } });
			return pick({ { std::format("That bandage {} won't hold forever.", we), std::format("Ce bandage {} ne tiendra pas éternellement.", wf) },
				{ std::format("That bandage {} looks well tied.", we), std::format("Ce bandage {} a l'air bien serré.", wf) } });
		}
		if (Rules::IsBruise(m)) {
			if (m.age > 1.2f && m.age < 2.2f)
				return pick({ { Cap(en) + " is turning green.", Cap(fr) + " vire au vert." }, { Cap(en) + " is fading, at least.", Cap(fr) + " s'en va, au moins." } });
			return pick({ { Cap(en) + " looks painful.", Cap(fr) + " a l'air douloureux." }, { "Who gave you " + en + "?", "Qui t'a fait " + fr + " ?" } });
		}
		if (m.age < 1.0f)
			return pick({ n.burn ? Said{ Cap(en) + " is still raw.", Cap(fr) + " est encore à vif." } : Said{ Cap(en) + (pl ? " are" : " is") + " still bleeding.", Cap(fr) + (pl ? " saignent" : " saigne") + " encore." },
				{ "You should get " + en + " seen to.", "Tu devrais faire soigner " + fr + "." } });
		if (m.age < 2.0f)
			return pick({ { Cap(en) + (pl ? " are" : " is") + " healing, at least.", Cap(fr) + (pl ? " guérissent" : " guérit") + ", au moins." },
				{ "Don't pick at " + en + ".", "Ne gratte pas " + fr + "." } });
		if (a_knows && !by.empty() && a_spoken)
			return { "I remember the day you got " + en + ".", "Je me souviens du jour où tu as eu " + fr + "." };
		if (a_knows && !by.empty())
			return pick({ { Cap(en) + "... " + by + "'s doing, wasn't it?", Cap(fr) + "... c'est " + by + " qui t'a fait ç" "a, hein ?" },
				{ "I remember " + en + ". " + by + ".", "Je me souviens de " + fr + ". " + by + "." } });
		return pick({ { "Where did you get " + en + "?", "D'où te vient " + fr + " ?" }, { Cap(en) + " has a story, I'd wager.", Cap(fr) + " a une histoire, je parie." } });
	}

	// the one that catches the eye: the worst, the freshest, the largest
	inline const Skin::Mark* Notable(const std::vector<const Skin::Mark*>& a_shown)
	{
		const Skin::Mark* best = nullptr;
		float             most = -1.0f;
		for (auto* m : a_shown) {
			const float w = static_cast<float>((std::min)(m->level, 2u)) * 2.0f + (m->age < 1.0f ? 3.0f : m->age < 2.0f ? 1.5f : 0.0f) + (std::min)(m->half, 10.0f) * 0.2f + (m->head ? 1.0f : 0.0f);
			if (w > most) {
				most = w;
				best = m;
			}
		}
		return best;
	}
}
