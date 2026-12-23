// Procedural Combat Scars - what a blow leaves, how big, and how it heals. No game code: tools\skin_test checks this file.
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
// Sizes in model units (1 is about 1.43 cm), times in days of the game. The reasons: ..\..\BLESSURES.md, ETENDUE_ET_SOINS.md.
#pragma once

#include "Skin.h"

#include <string_view>

namespace PCS::Rules
{
	enum Weapon : int
	{
		kDagger,
		kSword,
		kGreatsword,
		kAxe,
		kBattleaxe,
		kMace,
		kWarhammer,
		kClaws,
		kArrow,
		kFist,
		kBite,
		kHorns,
		kHooves,
		kWeapons
	};
	struct Name
	{
		const char *en, *fr;
	};
	inline constexpr Name kNames[kWeapons]{ { "dagger", "dague" }, { "sword", "épée" }, { "greatsword", "espadon" }, { "axe", "hache" }, { "battleaxe", "hache de guerre" }, { "mace", "masse" },
		{ "warhammer", "marteau de guerre" }, { "claws", "griffes" }, { "arrow", "flèche" }, { "fist", "poing" }, { "bite", "morsure" }, { "horns", "cornes" }, { "hooves", "sabots" } };

	enum Shape : std::uint32_t  // as Scars.hlsli
	{
		kCut,
		kChop,
		kRakes,
		kHole,
		kCrush,
		kFangs = 21,  // 5 to 20: spells, Magic.h
		kTorn,        // skin torn off
		kBone,        // open to the bone
		kEar,         // a split ear
		kSplit,       // a lip, a brow, a nostril split: a cut that gapes
		kGouge,       // 0.9.7: a piece of flesh torn out, a round hollow (bites, claws, maces, hooves)
		kFlap,        // 0.9.7: a flap of skin cut and hanging, its inside showing (blades, axes)
		kMuscle,      // 0.9.7: open deep where no bone is near: the muscle bare (belly, thighs)
		kFlayed,      // 0.9.14: skin torn off over a wide place: fat, muscle, on a trunk the gut (Ripped.hlsli)
		kFaceTorn,    // 0.9.14: a face torn: the cheek open to the teeth, the bone bare
		// 0.9.8 (CATALOGUE_PLAIES.md, More.hlsli)
		kSerrated = 40, kSlash, kGraze, kSnake, kSting, kWelt, kVeins, kKeloid, kStitched, kWedge, kAslant, kArrowGraze, kTalons, kWideBite, kSplashes, kSoulBurn, kIceSpike, kChain, kAcidRuns,
		kOldScars,  // 0.9.29: old marks melted into one patch (Melt.h); deep: how many lines
		kMoreEnd
	};
	inline constexpr std::uint32_t kMoreFirst = kSerrated;
	inline constexpr struct
	{
		const char *en, *fr;
	} kMoreNames[kMoreEnd - kMoreFirst]{ { "serrated cut", "coupure en dents de scie" }, { "slash", "estafilade" }, { "graze", "éraflure" }, { "snake bite", "morsure de serpent" },
		{ "sting", "piqûre de dard" }, { "welt", "zébrure" }, { "poisoned veins", "veines empoisonnées" }, { "keloid", "chéloïde" }, { "stitched", "échelle de suture" },
		{ "wedge", "entaille en coin" }, { "thrust aslant", "estoc de biais" }, { "arrow graze", "flèche rasante" }, { "talons", "griffes d'oiseau" }, { "wide bite", "morsure large" },
		{ "splashes of fire", "éclaboussures de feu" }, { "soul burn", "brûlure d'âme" }, { "ice spike", "pic de glace" }, { "chain of lightning", "chapelet de foudre" }, { "acid runs", "coulures d'acide" }, { "old scars", "vieilles cicatrices" } };
	inline bool IsMore(std::uint32_t a_shape) { return a_shape >= kMoreFirst && a_shape < kMoreEnd; }
	enum Level : std::uint32_t
	{
		kLight,   // gone in a few days
		kSerious, // a scar for some weeks
		kLasting  // for life
	};
	enum Fate : std::uint32_t  // the player's word on one scar
	{
		kByRule,
		kKeep,
		kLetGo
	};
	enum Permanent : int  // the setting
	{
		kNever,
		kByWound,
		kAlways
	};

	struct Size
	{
		float         half, wide, deep;  // kCrush: deep is the bruise's radius
		std::uint32_t shape;
	};
	inline constexpr Size kSizes[kWeapons]{
		{ 3.4f, 0.16f, 3.0f, kCut },    // dagger
		{ 7.5f, 0.26f, 5.0f, kCut },    // sword
		{ 16.5f, 0.40f, 9.0f, kCut },   // greatsword
		{ 3.6f, 0.50f, 4.0f, kChop },   // axe
		{ 7.0f, 0.75f, 6.0f, kChop },   // battleaxe
		{ 2.8f, 0.46f, 5.2f, kCrush },  // mace
		{ 3.8f, 0.55f, 6.8f, kCrush },  // warhammer
		{ 5.0f, 0.20f, 4.0f, kRakes },  // claws
		{ 0.55f, 0.42f, 1.5f, kHole },  // arrow
		{ 0.6f, 0.002f, 3.2f, kCrush }, // fist: the bruise alone
		{ 2.4f, 0.32f, 2.5f, kFangs },  // bite
		{ 1.9f, 0.55f, 4.0f, kChop },   // horns, tusks: short, wide and deep
		{ 1.4f, 0.22f, 5.5f, kCrush },  // hooves
	};

	// how hard a weapon is on the flesh, whatever the damage told: added to the score
	inline constexpr float kHarsh[kWeapons]{ 0.02f, 0.06f, 0.14f, 0.10f, 0.16f, 0.04f, 0.12f, 0.08f, 0.10f, 0.0f, 0.08f, 0.12f, 0.06f };

	// the damage as a share of the health: the player's own, or an ordinary person's when that is more. A hero of 2500 points of
	// health loses 2% to a warhammer: the flesh is opened all the same
	inline constexpr float kFlesh = 250.0f;
	inline float           Hurt(float a_points, float a_full)
	{
		return std::isfinite(a_points) && a_points > 0.0f ? std::clamp(a_points / std::clamp(a_full, 1.0f, kFlesh), 0.0f, 1.0f) : 0.0f;
	}

	struct Blow
	{
		int   weapon = kSword;
		float hurt = 0.06f;        // the share of the full health it took
		float left = 1.0f;         // the share of health left after it
		bool  power = false, crit = false;
		float grow = 1.0f;         // a beast's: how large its claws or its jaws are
	};
	struct Wound
	{
		bool          make = false;
		std::uint32_t level = kLight;
		Size          size{};
		float         score = 0;
	};

	inline float Score(const Blow& b)
	{
		const float low = b.left < 0.35f ? (0.35f - (std::max)(b.left, 0.0f)) * 1.2f : 0.0f;  // near death
		return 2.5f * std::clamp(b.hurt, 0.0f, 1.0f) + (b.power ? 0.15f : 0.0f) + (b.crit ? 0.10f : 0.0f) + low + (b.weapon >= 0 && b.weapon < kWeapons ? kHarsh[b.weapon] : 0.0f);
	}

	// a_roll: 0..1 at random; a_often: the setting (1: as it is, 0: never)
	inline Wound Decide(const Blow& b, float a_roll, float a_often)
	{
		Wound w;
		if (b.weapon < 0 || b.weapon >= kWeapons || a_often <= 0.0f)
			return w;
		w.score = Score(b);
		const float chance = w.score < 0.12f ? 0.75f : w.score < 0.28f ? 0.95f : 1.0f;
		w.make = a_roll < chance * a_often;
		w.level = w.score < 0.28f ? kLight : w.score < 0.80f ? kSerious : kLasting;
		if (b.weapon == kFist)
			w.level = kLight;
		w.size = kSizes[b.weapon];
		const float s = 0.75f + 0.45f * std::clamp(w.score / 0.8f, 0.0f, 1.0f);
		w.size.half *= b.weapon == kArrow ? 1.0f : s;
		w.size.wide *= b.weapon == kArrow || b.weapon == kFist ? 1.0f : (0.5f + 0.5f * s);
		if (w.size.shape == kCrush)
			w.size.deep *= s;
		const float g = std::clamp(b.grow, 0.4f, 2.5f);
		w.size.half *= g;
		w.size.wide *= std::sqrt(g);
		if (w.size.shape == kCrush || w.size.shape == kFangs)
			w.size.deep = (std::min)(w.size.deep * g, 14.0f);
		return w;
	}

	// ---- the way it runs
	struct Axis
	{
		Skin::V3    way{};          // on the skin; zero: not known
		bool        stab = false;   // the point went in: a short slit
		const char* from = "";
	};
	// a_n: the way the skin faces, a_move: the way the weapon moves, a_blade: its length (zero: not known), all in the world.
	// A slash runs the way the edge moves. An edge that comes straight in leaves its own line: the blade's, the axe's
	inline Axis AxisOf(int a_weapon, const Skin::V3& a_n, const Skin::V3& a_move, const Skin::V3& a_blade)
	{
		const auto flat = [&](const Skin::V3& v) { return v - a_n * Skin::Dot(v, a_n); };
		const bool edged = a_weapon == kDagger || a_weapon == kSword || a_weapon == kGreatsword, axe = a_weapon == kAxe || a_weapon == kBattleaxe;
		const bool blade = Skin::Len(a_blade) > 0.5f, moves = Skin::Len(a_move) > 0.5f;
		const float into = moves ? std::fabs(Skin::Dot(a_move, a_n)) : 0.0f;
		Axis        r;
		r.stab = edged && blade && moves && into > 0.75f && std::fabs(Skin::Dot(a_blade, a_n)) > 0.75f;
		if (blade && !r.stab && (axe || (edged && into > 0.75f)))
			if (const auto f = flat(a_blade); Skin::Len(f) > 0.35f) {
				r.way = Skin::Unit(f);
				r.from = "the edge's line";
				return r;
			}
		if (moves)
			if (const auto f = flat(a_move); Skin::Len(f) > 0.25f) {
				r.way = Skin::Unit(f);
				r.from = "the swing";
			}
		return r;
	}
	inline void Stab(Size& io)
	{
		io.half = std::clamp(io.half * 0.30f, 0.9f, 1.8f);
		io.wide = std::clamp(io.wide * 1.3f, 0.20f, 0.34f);
	}
	// not known: as that weapon strikes most often. Radians from the level; a right hand's goes down from the attacker's right
	inline float Slant(int a_weapon, bool a_power, bool a_left, float a_roll, float a_roll2)
	{
		struct Range
		{
			float lo, hi;
		};
		constexpr Range usual[kWeapons]{ { 10, 60 }, { 20, 60 }, { 15, 55 }, { 40, 75 }, { 35, 70 }, { 0, 90 }, { 0, 90 }, { 30, 70 }, { 0, 90 }, { 0, 90 }, { 0, 25 }, { 40, 90 }, { 0, 90 } };
		Range           r = usual[std::clamp(a_weapon, 0, kWeapons - 1)];
		if (a_power && (a_weapon == kSword || a_weapon == kGreatsword || a_weapon == kAxe || a_weapon == kBattleaxe))
			r = { 55, 85 };  // from above
		const bool back = a_roll2 > 0.75f;  // a backhand
		return (r.lo + (r.hi - r.lo) * a_roll) * 0.0174533f * (a_left != back ? -1.0f : 1.0f);
	}

	// an open wound: a hard blow of an edge, the skin gapes; it closes as it heals, but leaves a wider mark than a plain cut
	inline bool Gapes(int a_weapon, float a_score)
	{
		const bool edged = a_weapon == kDagger || a_weapon == kSword || a_weapon == kGreatsword || a_weapon == kAxe || a_weapon == kBattleaxe;
		return (edged && a_score >= 0.40f) || (a_weapon == kClaws && a_score >= 0.50f);
	}
	inline void Gape(Size& io, float a_score)
	{
		const float more = 1.8f + 1.0f * std::clamp((a_score - 0.4f) / 0.6f, 0.0f, 1.0f);
		if (io.shape == kCut)
			io.shape = kSplit;
		io.wide = std::clamp(io.wide * more, 0.36f, io.shape == kRakes ? 0.40f : 1.05f);
	}

	// ---- beasts: what each strikes with, by the name of its race (lower case; 474 were read)
	struct Beast
	{
		int   weapon;  // -1: too small to leave a scar
		float grow;
	};
	inline Beast BeastOf(std::string_view a_race, int a_turn)
	{
		const auto is = [&](std::initializer_list<std::string_view> a_words) { return std::ranges::any_of(a_words, [&](auto w) { return a_race.find(w) != a_race.npos; }); };
		const bool often = a_turn % 3 != 0, large = is({ "giant", "large", "elite", "overlord", "ancient" });
		if (is({ "dwarven", "dwemer" }))
			return is({ "centurion", "forgemaster" }) ? Beast{ kWarhammer, 1.2f } : is({ "ballista" }) ? Beast{ kArrow, 1.4f } : is({ "spider", "crab" }) ? Beast{ kDagger, 0.9f } : Beast{ kSword, 1.0f };
		if (is({ "chicken", "hare", "rabbit", "bubble" }))
			return { -1, 1.0f };
		if (is({ "draugr", "skele", "boneman", "zombie", "wight" }))
			return { is({ "giant", "colossus", "hulking" }) ? kWarhammer : kClaws, is({ "giant", "colossus", "hulking" }) ? 1.0f : 0.8f };
		if (is({ "dragonpriest" }))
			return { kClaws, 0.9f };
		if (is({ "dragon", "wyrm", "drake", "alduin", "leviathan" }))
			return often ? Beast{ kBite, 2.2f } : Beast{ kClaws, 1.8f };
		if (is({ "spider", "arachas", "chaurus", "shalk", "centipede", "scorpion", "snake", "hopper", "parasite", "leech", "worm", "elytra", "kreen", "beetle" }))
			return { kBite, large ? 1.5f : 1.0f };
		if (is({ "swarm", "skeever", "slaughterfish" }))
			return { kBite, 0.7f };
		if (is({ "werewolf", "werebear", "skinwalker", "wildshape", "vampirebeast" }))
			return often ? Beast{ kClaws, 1.4f } : Beast{ kBite, 1.3f };
		if (is({ "wolf", "hound", "dog", "husky", "howlpack" }))
			return often ? Beast{ kBite, 1.1f } : Beast{ kClaws, 0.8f };
		if (is({ "fox" }))
			return { kBite, 0.7f };
		if (is({ "troll", "gargo", "daedroth", "clannfear", "clannroth", "hunger" }))
			return often ? Beast{ kClaws, 1.3f } : Beast{ kBite, 1.2f };
		if (is({ "bear" }))
			return often ? Beast{ kClaws, 1.5f } : Beast{ kBite, 1.5f };
		if (is({ "sabrecat", "snowleopard", "cattotem" }))
			return often ? Beast{ kClaws, 1.3f } : Beast{ kBite, 1.4f };
		if (is({ "crab" }))
			return { kBite, 0.8f };
		if (is({ "mammoth" }))
			return often ? Beast{ kHorns, 2.0f } : Beast{ kHooves, 2.0f };
		if (is({ "horker", "boar" }))
			return { kHorns, 1.1f };
		if (is({ "minotaur", "kirin" }))
			return { kHorns, 1.6f };
		if (is({ "deer", "elk", "stag" }))
			return often ? Beast{ kHorns, 1.0f } : Beast{ kHooves, 1.0f };
		if (is({ "goat" }))
			return { kHorns, 0.8f };
		if (is({ "cow" }))
			return often ? Beast{ kHorns, 1.0f } : Beast{ kHooves, 1.1f };
		if (is({ "horse" }))
			return often ? Beast{ kHooves, 1.2f } : Beast{ kBite, 0.9f };
		if (is({ "flame", "fire", "sunatronach", "coldflame" }) && is({ "atronach", "lord" }))
			return { kFist, 1.2f };  // its flames do the rest (Magic.h)
		if (is({ "atronach", "golem", "lurker", "giant", "colossus", "titan", "minigolem", "stone", "treant", "gnarl", "karstaag", "keeper" }))
			return { kWarhammer, 1.0f };
		return a_turn % 3 == 0 ? Beast{ kBite, 1.0f } : Beast{ kClaws, 1.0f };
	}

	// ---- the parts of the body (rest pose)
	enum Part : int
	{
		kAnywhere,
		kHead,
		kArms,
		kHands,
		kTorso,
		kBack,
		kLegs,
		kFeet,
		kParts
	};
	inline constexpr Name kPartNames[kParts]{ { "anywhere", "au hasard" }, { "head", "tête" }, { "arms", "bras" }, { "hands", "mains" }, { "torso", "torse" }, { "back", "dos" }, { "legs", "jambes" }, { "feet", "pieds" } };
	inline int PartAt(const Skin::V3& a_at, const Skin::V3& a_n, bool a_head)
	{
		if (a_head)
			return kHead;
		const float x = std::fabs(a_at.x);
		if (a_at.z > 57.0f && x > 15.5f + (std::max)(0.0f, 92.0f - a_at.z) * 0.10f)
			return x > 27.6f && a_at.z < 78.0f ? kHands : kArms;
		return a_at.z < 12.0f ? kFeet : a_at.z < 68.0f ? kLegs : a_n.y < -0.25f ? kBack : kTorso;
	}
	// a bruise larger than the limb paints it whole and hides the wounds
	inline float BruiseMost(int a_part)
	{
		constexpr float most[kParts]{ 7.0f, 2.8f, 3.2f, 2.0f, 7.0f, 7.0f, 4.6f, 2.2f };
		return most[std::clamp(a_part, 0, kParts - 1)];
	}
	// where a blow lands when nothing tells: the trunk most of all. (What Core Impact Framework tells is the WEAPON's place as it meets the
	// body's outline: 121 blows of 150 on the fingers and the toes in Procedural Armor Destruction's log, 40 bruises on the legs in ours)
	// From behind (0.9.5) the back takes most: no arm is raised against what one does not see (0.9.4's log: of 61 marks on the back, 53
	// drawn at random, and from behind the front's shares sent most to the arms and the head)
	inline int Likely(float a_roll, bool a_behind)
	{
		if (a_behind) {
			constexpr float share[]{ 0.60f, 0.12f, 0.12f, 0.10f, 0.03f };
			constexpr int   part[]{ kBack, kHead, kArms, kLegs, kHands };
			for (int i = 0; i < 5; ++i)
				if ((a_roll -= share[i]) <= 0)
					return part[i];
			return kFeet;
		}
		constexpr float share[]{ 0.38f, 0.25f, 0.16f, 0.11f, 0.05f };
		const int       part[]{ kTorso, kArms, kHead, kLegs, kHands };
		for (int i = 0; i < 5; ++i)
			if ((a_roll -= share[i]) <= 0)
				return part[i];
		return kFeet;
	}
	// how far from the hand its weapon strikes (the game's units)
	inline constexpr float kLength[kWeapons]{ 24, 52, 78, 46, 70, 46, 72, 0, 0, 0, 0, 0, 0 };

	// a fight marks more than the place struck: arms put in the way, a beast that clings to the back. Where the second wound goes
	inline int Elsewhere(int a_weapon, float a_roll)
	{
		if (a_weapon == kArrow)
			return kAnywhere;  // none
		const bool      beast = a_weapon == kClaws || a_weapon == kBite || a_weapon == kHorns || a_weapon == kHooves;
		constexpr float people[kParts]{ 0, 0.30f, 0.26f, 0.08f, 0, 0.22f, 0.10f, 0.04f }, beasts[kParts]{ 0, 0.18f, 0.24f, 0.07f, 0, 0.30f, 0.17f, 0.04f };
		for (int p = kHead; p < kParts; ++p)
			if ((a_roll -= beast ? beasts[p] : people[p]) <= 0)
				return p;
		return kArms;
	}

	// ---- the face: wounds that have their own place there. x: to the side, up: from the ears' height (rest pose)
	struct FaceWound
	{
		Name          name;
		float         x, up, angle;  // degrees from the level
		Size          size;
		std::uint32_t by;  // which weapons do it (bits)
	};
	inline constexpr std::uint32_t kBlades = 1u << kDagger | 1u << kSword | 1u << kGreatsword, kAxes = 1u << kAxe | 1u << kBattleaxe, kBlunt = 1u << kMace | 1u << kWarhammer | 1u << kFist | 1u << kHooves;
	inline constexpr int           kFaceWounds = 11;
	inline constexpr FaceWound     kFace[kFaceWounds]{
		{ { "across the eye", "oeil balafré" }, 2.2f, 0.9f, -84, { 3.0f, 0.17f, 2.4f, kCut }, kBlades | kAxes },
		{ { "black eye", "oeil au beurre noir" }, 1.9f, 0.1f, 0, { 0.6f, 0.002f, 2.1f, kCrush }, kBlunt },
		{ { "gash on the cheekbone", "pommette ouverte" }, 2.7f, -1.9f, 25, { 1.5f, 0.24f, 2.2f, kSplit }, kBlades | kAxes | kBlunt },
		{ { "broken nose", "nez cassé" }, 0.0f, -1.3f, 8, { 0.7f, 0.16f, 1.9f, kCrush }, kBlunt },
		{ { "cut across the nose", "nez entaillé" }, 0.2f, -1.4f, 12, { 2.6f, 0.15f, 2.6f, kCut }, kBlades | kAxes },
		{ { "gash on the forehead", "front ouvert" }, 1.1f, 4.0f, 18, { 1.9f, 0.23f, 2.2f, kSplit }, kBlades | kAxes | kBlunt | 1u << kHorns },
		{ { "split chin", "menton fendu" }, 0.4f, -7.4f, 10, { 1.0f, 0.20f, 1.8f, kSplit }, kBlades | kBlunt },
		{ { "slit at the mouth", "bouche tailladée" }, 2.1f, -5.0f, 24, { 1.3f, 0.18f, 2.0f, kSplit }, kBlades },
		{ { "claws on the cheek", "joue griffée" }, 2.9f, -3.3f, 55, { 2.6f, 0.14f, 2.4f, kRakes }, 1u << kClaws },
		{ { "claws over the eye", "oeil griffé" }, 1.9f, 1.0f, -76, { 2.9f, 0.14f, 2.4f, kRakes }, 1u << kClaws },
		{ { "bite on the jaw", "mâchoire mordue" }, 3.0f, -5.0f, 20, { 1.3f, 0.24f, 2.2f, kFangs }, 1u << kBite },
	};
	struct FaceSpot
	{
		Skin::Found at;
		Skin::V3    way;
	};
	inline FaceSpot FaceSpotOf(const Skin::Mesh& a_head, int a_i, int a_side)
	{
		FaceSpot   r;
		const auto ear = Skin::Ear(a_head, a_side);
		if (ear.tri < 0)
			return r;
		const auto& f = kFace[a_i];
		r.at = Skin::Ray(a_head, { f.x * a_side, 60.0f, ear.at.z + f.up }, { 0, -1, 0 });
		const float a = f.angle * 0.0174533f;
		r.way = { std::cos(a) * a_side, 0, std::sin(a) };
		return r;
	}

	// through an armour: a heavy or blunt blow still bruises
	inline bool Bruises(int a_weapon, float a_score)
	{
		return a_weapon == kMace || a_weapon == kWarhammer || a_weapon == kHooves || (a_score >= 0.45f && a_weapon != kArrow && a_weapon != kDagger && a_weapon != kFist);
	}

	// ---- gore: what the worst blows do instead of a plain cut. a_gore: 0 none, 1 moderate, 2 strong
	enum class Gore
	{
		kNo,
		kTear,
		kDeep,
		kGouge,
		kFlap,
		kMuscle,
		kFlayed,   // 0.9.14: extreme gore
		kFaceTorn
	};
	// 0.9.7: a tear is not always the same: what tears with teeth, claws or a heavy head takes a piece out; an edge lifts a flap
	inline Gore Variant(Gore a_what, int a_weapon, float a_roll)
	{
		if (a_what != Gore::kTear)
			return a_what;
		const bool beast = a_weapon == kBite || a_weapon == kClaws || a_weapon == kHorns || a_weapon == kHooves || a_weapon == kMace || a_weapon == kWarhammer;
		const bool edge = a_weapon == kSword || a_weapon == kGreatsword || a_weapon == kAxe || a_weapon == kBattleaxe || a_weapon == kDagger;
		if (beast && a_roll < 0.50f)
			return Gore::kGouge;
		if (edge && a_roll < 0.40f)
			return Gore::kFlap;
		return Gore::kTear;
	}
	inline Gore GoreOf(int a_weapon, float a_score, int a_gore, float a_roll)
	{
		if (a_gore <= 0 || a_weapon < 0 || a_weapon >= kWeapons)
			return Gore::kNo;
		constexpr float tear[kWeapons]{ 0, 0.15f, 0.30f, 0.30f, 0.40f, 0.30f, 0.45f, 0.65f, 0, 0, 0.55f, 0.50f, 0.10f };   // how likely a weapon is to tear
		constexpr float deep[kWeapons]{ 0, 0.10f, 0.35f, 0.40f, 0.60f, 0.25f, 0.50f, 0.15f, 0, 0, 0.20f, 0.30f, 0 };   // ... to go to the bone
		const float     from = a_gore >= 3 ? 0.42f : a_gore >= 2 ? 0.50f : 0.66f, more = a_gore >= 3 ? 1.9f : a_gore >= 2 ? 1.4f : 0.8f;
		if (a_score < from)
			return Gore::kNo;
		// 0.9.14: extreme (3): a heavy blow by a great blade, an axe, a hammer, claws or teeth tears the skin off wide
		constexpr float flay[kWeapons]{ 0, 0.05f, 0.30f, 0.12f, 0.35f, 0.08f, 0.25f, 0.35f, 0, 0, 0.30f, 0.25f, 0.05f };
		if (a_gore >= 3 && a_score >= 0.75f && a_roll < flay[a_weapon] * (std::min)(1.0f, 0.5f + (a_score - 0.75f)))
			return Gore::kFlayed;
		const float worse = (std::min)(1.0f, 0.6f + (a_score - from));
		if (a_gore >= 2 && a_score >= 0.80f && a_roll < deep[a_weapon] * worse)
			return Gore::kDeep;
		return a_roll < tear[a_weapon] * more * worse + (a_gore >= 2 && a_score >= 0.80f ? deep[a_weapon] * worse : 0.0f) ? Gore::kTear : Gore::kNo;
	}
	// is there a bone just under the skin there (rest pose)? Ribs, arms, hands, shins, feet, the skull: yes. Belly, thighs: no
	inline bool BoneNear(const Skin::V3& a_at, bool a_head)
	{
		if (a_head)
			return true;
		const float x = std::fabs(a_at.x);
		if (a_at.z > 57.0f && x > 15.5f + (std::max)(0.0f, 92.0f - a_at.z) * 0.10f)
			return true;
		return a_at.z > 91.0f || a_at.z < 44.0f;
	}
	inline Size GoreSize(Gore a_what, int a_weapon, float a_score, bool a_head)
	{
		const float s = 0.75f + 0.5f * std::clamp(a_score, 0.0f, 1.0f);
		const bool  wide = a_weapon == kMace || a_weapon == kWarhammer || a_weapon == kClaws || a_weapon == kBite;
		Size        r = a_what == Gore::kDeep   ? Size{ 3.0f * s, 1.05f * s, 4.5f, kBone } :
		                a_what == Gore::kGouge  ? Size{ 1.7f * s, 1.45f * s, 4.5f, kGouge } :
		                a_what == Gore::kFlap   ? Size{ 2.6f * s, 1.15f * s, 4.5f, kFlap } :
		                a_what == Gore::kMuscle ? Size{ 3.4f * s, 1.00f * s, 4.5f, kMuscle } :
		                a_what == Gore::kFlayed ? Size{ 7.5f * s, 4.8f * s, 6.0f, kFlayed } :
		                a_what == Gore::kFaceTorn ? Size{ 2.5f * s, 1.45f * s, 3.0f, kFaceTorn } :
		                                          Size{ 3.1f * s, (wide ? 1.75f : 1.35f) * s, 4.5f, kTorn };
		if (a_weapon == kGreatsword || a_weapon == kBattleaxe)
			r.half *= 1.35f;
		if (a_head && a_what == Gore::kFaceTorn)
			return r;
		if (a_head) {
			r.half = (std::min)(r.half, 1.9f);
			r.wide = (std::min)(r.wide, a_what == Gore::kDeep || a_what == Gore::kMuscle ? 0.60f : 0.95f);
			r.deep = 2.2f;
		}
		return r;
	}

	// 0.9.8: what kind of beast bites or claws (its race's editor id, lower case): a snake, a stinger, a bird, a large beast
	inline constexpr std::uint32_t kHintPlant = 1000, kHintTentacle = 1001;  // 0.9.9: thorns (spriggans), suckers (lurkers, dreughs)
	inline std::uint32_t HintOf(std::string_view a_race)
	{
		const auto is = [&](std::initializer_list<std::string_view> a_words) { return std::ranges::any_of(a_words, [&](auto w) { return a_race.find(w) != a_race.npos; }); };
		if (is({ "spriggan", "treant", "briar" }))
			return kHintPlant;
		if (is({ "lurker", "dreugh", "seeker", "tentacle", "octopus", "netch" }))
			return kHintTentacle;
		if (is({ "snake", "serpent", "naga", "lamia" }))
			return kSnake;
		if (is({ "spider", "chaurus", "scorpion", "insect", "wasp", "bee", "beetle", "mosquito", "netch" }))
			return kSting;
		if (is({ "hagraven", "harpy", "bird", "hawk", "crow", "raven", "cliffracer", "spriggan", "eagle", "owl" }))
			return kTalons;
		if (is({ "bear", "troll", "sabre", "sabercat", "lion", "tiger", "werebear" }))
			return kWideBite;
		return 0;
	}
	// 0.9.8: the catalogue's wounds, in the place of a plain one, now and then. 0: the plain one
	inline std::uint32_t MoreOf(int a_weapon, std::uint32_t a_hint, std::uint32_t a_shape, float a_score, bool a_stab, float a_roll)
	{
		if (a_weapon == kBite && a_hint == kSnake)
			return kSnake;
		if (a_weapon == kBite && a_hint == kSting && a_roll < 0.70f)
			return kSting;
		if (a_weapon == kClaws && a_hint == kTalons && a_roll < 0.80f)
			return kTalons;
		if (a_weapon == kBite && a_hint == kWideBite && a_roll < 0.50f)
			return kWideBite;
		if (a_weapon == kClaws && a_score < 0.20f && a_roll < 0.30f)
			return kWelt;  // a swipe that did not cut
		if (a_stab)
			return (a_weapon == kDagger || a_weapon == kSword || a_weapon == kGreatsword) && a_roll < 0.40f ? kAslant : 0u;
		if (a_shape == kChop && (a_weapon == kAxe || a_weapon == kBattleaxe))
			return a_roll < 0.35f ? kWedge : 0u;
		if (a_weapon == kArrow)
			return a_roll < 0.20f ? kArrowGraze : 0u;
		if (a_shape == kCut && (a_weapon == kSword || a_weapon == kGreatsword) && a_roll < 0.12f)
			return kSerrated;
		if (a_shape == kCut && (a_weapon == kDagger || a_weapon == kSword) && a_score < 0.25f && a_roll < 0.47f)
			return kSlash;
		if (a_shape == kCut && a_score < 0.20f && a_roll < 0.59f)
			return kGraze;
		return 0;
	}
	inline Size MoreSize(std::uint32_t a_kind, const Size& a_was)
	{
		switch (a_kind) {
		case kSerrated:   return { a_was.half, (std::max)(a_was.wide, 0.35f), 3.0f, a_kind };
		case kSlash:      return { a_was.half * 1.2f, 0.10f, 3.0f, a_kind };
		case kGraze:      return { (std::min)(a_was.half, 4.5f), 1.0f, 3.0f, a_kind };
		case kSnake:      return { 1.0f, 0.6f, 3.0f, a_kind };
		case kSting:      return { 1.0f, 0.3f, 3.0f, a_kind };
		case kWelt:       return { a_was.half * 1.1f, 0.45f, 3.0f, a_kind };
		case kVeins:      return { 4.0f, 0.5f, 3.0f, a_kind };
		case kWedge:      return { a_was.half * 0.8f, (std::max)(a_was.wide, 0.6f), 3.0f, a_kind };
		case kAslant:     return { 2.5f, 0.25f, 3.0f, a_kind };
		case kArrowGraze: return { 2.5f, 0.35f, 3.0f, a_kind };
		case kTalons:     return { 4.5f, 0.12f, 3.0f, a_kind };
		case kWideBite:   return { 2.8f, 0.5f, 3.0f, a_kind };
		case kSplashes:   return { 5.0f, 1.0f, 3.0f, a_kind };
		case kSoulBurn:   return { 4.0f, 1.2f, 3.0f, a_kind };
		case kIceSpike:   return { 1.0f, 0.3f, 3.0f, a_kind };
		case kChain:      return { 5.0f, 0.2f, 3.0f, a_kind };
		case kAcidRuns:   return { 4.0f, 0.5f, 3.0f, a_kind };
		case kStitched:   return { a_was.half, (std::min)(a_was.wide, 0.2f), 3.0f, a_kind };
		case kKeloid:     return { a_was.half, 0.3f, 3.0f, a_kind };
		default:          return a_was;
		}
	}

	// on the head everything is small
	inline void OnHead(Size& io)
	{
		io.half = (std::min)(io.half, io.shape == kChop ? 2.8f : io.shape == kRakes ? 3.0f : 3.8f);
		io.wide = (std::min)(io.wide, io.shape == kChop ? 0.30f : io.shape == kHole || io.shape == kFangs ? 0.26f : 0.16f);
		io.deep = io.shape == kCrush ? std::clamp(io.deep * 0.7f, 1.5f, 3.4f) : (std::min)(io.deep, 2.2f);
	}

	// ---- time
	struct State
	{
		float age = 0;       // 0 fresh, 1 scab, 2 pink, 3 healed
		float strength = 1;  // 0: nothing left
	};
	inline bool Stays(std::uint32_t a_level, std::uint32_t a_fate, int a_permanent)
	{
		if (a_fate != kByRule)
			return a_fate == kKeep;
		return a_permanent == kNever ? false : a_permanent == kAlways ? a_level >= kSerious : a_level >= kLasting;
	}
	struct Days
	{
		float scab, pink, healed, fades, gone;  // when it is wholly each; from `fades` to `gone` it goes
	};
	// a_real: the time it takes in life. Open for some days, a scab for one to three weeks, red then pink for months, pale in the end
	inline Days DaysOf(std::uint32_t a_level, bool a_real = false)
	{
		if (a_real)
			return a_level == kLight ? Days{ 2.0f, 8.0f, 21.0f, 8.0f, 21.0f } : a_level == kSerious ? Days{ 3.0f, 14.0f, 90.0f, 60.0f, 180.0f } : Days{ 4.0f, 21.0f, 180.0f, 180.0f, 540.0f };
		return a_level == kLight ? Days{ 0.4f, 1.4f, 3.0f, 1.2f, 3.0f } : Days{ 0.8f, 3.5f, 9.0f, 12.0f, 28.0f };
	}

	inline State At(std::uint32_t a_level, bool a_stays, float a_days, bool a_real = false)
	{
		const Days  d = DaysOf(a_level, a_real);
		const float t = (std::max)(a_days, 0.0f);
		State       s;
		s.age = t < d.scab ? t / d.scab : t < d.pink ? 1.0f + (t - d.scab) / (d.pink - d.scab) : t < d.healed ? 2.0f + (t - d.pink) / (d.healed - d.pink) : 3.0f;
		s.strength = a_stays ? 1.0f : std::clamp(1.0f - (t - d.fades) / (d.gone - d.fades), 0.0f, 1.0f);
		return s;
	}
	// how many days make that age (the menu's slider)
	inline float DaysFor(std::uint32_t a_level, float a_age, bool a_real = false)
	{
		const Days  d = DaysOf(a_level, a_real);
		const float a = std::clamp(a_age, 0.0f, 3.0f);
		return a < 1 ? a * d.scab : a < 2 ? d.scab + (a - 1) * (d.pink - d.scab) : d.pink + (a - 2) * (d.healed - d.pink);
	}

	// ---- care. A potion or a healing spell closes a wound, it never takes the mark away; a bandage makes it heal faster, and early
	// enough it leaves less; a balm takes away what is left, little by little
	enum class No  // why not
	{
		kFine,
		kBruise,   // nothing to bandage
		kClosed,   // too late for a bandage
		kAlready,  // bandaged already
		kOpen,     // a balm on an open wound: no
		kKept,     // the player keeps it for life
		kToday     // one balm every half day
	};
	inline bool IsBruise(const Skin::Mark& m) { return (m.chop == kCrush && m.wide < 0.01f) || (m.chop >= 100 && m.chop < 110); }  // 100 to 109: Plaies120's bruises
	// 0.9.41: the wounds a blow can open again: those of a blade, claws, fangs, a point, a tear; not a bruise, a spell's zone, a drawn form
	inline bool Reopens(std::uint32_t a_chop)
	{
		switch (a_chop) {
		case kCut: case kChop: case kRakes: case kHole: case kFangs: case kSplit: case kGouge: case kFlap:
		case kSerrated: case kSlash: case kGraze: case kStitched: case kWedge: case kAslant: case kArrowGraze: case kTalons: case kWideBite:
			return true;
		default:
			return false;
		}
	}
	// 0.9.41: a blow on a scab tears it open, whatever the way of it: struck within its length and its width (model units)
	inline bool OnScab(const Skin::Mark& m, Skin::V3 a_at)
	{
		if (m.age < 0.8f || m.age >= 1.95f || !Reopens(m.chop))
			return false;
		const Skin::V3 d = a_at - m.at;
		const float    along = Skin::Dot(d, m.way), t = std::clamp(along, -m.half, m.half);
		return std::fabs(along) <= m.half + 1.0f && Skin::Len(d - m.way * t) <= m.wide + 1.2f;
	}
	// 0.9.41: a bandage gets dirty, a step a day: 0 clean, 3 foul (to be changed). Not told (put on before 0.9.41): clean
	inline constexpr float kFoul = 3.0f;
	inline float Soiled(const Skin::Mark& m, float a_today)
	{
		if (m.rate <= 1.01f || m.wrapped <= Skin::kNotTold * 0.5f || !std::isfinite(a_today))
			return 0.0f;
		return std::clamp(std::floor(a_today - m.wrapped), 0.0f, kFoul);
	}
	inline No   MayBandage(const Skin::Mark& m)
	{
		return IsBruise(m) ? No::kBruise : m.age >= 2.0f ? No::kClosed : m.rate > 1.01f && m.soiled < kFoul ? No::kAlready : No::kFine;
	}
	inline No MayBalm(const Skin::Mark& m, float a_today)
	{
		return m.fate == kKeep ? No::kKept : m.age < 1.0f && !IsBruise(m) ? No::kOpen : a_today >= m.cared && a_today - m.cared < 0.5f ? No::kToday : No::kFine;
	}
	// the day it was made, so that it has its age today
	inline void SetBorn(Skin::Mark& io, float a_today, float a_speed, bool a_real)
	{
		io.born = a_today - (a_speed > 0 ? DaysFor(io.level, io.age, a_real) / (a_speed * (std::max)(io.rate, 1.0f)) : 0.0f);
	}
	// a_power: 1 a plain cloth
	inline void Bandage(Skin::Mark& io, float a_power, float a_today, float a_speed, bool a_real)
	{
		io.wrapped = a_today;
		io.soiled = 0;
		if (io.rate > 1.01f) {  // 0.9.41: a clean one over a foul one: nothing more taken off, the new one's power
			io.rate = std::clamp(1.0f + a_power, 1.2f, 4.0f);
			SetBorn(io, a_today, a_speed, a_real);
			return;
		}
		io.eased = 0;
		if (io.age < 1.0f && io.level > kLight) {
			--io.level;
			io.eased = 1;
		}
		if (io.age < 1.0f && (io.chop == kCut || io.chop == kChop || io.chop == kSerrated || io.chop == kWedge))
			io.chop = kStitched;  // 0.9.8: closed while open: its stitches show, then a ladder of points on both sides
		io.rate = std::clamp(1.0f + a_power, 1.2f, 4.0f);
		SetBorn(io, a_today, a_speed, a_real);
	}
	// 0.9.34: the bandage taken off, to look at it. Still open: the degree it took off is back, and the wound hurts again; a scab keeps the good of it
	inline bool MayUnbandage(const Skin::Mark& m) { return m.rate > 1.01f && m.age < 2.0f; }
	inline void Unbandage(Skin::Mark& io, float a_today, float a_speed, bool a_real)
	{
		if (io.eased && io.age < 1.0f && io.level < kLasting)
			++io.level;
		io.eased = 0;
		io.rate = 1.0f;
		io.wrapped = Skin::kNotTold;
		io.soiled = 0;
		SetBorn(io, a_today, a_speed, a_real);
	}
	// true: nothing left of it
	inline bool Balm(Skin::Mark& io, float a_power, float a_today)
	{
		io.care += a_power * (io.level == kLight ? 1.5f : io.level == kSerious ? 1.0f : 0.6f) * (io.half > 15.0f ? 0.6f : 1.0f);
		io.cared = a_today;
		return io.care >= 0.97f;
	}
	// a potion, a healing spell: points of health given. Only as far as the scab
	inline void Close(Skin::Mark& io, float a_points, float a_today, float a_speed, bool a_real)
	{
		if (io.age >= 1.0f)
			return;
		io.age = (std::min)(1.0f, io.age + std::clamp(a_points / 600.0f, 0.03f, 0.25f));
		SetBorn(io, a_today, a_speed, a_real);
	}

	// which to give up when there is no room left: the least
	inline float Worth(const Skin::Mark& m, int a_permanent)
	{
		const float size = (std::min)(m.half, 20.0f);
		return (m.fate == kKeep ? 100.0f : 0.0f) + (Stays(m.level, m.fate, a_permanent) ? 20.0f : 0.0f) + 4.0f * static_cast<float>(m.level) + 2.0f * m.strength + 0.15f * size - m.age - (IsBruise(m) ? 4.0f : 0.0f);
	}

	// 0.9.47: is that attacker strong enough to wound the player, when only those may ([Blows] bOnlyStrong)
	inline bool Strong(bool a_boss, bool a_dragon, int a_level, int a_mine, int a_by)
	{
		return a_boss || a_dragon || a_level >= a_mine + a_by;
	}
}
