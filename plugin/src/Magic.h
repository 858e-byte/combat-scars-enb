// Procedural Combat Scars - which scar a harmful magic effect leaves, how large and how deep. No game code: tools\magic_test runs
// this file on every harmful effect of the mods read.
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
// From Procedural Armor Destruction's Element.h (what resists it, its keywords, a few words of its name), with the families armour
// does not care for: blood, death, time... See ..\..\BLESSURES.md.
#pragma once

#include "Rules.h"

#include <cctype>
#include <string>
#include <string_view>

namespace PCS::Magic
{
	enum Family : int
	{
		kNone = -1,
		kFire,
		kColdfire,
		kLava,
		kSun,
		kScald,
		kFrost,
		kShock,
		kVenom,
		kAcid,
		kBlood,
		kShadow,
		kNecrotic,
		kArcane,
		kAstral,
		kOccult,
		kTime,
		kWind,
		kStone,
		kWater,
		kGravity,
		kFamilies
	};
	struct Info
	{
		const char *  en, *fr;
		std::uint32_t shape;      // as Scars.hlsli: 5 and more are zones
		bool          worldly;    // leaves scars for life (fire, frost...); the others fade, unless the player wants it
	};
	inline constexpr std::uint32_t kFirstZone = 5, kBite = 21;
	inline constexpr Info          kInfo[kFamilies]{
        { "fire", "feu", 5, true },
        { "cold fire", "feu froid", 6, false },
        { "lava", "lave", 7, true },
        { "sun, holy", "soleil, sacré", 8, false },
        { "steam", "vapeur", 9, true },
        { "frost", "givre", 10, true },
        { "lightning", "foudre", 11, true },
        { "poison", "poison", 12, true },
        { "acid", "acide", 13, true },
        { "blood magic", "magie du sang", 14, false },
        { "shadow", "ombre", 15, false },
        { "necrotic", "nécrotique", 16, false },
        { "arcane", "arcane", 17, false },
        { "astral", "astral", 18, false },
        { "tentacles", "tentacules", 19, false },
        { "time", "temps", 20, false },
        { "wind", "vent", Rules::kRakes, true },
        { "stone", "pierre", Rules::kCrush, true },
        { "water", "eau", Rules::kCrush, true },
        { "gravity", "gravité", Rules::kCrush, false },
	};
	inline bool IsZone(std::uint32_t a_shape) { return a_shape >= kFirstZone && a_shape < kBite; }

	// ---- which family
	inline std::string Lower(std::string_view a_s)
	{
		std::string s(a_s);
		for (auto& c : s)
			c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		return s;
	}
	// a word at the start of a word ("ice" in "Icebolt", not in "voice")
	inline bool Says(std::string_view a_name, std::string_view a_word)
	{
		for (auto at = a_name.find(a_word); at != std::string_view::npos; at = a_name.find(a_word, at + 1))
			if (at == 0 || !std::isalnum(static_cast<unsigned char>(a_name[at - 1])))
				return true;
		return false;
	}

	inline int Of(int a_resist, std::string_view a_name, std::string_view a_keywords, std::string_view a_plugin)
	{
		const std::string name = Lower(a_name), words = Lower(a_keywords), plugin = Lower(a_plugin);
		for (auto w : { "weakness", "resist", "fear", "fatigue", "stamina", "magicka", "silence", "paralys", "bleed", "soul trap", "soultrap", "deathblow" })
			if (Says(name, w))
				return kNone;  // nothing done to the skin; a bleeding is the weapon's own wound
		struct Word
		{
			std::string_view w;
			int              f;
		};
		// the name says it best: lava and steam are also "fire" for the game
		static constexpr Word kNamed[]{ { "cold fire", kColdfire }, { "coldfire", kColdfire }, { "cold flame", kColdfire }, { "cold scorch", kColdfire }, { "cold burn", kColdfire }, { "cold devast", kColdfire },
			{ "coldharbour", kColdfire }, { "flames of coldharbour", kColdfire }, { "lava", kLava }, { "magma", kLava }, { "molten", kLava }, { "volcan", kLava }, { "steam", kScald }, { "boiling", kScald },
			{ "scald", kScald }, { "geyser", kScald }, { "acid", kAcid }, { "corros", kAcid }, { "caustic", kAcid }, { "bile", kAcid }, { "blood", kBlood }, { "hemal", kBlood }, { "hemo", kBlood }, { "sanguin", kBlood },
			{ "exsanguin", kBlood }, { "crimson", kBlood }, { "necro", kNecrotic }, { "death", kNecrotic }, { "decay", kNecrotic }, { "wither", kNecrotic }, { "desecrat", kNecrotic }, { "undeath", kNecrotic },
			{ "reaper", kNecrotic }, { "eldritch", kOccult }, { "tentacle", kOccult }, { "seeker", kOccult }, { "tendril", kOccult }, { "shadow", kShadow }, { "abyss", kShadow }, { "umbral", kShadow }, { "void", kShadow },
			{ "darkness", kShadow }, { "dark ", kShadow }, { "entropic", kShadow }, { "nocturn", kShadow }, { "chrono", kTime }, { "time ", kTime }, { "temporal", kTime }, { "gravit", kGravity }, { "collapsar", kGravity },
			{ "singularity", kGravity }, { "event horizon", kGravity }, { "astral", kAstral }, { "lunar", kAstral }, { "moon", kAstral }, { "stellar", kAstral }, { "constell", kAstral }, { "nebula", kAstral },
			{ "cosmic", kAstral }, { "stardust", kAstral }, { "plague", kVenom }, { "poison", kVenom }, { "venom", kVenom }, { "toxi", kVenom }, { "noxious", kVenom }, { "blight", kVenom }, { "pestil", kVenom },
			{ "swarm", kVenom }, { "locust", kVenom }, { "cloudkill", kVenom }, { "meteor", kFire } };
		const bool flesh = words.find("magicdamagefire") != std::string::npos || a_resist == 41;
		const bool elemental = a_resist >= 41 && a_resist <= 43;
		for (auto& [w, f] : kNamed)
			if (Says(name, w) && !(elemental && w == "seeker") && !(flesh && f == kNecrotic && Says(name, "fire")))
				return f;
		// the mods' own labels, then the game's
		static constexpr Word kKeys[]{ { "magicdamageearth", kStone }, { "destructionstone", kStone }, { "magicdamagekinetic", kStone }, { "magicdamagewater", kWater }, { "destructionwater", kWater },
			{ "magicdamagewind", kWind }, { "destructionwind", kWind }, { "magicvampiredrain", kBlood }, { "vampiredrain", kBlood }, { "bloodmoon", kBlood }, { "magicdamagenecro", kNecrotic }, { "necrom", kOccult }, { "desecration", kNecrotic },
			{ "magicdamagedisease", kVenom }, { "magicdamageshadow", kShadow }, { "dark_keyword", kShadow }, { "abyss", kShadow }, { "magicdamagesun", kSun }, { "magicdamageholy", kSun }, { "balefire", kSun },
			{ "light_keyword_damage", kSun }, { "lightspell", kSun }, { "magicdamageastral", kAstral }, { "stellaris", kAstral }, { "lunaris", kAstral }, { "spaceeffect", kAstral }, { "arcanedestruction", kArcane },
			{ "magicdamagepoison", kVenom }, { "restorationpoison", kVenom }, { "ispoisonspell", kVenom }, { "magictrappoison", kVenom } };
		for (auto& [w, f] : kKeys)
			if (words.find(w) != std::string::npos)
				return f;
		if (a_resist == 41 || words.find("magicdamagefire") != std::string::npos)
			return kFire;
		if (a_resist == 42 || words.find("magicdamageshock") != std::string::npos)
			return kShock;
		if (a_resist == 43 || words.find("magicdamagefrost") != std::string::npos)
			return kFrost;
		if (a_resist == 40 || words.find("magicalch") != std::string::npos)
			return kNone;  // drunk, or carried by a blade: it works inside
		static constexpr Word kPlain[]{ { "sunlight", kSun }, { "sun", kSun }, { "holy", kSun }, { "radian", kSun }, { "sacred", kSun }, { "hallowed", kSun }, { "stendarr", kSun }, { "searing light", kSun }, { "burning light", kSun },
			{ "purif", kSun }, { "fire", kFire }, { "flam", kFire }, { "burn", kFire }, { "inferno", kFire }, { "incinerat", kFire }, { "scorch", kFire }, { "plasma", kFire }, { "thunder", kShock }, { "lightning", kShock },
			{ "spark", kShock }, { "shock damage", kShock }, { "electr", kShock }, { "ice", kFrost }, { "frost", kFrost }, { "icy", kFrost }, { "blizzard", kFrost }, { "wind", kWind }, { "cyclone", kWind }, { "gale", kWind },
			{ "tempest", kWind }, { "tornado", kWind }, { "air ", kWind }, { "boulder", kStone }, { "stone", kStone }, { "rock", kStone }, { "earth", kStone }, { "quake", kStone }, { "shockwave", kStone }, { "torrent", kWater },
			{ "whirlpool", kWater }, { "tidal", kWater }, { "water", kWater }, { "absorb health", kBlood }, { "drain health", kBlood }, { "drain vitality", kBlood }, { "life drain", kBlood }, { "drain life", kBlood },
			{ "arcane", kArcane }, { "magic damage", kArcane }, { "disintegrat", kArcane }, { "rune", kArcane }, { "mystic", kArcane }, { "soul", kShadow } };
		for (auto& [w, f] : kPlain)
			if (Says(name, w))
				return f;
		if (plugin == "necromancersmagic.esl" || plugin == "necrotic.esp")
			return kNecrotic;
		// no word says what it is, but only the resistance to magic stops it: raw magic. Not what is done to the mind
		if (a_resist == 44 && !name.empty()) {
			for (auto w : { "curse", "psych", "mind", "insult", "malpractice", "lesson", "wisdom", "torment", "pain", "betrayal", "tears", "gaze", "dragonrend", "attrition", "knockback", "abduct", "kneel", "sting" })
				if (Says(name, w))
					return kNone;
			return kArcane;
		}
		return kNone;
	}

	// what a beast's own touch adds to its blow, by the name of its race (lower case): a flame atronach burns, a spider's bite festers
	inline int TouchOf(std::string_view a_race)
	{
		const auto is = [&](std::initializer_list<std::string_view> a_words) { return std::ranges::any_of(a_words, [&](auto w) { return a_race.find(w) != a_race.npos; }); };
		if (is({ "dwarven", "dwemer" }))
			return kNone;
		if (is({ "acid" }))
			return kAcid;
		if (is({ "spider", "snake", "scorpion", "chaurus", "centipede", "arachas", "shalk", "_venom_", "poison", "plague", "parasite", "hopper" }))
			return kVenom;
		if (is({ "troll", "giant", "wolf", "bear" }))  // a frost troll is only white
			return kNone;
		if (is({ "coldflame" }))
			return kColdfire;
		if (is({ "molten", "lava", "magma" }))
			return kLava;
		if (is({ "flame", "fire", "archonflame", "burnt" }))
			return kFire;
		if (is({ "frost", "icewraith", "icegolem" }))
			return kFrost;
		if (is({ "storm", "shock", "volt", "tesla", "elementaltriad" }))
			return kShock;
		if (is({ "shadow", "umbra", "void", "shade" }))
			return kShadow;
		if (is({ "necro" }))
			return kNecrotic;
		if (is({ "blood" }))
			return kBlood;
		if (is({ "arcane", "magicanomaly" }))
			return kArcane;
		if (is({ "sunatronach" }))
			return kSun;
		return kNone;
	}

	// ---- how large, how deep
	enum Reach : std::uint32_t  // as Scars.hlsli
	{
		kPlace,  // around one place
		kSide,   // all the side it came from
		kEnds,   // hands, forearms, feet first (a great cold)
		kAll     // everywhere (a cloud, the blood itself)
	};
	struct Cast
	{
		int   family = kFire;
		float hurt = 0.1f;    // the share of the full health it takes
		float left = 1.0f;    // the share of health left
		float area = 0.0f;    // its radius in the game's units (an effect's area, an explosion's radius)
		bool  breath = false; // a cone, a stream of flames, a dragon's
		bool  dragon = false;
	};
	struct Mark
	{
		bool          make = false;
		std::uint32_t level = Rules::kLight, shape = 0, reach = kPlace;
		float         radius = 4, peak = 0.8f, score = 0;
		Rules::Size   size{};  // for the shapes that are not zones (wind, stone, water, gravity)
	};

	inline Mark Decide(const Cast& c, float a_roll, float a_often, bool a_large)
	{
		Mark m;
		if (c.family < 0 || c.family >= kFamilies || a_often <= 0)
			return m;
		const float low = c.left < 0.35f ? (0.35f - (std::max)(c.left, 0.0f)) * 1.2f : 0.0f;
		const float hurt = std::clamp(c.hurt, 0.0f, 1.0f);
		m.score = 2.2f * hurt + low + (c.dragon ? 0.15f : 0.0f);
		const float chance = m.score < 0.10f ? 0.70f : m.score < 0.28f ? 0.95f : 1.0f;
		m.make = a_roll < chance * a_often;
		m.level = m.score < 0.28f ? Rules::kLight : m.score < 0.80f ? Rules::kSerious : Rules::kLasting;
		if (!kInfo[c.family].worldly || c.family == kWater)
			m.level = (std::min)(m.level, static_cast<std::uint32_t>(c.family == kWater ? Rules::kLight : Rules::kSerious));
		m.shape = kInfo[c.family].shape;
		const bool large = a_large && (c.area >= 150.0f || c.breath);
		const bool huge = large && (c.area >= 600.0f || c.dragon);
		if (!IsZone(m.shape)) {
			const float s = 0.7f + 0.6f * std::clamp(m.score / 0.8f, 0.0f, 1.0f);
			m.size = c.family == kWind ? Rules::Size{ (large ? 7.5f : 5.0f) * s, 0.075f, 5.0f, Rules::kRakes } :
			         c.family == kWater ? Rules::Size{ 0.6f, 0.002f, (large ? 8.0f : 4.0f) * s, Rules::kCrush } :
			                              Rules::Size{ 2.2f * s, 0.24f, (large ? 9.5f : 5.5f) * s, Rules::kCrush };
			return m;
		}
		m.radius = huge ? 46.0f : large ? 23.0f : c.area >= 50.0f ? 9.0f : 4.2f + 4.0f * std::clamp(m.score, 0.0f, 1.0f);
		if (large)
			m.reach = c.family == kFrost ? kEnds : c.family == kVenom || c.family == kBlood ? kAll : kSide;
		// what is drawn from its own centre does not cover a whole side
		if (c.family == kArcane || c.family == kOccult || c.family == kAcid || c.family == kShadow || c.family == kTime) {
			m.reach = kPlace;
			m.radius = (std::min)(m.radius, c.family == kOccult ? 9.0f : 12.0f);
		}
		m.peak = std::clamp(0.76f + 0.50f * m.score, 0.76f, 1.2f);
		return m;
	}
}
