// Procedural Combat Scars - the in-game menu (SKSE Menu Framework, optional: without it, the keys and the INI do the same)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The menu draws on the render thread: it only reads copies (Scars::List) and hands every action to the main thread.
#include "Menu.h"

#include "Care.h"
#include "Dirt.h"
#include "FormsRules.h"
#include "Healer.h"
#include "MalusApply.h"
#include "Render.h"
#include "Remarks.h"
#include "Rules.h"
#include "Scars.h"
#include "Settings.h"

#define _SILENCE_CXX17_CODECVT_HEADER_DEPRECATION_WARNING
#include <filesystem>
#pragma warning(push, 0)
#include "SKSEMenuFramework/SKSEMenuFramework.h"
#pragma warning(pop)
#include "Fit.h"

namespace PCS::Menu
{
	namespace
	{
		namespace UI = Fit;  // ImGui, its items made to fit the window

		const char* T(const char* a_en, const char* a_fr) { return Scars::French() ? a_fr : a_en; }

		template <class F>
		void Do(F&& f)
		{
			SKSE::GetTaskInterface()->AddTask(std::forward<F>(f));
		}

		const char* AgeName(float a_age)
		{
			switch (std::clamp(static_cast<int>(a_age + 0.5f), 0, 3)) {
			case 0: return T("fresh", "fraîche");
			case 1: return T("scab", "croûte");
			case 2: return T("pink", "rose");
			default: return T("healed", "guérie");
			}
		}

		std::string Story(const Scars::View& v);  // 0.9.41, below

		void __stdcall RenderScars()
		{
			Settings::KeepChanges();

			UI::SeparatorText(T("Make a test scar (bare skin)", "Poser une cicatrice d'essai (peau nue)"));
			const UI::Grid places(Scars::kPlaces, 2, 290.0f, [](int i) { return Scars::PlaceName(i); });
			for (int i = 0; i < Scars::kPlaces; ++i) {
				UI::PushID(i);
				if (places.Button(i, Scars::PlaceName(i)))
					Do([i]() { Scars::Make(i); });
				UI::PopID();
			}

			UI::SeparatorText(T("Take a test blow (strong, from the front)", "Recevoir un coup d'essai (fort, de face)"));
			static int where = Rules::kAnywhere;
			for (int i = 0; i < Rules::kParts; ++i) {
				if (i)
					UI::SameLine();
				if (UI::RadioButton(T(Rules::kPartNames[i].en, Rules::kPartNames[i].fr), where == i))
					where = i;
			}
			static bool  aimed = false;
			static float angle = 45.0f;
			UI::Checkbox(T("choose its angle", "choisir son angle"), &aimed);
			if (aimed)
				UI::SliderFloat(T("Angle (0 level, 90 upright)", "Angle (0 couché, 90 debout)"), &angle, -90.0f, 90.0f, "%.0f");
			const UI::Grid blows(Rules::kWeapons, 4, 140.0f, [](int i) { return T(Rules::kNames[i].en, Rules::kNames[i].fr); });
			for (int i = 0; i < Rules::kWeapons; ++i) {
				UI::PushID(100 + i);
				if (blows.Button(i, T(Rules::kNames[i].en, Rules::kNames[i].fr)))
					Do([i, part = where, a = aimed ? angle : 1000.0f]() { Scars::TestBlow(i, part, a); });
				UI::PopID();
			}

			UI::SeparatorText(T("Take a test spell (strong, from the front)", "Recevoir un sort d'essai (fort, de face)"));
			static bool large = false, onHead = false;
			UI::Checkbox(T("on the head (spells and gore)", "sur la tête (sorts et gore)"), &onHead);
			UI::Checkbox(T("large (a whole side, a cloud)", "grande zone (tout un côté, un nuage)"), &large);
			const UI::Grid spells(Magic::kFamilies, 4, 140.0f, [](int i) { return T(Magic::kInfo[i].en, Magic::kInfo[i].fr); });
			for (int i = 0; i < Magic::kFamilies; ++i) {
				UI::PushID(200 + i);
				if (spells.Button(i, T(Magic::kInfo[i].en, Magic::kInfo[i].fr)))
					Do([i, big = large, head = onHead]() { Scars::TestSpell(i, big, head); });
				UI::PopID();
			}

			UI::SeparatorText(T("Gore", "Gore"));
			const char* gore[]{ T("torn skin", "peau arrachée"), T("to the bone", "jusqu'à l'os"), T("split face", "visage fendu"), T("split ear", "oreille fendue"), T("flesh torn out", "chair arrachée"),
				T("flap of skin", "lambeau de peau"), T("muscle bare", "muscle à nu"), T("skin torn off (belly)", "écorché (ventre)"), T("face torn", "visage arraché") };
			const UI::Grid gores(9, 4, 140.0f, [&](int i) { return gore[i]; });
			for (int i = 0; i < 9; ++i) {
				UI::PushID(300 + i);
				if (gores.Button(i, gore[i]))
					Do([i, head = onHead]() { Scars::TestGore(i, head); });
				UI::PopID();
			}

			UI::SeparatorText(T("More wounds (0.9.8)", "Nouvelles plaies (0.9.8)"));
			const UI::Grid mores(static_cast<int>(Rules::kOldScars - Rules::kMoreFirst), 4, 175.0f, [](int i) { return T(Rules::kMoreNames[i].en, Rules::kMoreNames[i].fr); });
			for (std::uint32_t k = Rules::kMoreFirst; k < Rules::kOldScars; ++k) {  // old scars are not a blow
				UI::PushID(static_cast<int>(600 + k));
				if (mores.Button(static_cast<int>(k - Rules::kMoreFirst), T(Rules::kMoreNames[k - Rules::kMoreFirst].en, Rules::kMoreNames[k - Rules::kMoreFirst].fr)))
					Do([k]() { Scars::TestMore(k); });
				UI::PopID();
			}

			UI::SeparatorText(T("The 120 shapes of Plaies120 (0.9.9)", "Les 120 modèles de Plaies120 (0.9.9)"));
			static int form = 0;
			UI::SliderInt(T("Shape", "Modèle"), &form, 0, static_cast<int>(Forms::kModels) - 1);
			UI::SameLine();
			UI::TextDisabled("%s %s", Forms::kAll[form].key, Forms::kAll[form].name);
			if (UI::Button(T("Try this one", "Essayer celui-ci"), UI::ImVec2{ 175.0f, 0.0f }))
				Do([f = form]() { Scars::TestMore(Forms::kFirst + static_cast<std::uint32_t>(f)); });

			UI::SeparatorText(T("Face", "Visage"));
			const UI::Grid faces(Rules::kFaceWounds, 4, 175.0f, [](int i) { return T(Rules::kFace[i].name.en, Rules::kFace[i].name.fr); });
			for (int i = 0; i < Rules::kFaceWounds; ++i) {
				UI::PushID(400 + i);
				if (faces.Button(i, T(Rules::kFace[i].name.en, Rules::kFace[i].name.fr)))
					Do([i]() { Scars::TestFace(i); });
				UI::PopID();
			}

			const auto list = Scars::List();
			UI::SeparatorText(std::format("{} ({} / {})", T("The scars", "Les cicatrices"), list.size(), Settings::Get().most).c_str());
			if (list.empty()) {
				UI::TextDisabled("%s", T("None yet", "Aucune pour l'instant"));
				return;
			}
			static float all = 0.0f;
			if (UI::SliderFloat(T("Age of all", "Âge de toutes"), &all, 0.0f, 3.0f, AgeName(all)))
				Do([a = all]() { Scars::SetAge(0, a); });
			if (UI::Button(T("Remove all", "Tout effacer")))
				Do([]() { Scars::Remove(0); });
			UI::Separator();
			const char* levels[]{ T("light", "légère"), T("serious", "sérieuse"), T("deep", "profonde") };
			for (auto& v : list) {
				UI::PushID(static_cast<int>(v.id) + 1000);
				const std::string what = v.family >= 0 && v.family < Magic::kFamilies ? std::format("{} {}", T("Spell:", "Sort :"), T(Magic::kInfo[v.family].en, Magic::kInfo[v.family].fr)) :
				                         v.weapon >= 0 && v.weapon < Rules::kWeapons ? std::format("{} {}", T("Blow:", "Coup :"), T(Rules::kNames[v.weapon].en, Rules::kNames[v.weapon].fr)) :
				                                                                     std::string(Scars::PlaceName(v.place));
				const char* worse = v.shape == Rules::kTorn ? T(", torn", ", peau arrachée") : v.shape == Rules::kBone ? T(", to the bone", ", jusqu'à l'os") :
				                    v.shape == Rules::kGouge ? T(", flesh torn out", ", chair arrachée") : v.shape == Rules::kFlap ? T(", flap of skin", ", lambeau de peau") :
				                    v.shape == Rules::kMuscle ? T(", muscle bare", ", muscle à nu") : v.shape == Rules::kFlayed ? T(", skin torn off", ", écorché") :
				                    v.shape == Rules::kFaceTorn ? T(", face torn", ", visage arraché") :
				                    v.shape == Rules::kEar ? T(", split ear", ", oreille fendue") : v.shape == Rules::kSplit ? (v.head ? T(", split", ", fendu") : v.age < 1.5f ? T(", open wound", ", plaie ouverte") : "") : "";
				const std::string more = Rules::IsMore(v.shape) ? std::string(", ") + T(Rules::kMoreNames[v.shape - Rules::kMoreFirst].en, Rules::kMoreNames[v.shape - Rules::kMoreFirst].fr) :
				                         Forms::Is(v.shape)   ? std::string(", ") + Forms::Name(v.shape) : std::string();
				UI::Text("%s%s%s", what.c_str(), worse, more.c_str());
				UI::SameLine();
				UI::TextDisabled("(%s%s, %s%s)", v.head ? T("head, ", "tête, ") : "", levels[(std::min)(v.level, 2u)], v.stays ? T("stays", "reste") : T("will fade", "s'effacera"),
					v.skins ? "" : T(", covered now", ", couverte en ce moment"));
				// 0.9.41: its story, when it is known (made by 0.9.41 or later)
				if (const auto story = Story(v); !story.empty())
					UI::TextDisabled("%s", story.c_str());
				float age = v.age;
				if (UI::SliderFloat("##age", &age, 0.0f, 3.0f, AgeName(age)))
					Do([id = v.id, age]() { Scars::SetAge(id, age); });
				if (UI::RadioButton(T("by the wound", "selon la blessure"), v.fate == Rules::kByRule))
					Do([id = v.id]() { Scars::SetFate(id, Rules::kByRule); });
				UI::SameLine();
				if (UI::RadioButton(T("keep for life", "garder à vie"), v.fate == Rules::kKeep))
					Do([id = v.id]() { Scars::SetFate(id, Rules::kKeep); });
				UI::SameLine();
				if (UI::RadioButton(T("let it fade", "laisser s'effacer"), v.fate == Rules::kLetGo))
					Do([id = v.id]() { Scars::SetFate(id, Rules::kLetGo); });
				UI::SameLine();
				if (UI::Button(T("Remove", "Effacer")))
					Do([id = v.id]() { Scars::Remove(id); });
				UI::Separator();
				UI::PopID();
			}
		}

		// 0.9.41: a mark's story in a line: "Bandit Chief, Steel Sword, Fort Neugrad, 12 Last Seed"
		std::string Story(const Scars::View& v)
		{
			std::string out;
			for (auto* part : { &v.by, &v.with, &v.where, &v.when })
				if (!part->empty())
					out += (out.empty() ? "" : ", ") + *part;
			if (v.bane)
				out += (out.empty() ? "" : " - ") + std::string(T("its bane: heals as a human's", "sa faiblesse : guérit comme chez un humain"));
			return out;
		}
		// 0.9.41: what came of a blow, told plainly (Scars.cpp says it for the log)
		std::string Plain(const Scars::Blow& b)
		{
			const auto& w = b.why;
			const auto  has = [&](const char* a) { return w.find(a) != std::string::npos; };
			const auto  quoted = [&]() {
				const auto a = w.find('\''), z = a == std::string::npos ? a : w.find('\'', a + 1);
				return z == std::string::npos ? std::string() : w.substr(a + 1, z - a - 1);
			};
			const char* levels[]{ T("light", "légère"), T("serious", "sérieuse"), T("deep", "profonde") };
			if (w.empty())
				return T("nothing said (not a body that takes scars?)", "rien de dit (pas un corps qui prend des cicatrices ?)");
			if (b.made && has("opened again"))
				return T("a scab opened again", "une croûte s'est rouverte");
			if (b.made && has("gets worse"))
				return w.starts_with("bruise") ? T("a bruise got worse", "un bleu s'est aggravé") : T("a wound got worse", "une plaie s'est aggravée");
			if (b.made)
				return std::format("{} {}{}{}", T("a mark:", "une marque :"), levels[(std::min)(b.level, 2u)], b.part > 0 ? ", " : "", b.part > 0 ? T(Rules::kPartNames[b.part].en, Rules::kPartNames[b.part].fr) : "");
			if (has("by luck"))
				return T("no mark, by luck (a weak blow leaves one less often)", "pas de marque, par chance (un coup faible en laisse moins souvent)");
			if (has("only bosses"))  // 0.9.47
				return T("only bosses and much stronger enemies wound you (page Who and where)", "seuls les boss et les ennemis bien plus forts te blessent (page Qui et où)");
			if (has("off in the settings") || has("are off"))
				return T("that kind of wound is off in the settings", "ce type de plaie est coupé dans les réglages");
			if (has("too soon"))
				return T("too soon after the last mark", "trop tôt après la dernière marque");
			if (has("too small"))
				return T("the skin there is too small", "la peau est trop petite à cet endroit");
			if (has("no room"))
				return T("no room left: the marks already there matter more", "plus de place : les marques déjà là comptent plus");
			if (has("stopped by"))
				return std::format("{} '{}'", T("stopped by what you wear:", "arrêté par ce que tu portes :"), quoted());
			if (has("helmet"))
				return T("a helmet covers the only skin shown", "un casque couvre la seule peau visible");
			if (has("armour covers") || has("armour took"))
				return T("the armour covers that side", "l'armure couvre ce côté");
			if (has("no bare skin") || has("no bare head") || has("no skin on that side") || has("not on the skin"))
				return T("no bare skin where it struck", "pas de peau nue là où le coup a porté");
			if (has("ear"))
				return T("that ear is split already", "cette oreille est déjà fendue");
			if (has("face"))
				return T("that wound of the face is there already", "cette plaie du visage est déjà là");
			return w;
		}
		void __stdcall RenderBlows()
		{
			Settings::KeepChanges();
			const auto list = Scars::Blows();
			UI::TextDisabled("%s", T("The last blows and spells on you, the newest first, and what came of each", "Les derniers coups et sorts reçus, le plus récent en haut, et ce qu'ils ont laissé"));
			if (list.empty()) {
				UI::TextDisabled("%s", T("None since the game was loaded", "Aucun depuis le chargement de la partie"));
				return;
			}
			for (auto& b : list) {
				UI::Separator();
				UI::Text("%s  %s%s%s", b.at.c_str(), b.by.empty() ? T("someone", "quelqu'un") : b.by.c_str(), b.with.empty() ? "" : ", ", b.with.c_str());
				UI::SameLine();
				UI::TextDisabled("(%s %.0f%%)", T("took", "a pris"), b.hurt * 100.0f);
				UI::Text("  -> %s", Plain(b).c_str());
			}
		}

		const char* Why(Rules::No a_no)
		{
			switch (a_no) {
			case Rules::No::kBruise: return T("a bruise", "un simple bleu");
			case Rules::No::kClosed: return T("closed already", "déjà refermée");
			case Rules::No::kAlready: return T("bandaged", "déjà bandée");
			case Rules::No::kOpen: return T("still open", "encore ouverte");
			case Rules::No::kKept: return T("kept for life", "gardée à vie");
			case Rules::No::kToday: return T("later today", "plus tard dans la journée");
			default: return "";
			}
		}

		void __stdcall RenderCare()
		{
			Settings::KeepChanges();
			const auto have = Care::Carried();
			UI::SeparatorText(T("What you carry", "Ce que tu as sur toi"));
			int bandages = 0, balms = 0;
			for (auto& o : have) {
				UI::Text("%s: %d (%s)", o.name.c_str(), o.count, o.balm ? T("balm", "baume") : T("bandage", "bandage"));
				(o.balm ? balms : bandages) += o.count;
			}
			if (have.empty())
				UI::TextDisabled("%s", T("Nothing. Look for linen wraps, honey, troll fat, blue mountain flowers, wheat", "Rien. Cherche de la toile de lin, du miel, de la graisse de troll, des fleurs de montagne bleues, du blé"));
			UI::TextDisabled("%s", T("No need to come here: in your inventory, choose a linen wrap to bandage the worst wound, or eat a balm. Here you can choose which wound.", "Pas besoin de venir ici : dans ton inventaire, choisis une toile de lin pour bander la pire plaie, ou mange un baume. Ici, tu peux choisir quelle plaie."));
			if (UI::Button(T("Treat the worst one", "Soigner la pire"), UI::ImVec2{ 290.0f, 0.0f }))
				Do([]() { Care::Worst(); });
			UI::SameLine();
			if (UI::Button(T("To try: 2 bandages, 2 balms, scissors", "Essai : 2 bandages, 2 baumes, ciseaux"), UI::ImVec2{ 0.0f, 0.0f }))
				Do([]() { Care::GiveForTest(); });
			UI::TextDisabled("%s", T("A balm goes on a scab or a mark (not an open wound), once every half day of the game.", "Un baume se met sur une croûte ou une marque (pas sur une plaie ouverte), une fois par demi-journée de jeu."));
			// 0.9.41: a healer near
			if (const auto offer = Healer::Now(); offer.who) {
				UI::SeparatorText(std::format("{} ({} {})", offer.name, offer.gold, T("gold on you", "or sur toi")).c_str());
				if (!offer.wounds && !offer.scars)
					UI::TextDisabled("%s", T("Nothing for a healer to do now", "Rien à faire pour un soigneur en ce moment"));
				if (offer.wounds && UI::Button(std::format("{} {} : {} {}", T("Clean and bandage my wounds", "Nettoyer et bander mes plaies"), offer.wounds, offer.woundsPrice, T("gold", "or")).c_str(), UI::ImVec2{ 0.0f, 0.0f }))
					Do([]() { Healer::Tend(false); });
				if (offer.scars && UI::Button(std::format("{} {} : {} {}", T("Treat my scars", "Soigner mes cicatrices"), offer.scars, offer.scarsPrice, T("gold", "or")).c_str(), UI::ImVec2{ 0.0f, 0.0f }))
					Do([]() { Healer::Tend(true); });
			}

			const auto list = Scars::List();
			UI::SeparatorText(std::format("{} ({})", T("Your wounds", "Tes blessures"), list.size()).c_str());
			if (list.empty())
				UI::TextDisabled("%s", T("None", "Aucune"));
			if (const auto now = Dirt::Now(); now == Dirt::State::kFull)  // 0.9.52
				UI::TextDisabled("%s", T("A wound made you ill: no other infection until it is cured (how many at the same time: Settings, Infection)", "Une plaie t'a rendu malade : pas d'autre infection avant la guérison (combien en même temps : Réglages, Infection)"));
			else if (now == Dirt::State::kImmune)
				UI::TextDisabled("%s", T("You resist diseases fully: no wound can get infected", "Tu résistes totalement aux maladies : aucune plaie ne peut s'infecter"));
			const char* levels[]{ T("light", "légère"), T("serious", "sérieuse"), T("deep", "profonde") };
			for (auto& v : list) {
				UI::PushID(static_cast<int>(v.id) + 5000);
				const char* by = v.family >= 0 && v.family < Magic::kFamilies ? T(Magic::kInfo[v.family].en, Magic::kInfo[v.family].fr) : v.weapon >= 0 && v.weapon < Rules::kWeapons ? T(Rules::kNames[v.weapon].en, Rules::kNames[v.weapon].fr) : "-";
				const auto& at = Rules::kPartNames[std::clamp(v.part, 0, Rules::kParts - 1)];
				UI::Text("%s, %s: %s, %s", T(at.en, at.fr), by, levels[(std::min)(v.level, 2u)], AgeName(v.age));
				if (v.care > 0.0f) {
					UI::SameLine();
					UI::TextDisabled("(%s %.0f%%)", T("faded", "atténuée à"), v.care * 100.0f);
				}
				if (v.infection > 0.0f) {
					UI::SameLine();
					UI::TextDisabled("(%s %.1f%%)", T("infection, a day:", "infection, par jour :"), v.infection * 100.0f);
				}
				if (v.bandaged && v.age < 1.95f) {  // 0.9.41: a bandage gets dirty, a step a day
					const char* dirt[]{ T("bandage clean", "bandage propre"), T("bandage a day old", "bandage d'un jour"), T("bandage dirty", "bandage sale"), T("bandage foul: change it", "bandage souillé : à changer") };
					UI::SameLine();
					UI::TextDisabled("(%s)", dirt[std::clamp(static_cast<int>(v.soiled), 0, 3)]);
				}
				if (v.unwrap) {  // 0.9.34
					if (UI::Button(T("Take the bandage off", "Retirer le bandage"), UI::ImVec2{ 175.0f, 0.0f }))
						Do([id = v.id]() { Care::Unwrap(id); });
					if (v.soiled >= Rules::kFoul && bandages) {  // 0.9.41: a clean one in its place
						UI::SameLine();
						if (UI::Button(T("Change the bandage", "Changer le bandage"), UI::ImVec2{ 175.0f, 0.0f }))
							Do([id = v.id]() { Care::Treat(id, false); });
					}
				} else if (v.bandage != Rules::No::kFine)
					UI::TextDisabled("%s: %s", T("Bandage", "Bandage"), Why(v.bandage));
				else if (!bandages)
					UI::TextDisabled("%s", T("Bandage: you have none", "Bandage : tu n'en as pas"));
				else if (UI::Button(T("Bandage", "Bander"), UI::ImVec2{ 175.0f, 0.0f }))
					Do([id = v.id]() { Care::Treat(id, false); });
				UI::SameLine();
				if (v.balm != Rules::No::kFine)
					UI::TextDisabled("%s: %s", T("Balm", "Baume"), Why(v.balm));
				else if (!balms)
					UI::TextDisabled("%s", T("Balm: you have none", "Baume : tu n'en as pas"));
				else if (UI::Button(T("Put a balm on", "Mettre un baume"), UI::ImVec2{ 175.0f, 0.0f }))
					Do([id = v.id]() { Care::Treat(id, true); });
				UI::Separator();
				UI::PopID();
			}
			// 0.9.41: the followers near: their wounds, treated with what you carry
			for (const auto& t : Scars::Followers()) {
				UI::SeparatorText(std::format("{} ({})", t.name, t.wounds.size()).c_str());
				for (auto& v : t.wounds) {
					if (v.age >= 2.0f && v.balm != Rules::No::kFine)
						continue;  // a healed scar with nothing to do
					UI::PushID(static_cast<int>(t.id ^ (v.id * 2654435761u)));
					const auto& at = Rules::kPartNames[std::clamp(v.part, 0, Rules::kParts - 1)];
					UI::Text("%s: %s, %s%s", T(at.en, at.fr), levels[(std::min)(v.level, 2u)], AgeName(v.age), v.bandaged ? T(", bandaged", ", bandée") : "");
					if (v.bandage == Rules::No::kFine && bandages && UI::Button(T("Bandage", "Bander"), UI::ImVec2{ 175.0f, 0.0f }))
						Do([who = t.id, id = v.id]() { Care::TreatFollower(who, id, false); });
					if (v.bandage == Rules::No::kFine && bandages && v.balm == Rules::No::kFine && balms)
						UI::SameLine();
					if (v.balm == Rules::No::kFine && balms && UI::Button(T("Put a balm on", "Mettre un baume"), UI::ImVec2{ 175.0f, 0.0f }))
						Do([who = t.id, id = v.id]() { Care::TreatFollower(who, id, true); });
					UI::PopID();
				}
			}
		}

		// 0.9.11: who may be marked, where, how badly, how much gore
		void SaveRow()  // 0.9.46: changes are kept by themselves (Settings::AutoSave); the button writes everything at once
		{
			auto& s = Settings::Get();
			if (UI::Button(T("Save my settings", "Enregistrer mes réglages")))
				s.Save();
			UI::SameLine();
			const int told = Settings::Told();
			UI::TextDisabled("%s", told == 2 ? T("Could not write the INI: is it read-only?", "Impossible d'écrire l'INI : est-il en lecture seule ?") :
								   told == 1 ? T("Saved", "Enregistré") :
											   T("Changes are saved by themselves", "Les changements s'enregistrent tout seuls"));
		}

		void __stdcall RenderWho()
		{
			Settings::KeepChanges();
			auto&       s = Settings::Get();
			const char* names[]{ T("Me", "Moi"), T("My followers", "Mes suivants"), T("Other people", "Autres PNJ"), T("Animals and monsters", "Animaux et monstres") };
			const char* parts[]{ T("Head and face", "Tête et visage"), T("Arms", "Bras"), T("Hands", "Mains"), T("Torso", "Torse"), T("Back", "Dos"), T("Legs", "Jambes"), T("Feet", "Pieds") };
			const char* much[]{ T("No gore", "Pas de gore"), T("Moderate gore", "Gore modéré"), T("Strong gore", "Gore fort"), T("Extreme gore", "Gore extrême") };
			const char* worst[]{ T("Light at most", "Légères au plus"), T("Serious at most", "Sérieuses au plus"), T("Up to lasting scars", "Jusqu'aux cicatrices à vie") };
			UI::TextDisabled("%s", T("Untick what you do not want to see. The test buttons of the Scars page always work.", "Décoche ce que tu ne veux pas voir. Les boutons d'essai de la page Cicatrices marchent toujours."));
			UI::Checkbox(T("Veterans: some bandits, guards, soldiers, Forsworn already bear old scars", "Vétérans : certains bandits, gardes, soldats, Parjures portent déjà de vieilles cicatrices"), &s.veterans);  // 0.9.41
			if (s.veterans)
				UI::SliderFloat(T("How many of them", "Combien d'entre eux"), &s.veteranShare, 0.0f, 1.0f, "%.2f");
			for (int g = 0; g < Settings::kGroups; ++g) {
				auto& x = s.groups[g];
				UI::PushID(9000 + g);
				UI::SeparatorText(names[g]);
				bool on = x.on != 0;
				if (UI::Checkbox(T("Wounds and scars", "Plaies et cicatrices"), &on))
					x.on = on;
				if (on) {
					if (g == 0) {  // 0.9.47
						UI::Checkbox(T("Only from bosses, dragons and much stronger enemies", "Seulement par les boss, les dragons et les ennemis bien plus forts"), &s.onlyStrong);
						if (s.onlyStrong)
							UI::SliderInt(T("Stronger: levels above mine", "Plus fort : niveaux au-dessus du mien"), &s.strongerBy, 1, 50);
					}
					if (g != 3) {  // a beast has no parts of a person
						for (int p = 0; p < 7; ++p) {
							bool b = (x.parts >> p) & 1;
							if (p % 4)
								UI::SameLine();
							if (UI::Checkbox(parts[p], &b))
								x.parts = b ? (x.parts | (1 << p)) : (x.parts & ~(1 << p));
						}
					}
					for (int i = 0; i < 4; ++i) {
						if (i)
							UI::SameLine();
						if (UI::RadioButton(much[i], x.gore == i))
							x.gore = i;
					}
					if (g != 3 && x.gore > 0) {
						bool f = x.goreFace != 0;
						if (UI::Checkbox(T("Gore on the face too", "Gore au visage aussi"), &f))
							x.goreFace = f;
					}
					for (int i = 0; i < 3; ++i) {
						if (i)
							UI::SameLine();
						if (UI::RadioButton(worst[i], x.worst == i))
							x.worst = i;
					}
				}
				UI::PopID();
			}
			UI::Separator();
			SaveRow();
		}

		void __stdcall RenderMalus()
		{
			Settings::KeepChanges();
			const auto& s = Settings::Get();
			if (!s.malus) {
				UI::TextDisabled("%s", T("Off: tick it in Settings, Maluses", "Désactivés : coche-les dans Réglages, Malus"));
				return;
			}
			const auto r = Malus::Current();
			const auto list = Scars::List();
			UI::SeparatorText(T("What your wounds take from you now", "Ce que tes plaies t'enlèvent maintenant"));
			bool any = false;
			for (int i = 0; i < Malus::kStats; ++i) {
				if (r.part[i] < 0.005f)
					continue;
				any = true;
				UI::Text("%s: -%.0f%%", T(Malus::kStatNames[i].en, Malus::kStatNames[i].fr), r.part[i] * 100.0f);
				if (const auto it = std::ranges::find(list, r.worst[i], &Scars::View::id); it != list.end()) {
					const auto& at = Rules::kPartNames[std::clamp(it->part, 0, Rules::kParts - 1)];
					const char* by = it->family >= 0 && it->family < Magic::kFamilies ? T(Magic::kInfo[it->family].en, Magic::kInfo[it->family].fr) :
					                 it->weapon >= 0 && it->weapon < Rules::kWeapons ? T(Rules::kNames[it->weapon].en, Rules::kNames[it->weapon].fr) : "-";
					UI::SameLine();
					UI::TextDisabled("(%s %s, %s)", T("most of it:", "surtout :"), T(at.en, at.fr), by);
				}
			}
			if (!any)
				UI::TextDisabled("%s", T("Nothing: no open wound and no scab", "Rien : aucune plaie ouverte ni croûte"));
			UI::TextDisabled("%s", T("A bandage halves what a wound takes; it goes as the wound heals (nothing once pink). At most 40% each, x the strength.",
			                         "Un bandage divise par deux ce qu'une plaie enlève ; cela passe en guérissant (rien une fois rose). 40 % au plus chacun, x la force."));
		}

		void __stdcall RenderSettings()
		{
			Settings::KeepChanges();
			auto& s = Settings::Get();
			bool  again = false;
			UI::SeparatorText(T("Blows", "Coups"));
			UI::Checkbox(T("Blows leave scars", "Les coups laissent des cicatrices"), &s.hits);
			UI::Text("%s", T("Other people and beasts (followers: page Who and where)", "Autres PNJ et bêtes (suivants : page Qui et où)"));
			const char* who[]{ T("None", "Aucun"), T("Those I strike", "Ceux que je frappe"), T("Everyone near me (costs more)", "Tout le monde près de moi (coûte plus)") };
			for (int i = 0; i < 3; ++i)
				if (UI::RadioButton(who[i], s.others == i))
					s.others = i;
			if (UI::Button(T("Remove everyone else's", "Effacer celles des PNJ")))
				Do([]() { Scars::ForgetOthers(); });
			UI::SliderFloat(T("Chance", "Chance"), &s.often, 0.0f, 3.0f, "x %.2f");
			UI::SliderFloat(T("Seconds between two scars, at least", "Secondes entre deux cicatrices, au moins"), &s.gap, 0.0f, 10.0f, "%.1f");
			UI::SliderFloat(T("Second wound elsewhere (arms, back, head, legs)", "Deuxième plaie ailleurs (bras, dos, tête, jambes)"), &s.spread, 0.0f, 1.0f, "%.2f");
			UI::Checkbox(T("Armour protects (a hole lets the blow through)", "L'armure protège (un trou laisse passer le coup)"), &s.armour);
			UI::SliderInt(T("Scars on me at most", "Cicatrices sur moi, au plus"), &s.most, 16, 256);
			UI::TextDisabled("%s", T("The more there are, the longer it takes to paint the whole body again (when an armour changes it, for example).", "Plus il y en a, plus il faut de temps pour repeindre tout le corps (quand une armure le change, par exemple)."));
			UI::SeparatorText(T("Kinds of wounds", "Types de plaies"));
			UI::TextDisabled("%s", T("Unticked: no new wound of that kind (those you have stay; Remove takes them off)", "Décoché : plus de nouvelle plaie de ce type (celles que tu as restent ; Effacer les retire)"));
			UI::Checkbox(T("Cuts: swords, daggers, axes, arrows", "Coupures : épées, dagues, haches, flèches"), &s.cuts);
			UI::Checkbox(T("Blunt: bruises, swelling, burst skin", "Contondants : bleus, enflures, peau éclatée"), &s.blunt);
			UI::Checkbox(T("Beasts: claws, bites, horns", "Bêtes : griffures, morsures, cornes"), &s.beasts);
			UI::Checkbox(T("Gaping wounds (else a plain cut)", "Plaies béantes (sinon une coupure simple)"), &s.gaping);
			UI::Checkbox(T("Burns: fire, lava, steam, sun, acid", "Brûlures : feu, lave, vapeur, soleil, acide"), &s.burns);
			UI::Checkbox(T("Cold: frost, frostbite", "Froid : givre, engelures"), &s.cold);
			UI::Checkbox(T("Lightning", "Foudre"), &s.lightning);
			UI::Checkbox(T("Rot: poison, venom, plague, blood magic, necrotic", "Pourriture : poison, venin, peste, magie du sang, nécrotique"), &s.rot);
			UI::Checkbox(T("Strange magic: shadow, arcane, astral, tentacles, time, wind, stone, water, gravity", "Magie étrange : ombre, arcane, astral, tentacules, temps, vent, pierre, eau, gravité"), &s.strange);
			UI::SeparatorText(T("Maluses", "Malus"));
			UI::Checkbox(T("Fresh wounds slow the body (open wounds and scabs)", "Les plaies fraîches gênent le corps (plaies ouvertes et croûtes)"), &s.malus);
			UI::SliderFloat(T("Strength of the maluses", "Force des malus"), &s.malusStrength, 0.0f, 2.0f, "x %.2f");
			UI::Checkbox(T("No sprint with an open, serious leg wound (a bandage helps, a deep one must close)", "Pas de sprint avec une plaie sérieuse ouverte à la jambe (un bandage aide, une profonde doit se refermer)"), &s.noSprint);
			UI::Checkbox(T("Enemies' wounds weigh on them too: slower, weaker (never your followers)", "Les plaies des ennemis les gênent aussi : plus lents, plus faibles (jamais tes suivants)"), &s.foes);  // 0.9.45
			if (s.foes) {
				UI::SliderFloat(T("How much", "À quel point"), &s.foeStrength, 0.0f, 4.0f, "x %.2f");
				UI::SliderFloat(T("Chance a badly hurt enemy yields or runs", "Chance qu'un ennemi mal en point se rende ou s'enfuie"), &s.foeYield, 0.0f, 1.0f, "%.2f");
			}
			UI::TextDisabled("%s", T("Before removing the mod: untick, wait a second, then save", "Avant de retirer le mod : décoche, attends une seconde, puis sauvegarde"));
			UI::SeparatorText(T("Spells", "Sorts"));
			UI::Checkbox(T("Spells leave scars", "Les sorts laissent des cicatrices"), &s.magic);
			UI::Checkbox(T("Large ones too (fireball, breath, storm)", "Grandes zones aussi (boule de feu, souffle, tempête)"), &s.zones);
			UI::TextDisabled("%s", T("Gore, the face, the parts of the body: page Who and where", "Gore, visage, parties du corps : page Qui et où"));
			UI::SeparatorText(T("Permanent scars", "Cicatrices permanentes"));
			const char* when[]{ T("Never: all fade in time", "Jamais : toutes finissent par s'effacer"), T("By the wound: the deepest stay", "Selon la blessure : les plus profondes restent"),
				T("Always: every serious one stays", "Toujours : toutes les sérieuses restent") };
			for (int i = 0; i < 3; ++i)
				if (UI::RadioButton(when[i], s.permanent == i)) {
					s.permanent = i;
					again = true;
				}
			UI::SeparatorText(T("Healing", "Guérison"));
			if (UI::RadioButton(T("As in life: open some days, a scab for weeks, pink for months", "Comme en vrai : ouverte quelques jours, croûte des semaines, rose des mois"), s.realTime))
				Do([]() { Scars::SetRealTime(true); });
			if (UI::RadioButton(T("Shortened: healed in about ten days", "Raccourcie : guérie en une dizaine de jours"), !s.realTime))
				Do([]() { Scars::SetRealTime(false); });
			again = UI::SliderFloat(T("Healing speed", "Vitesse de guérison"), &s.healing, 0.0f, 20.0f, "x %.1f") || again;
			UI::Checkbox(T("No room left: small old scars melt into one patch", "Plus de place : les petites vieilles marques fondent en une seule zone"), &s.melt);
			if (UI::Button(T("Melt the old ones now", "Fondre les vieilles maintenant"), UI::ImVec2{ 290.0f, 0.0f }))
				Do([]() { Scars::MeltNow(); });
			UI::Checkbox(T("Vampires and werewolves heal faster and keep fewer scars", "Vampires et loups-garous guérissent plus vite et gardent moins de cicatrices"), &s.kin);
			if (s.kin) {
				const auto kin = Scars::PlayerKin();
				UI::TextDisabled("%s %s", T("You are now:", "Tu es maintenant :"), kin == (Kin::kVampire | Kin::kWerewolf) ? T("a vampire and a werewolf (the best of each)", "vampire et loup-garou (le meilleur des deux)") : kin == Kin::kVampire ? T("a vampire", "vampire") : kin == Kin::kWerewolf ? T("a werewolf", "loup-garou") : T("neither", "ni l'un ni l'autre"));
				UI::SliderFloat(T("Vampire: speed", "Vampire : vitesse"), &s.vampire.speed, 0.1f, 50.0f, "x %.1f");
				UI::SliderFloat(T("Vampire: share of permanent scars kept", "Vampire : part des cicatrices permanentes gardées"), &s.vampire.keeps, 0.0f, 1.0f, "%.2f");
				UI::SliderFloat(T("Werewolf: speed", "Loup-garou : vitesse"), &s.werewolf.speed, 0.1f, 50.0f, "x %.1f");
				UI::SliderFloat(T("Werewolf: share of permanent scars kept", "Loup-garou : part des cicatrices permanentes gardées"), &s.werewolf.keeps, 0.0f, 1.0f, "%.2f");
				UI::Checkbox(T("Banes: silver on a werewolf, fire and sun on a vampire heal as a human's", "Faiblesses : l'argent sur un loup-garou, le feu et le soleil sur un vampire guérissent comme chez un humain"), &s.banes);
				UI::SliderFloat(T("Vampire in daylight: x a human's speed", "Vampire au soleil : x la vitesse d'un humain"), &s.vampireSun, 0.0f, 4.0f, "x %.2f");
				UI::Checkbox(T("The others too, not only me", "Les autres aussi, pas seulement moi"), &s.kinOthers);
			}
			UI::Checkbox(T("Healing potions and spells close open wounds", "Les potions et sorts de soin referment les plaies ouvertes"), &s.potions);
			UI::Checkbox(T("Care from the inventory", "Se soigner depuis l'inventaire"), &s.fromBag);
			UI::Checkbox(T("Followers and people treat their own wounds (with the bandages and balms they carry)", "Suivants et PNJ soignent leurs plaies (avec les bandages et baumes qu'ils portent)"), &s.othersTreat);
			UI::Checkbox(T("The cloth or the balm pot in the hand while treating (with the Poses add-on)", "Le tissu ou le pot de baume dans la main pendant les soins (avec l'add-on des poses)"), &s.clothInHand);
			UI::Checkbox(T("A sling for a deep arm wound bandaged (with the Poses add-on), splints on a deep one of the forearm or the shin", "Une écharpe pour une plaie profonde du bras bandée (avec l'add-on des poses), une attelle si elle est à l'avant-bras ou au tibia"), &s.gear);
			if (s.gear) {  // 0.9.43
				UI::TextDisabled("%s", T("See them now, without a wound (standing still, weapon away):", "Les voir tout de suite, sans plaie (immobile, arme rangée) :"));
				if (UI::Button(T("Left side", "Côté gauche")))
					Do([]() { Scars::TryGear(1); });
				UI::SameLine();
				if (UI::Button(T("Right side", "Côté droit")))
					Do([]() { Scars::TryGear(2); });
				UI::SameLine();
				if (UI::Button(T("Take them off", "Les enlever")))
					Do([]() { Scars::TryGear(0); });
			}
			UI::Checkbox(T("Washed by water, rain, a bath: the blood that ran from fresh wounds", "L'eau, la pluie, un bain lavent le sang des plaies fraîches"), &s.waterWashes);
			UI::Checkbox(T("A priest or an apothecary near tends your wounds for gold (Care page)", "Un prêtre ou un apothicaire proche soigne tes plaies contre de l'or (page Soins)"), &s.healers);
			if (s.healers)
				UI::SliderFloat(T("Their prices", "Leurs prix"), &s.healerPrice, 0.0f, 5.0f, "x %.2f");
			UI::Checkbox(T("People remark on your wounds", "Les gens remarquent tes blessures"), &s.remarks);
			if (s.remarks) {
				UI::SliderFloat(T("Seconds between two remarks", "Secondes entre deux remarques"), &s.remarkGap, 20.0f, 600.0f, "%.0f");
				UI::SliderFloat(T("Seconds before the same person speaks again", "Secondes avant que la même personne en reparle"), &s.remarkSame, 0.0f, 3600.0f, "%.0f");
				UI::Checkbox(T("In a fight: who wounds you, or a follower, says a word", "En combat : qui te blesse, ou un suivant, dit un mot"), &s.remarkFight);
				if (s.remarkFight)
					UI::SliderFloat(T("Seconds between two in a fight", "Secondes entre deux en combat"), &s.remarkFightGap, 3.0f, 120.0f, "%.0f");
				UI::Checkbox(T("An enemy you wound reacts: cries out, swears, begs", "Un ennemi que tu blesses réagit : il crie, jure, supplie"), &s.remarkHurt);  // 0.9.44
				if (s.remarkHurt)
					UI::SliderFloat(T("Seconds between two of theirs", "Secondes entre deux réactions"), &s.remarkHurtGap, 3.0f, 120.0f, "%.0f");
				UI::Checkbox(T("A follower who is wounded says so", "Un suivant blessé le dit"), &s.remarkMate);  // 0.9.45
				if (s.remarkMate)
					UI::SliderFloat(T("Seconds between two of a follower's", "Secondes entre deux d'un suivant"), &s.remarkMateGap, 3.0f, 120.0f, "%.0f");
				UI::SliderFloat(T("Chance that someone near speaks", "Chance qu'une personne proche parle"), &s.remarkChance, 0.0f, 1.0f, "%.2f");
				UI::SliderFloat(T("Chance when you come up to someone and look at them", "Chance quand tu t'approches de quelqu'un et le regardes"), &s.remarkGreet, 0.0f, 1.0f, "%.2f");
				UI::SliderFloat(T("Chance a remark names one wound", "Chance qu'une remarque nomme une plaie"), &s.remarkAbout, 0.0f, 1.0f, "%.2f");
				UI::Checkbox(T("Some mock you, rivals are glad of it", "Certains se moquent de toi, tes rivaux s'en réjouissent"), &s.mockery);
				UI::Checkbox(T("Show the words too, even when spoken", "Afficher aussi le texte, même quand c'est dit à voix haute"), &s.remarkText);
				if (UI::Button(T("Test: the nearest person speaks now", "Essai : la personne la plus proche parle"), UI::ImVec2{ 340.0f, 0.0f }))
					Do([]() { Remarks::Now(); });
			}
			if (Dirt::Here()) {  // 0.9.28: Dirt and Blood, Bathing in Skyrim
				UI::SeparatorText(T("Dirt (Dirt and Blood, Bathing in Skyrim)", "Saleté (Dirt and Blood, Bathing in Skyrim)"));
				UI::Checkbox(T("Dirty wounds heal half as fast, unless bandaged", "Les plaies sales guérissent deux fois moins vite, sauf bandées"), &s.dirtSlows);
				UI::Checkbox(T("Serious wounds bloody the skin (Dirt and Blood)", "Les plaies sérieuses ensanglantent la peau (Dirt and Blood)"), &s.dirtBlood);
			}
			UI::SeparatorText(T("Infection", "Infection"));
			UI::Checkbox(T("Wounds may get infected (a disease)", "Les plaies peuvent s'infecter (une maladie)"), &s.infects);
			if (s.infects) {
				UI::SliderFloat(T("Risk of infection", "Risque d'infection"), &s.infectStrength, 0.0f, 10.0f, "x %.1f");
				UI::SliderFloat(T("Under a bandage", "Sous un bandage"), &s.infectBandaged, 0.0f, 1.0f, "x %.2f");
				if (Dirt::Here())
					UI::SliderFloat(T("On filthy skin", "Sur une peau très sale"), &s.infectFilthy, 1.0f, 10.0f, "x %.1f");
				UI::SliderInt(T("Diseases at the same time, at most", "Maladies en même temps, au plus"), &s.infectMost, 1, 6);
				UI::TextDisabled("%s", T("The risk a day of each kind of wound, serious and open. A light one: less; a deep or torn one: more; under a scab, after a balm: much less. Resistance to disease counts.",
					"Le risque par jour de chaque type de plaie, sérieuse et ouverte. Légère : moins ; profonde ou arrachée : plus ; sous une croûte, après un baume : bien moins. La résistance aux maladies compte."));
				for (int k = 0; k < Infection::kKinds; ++k)
					UI::SliderFloat(T(Infection::kInfo[k].en, Infection::kInfo[k].fr), &s.infectRisk[k], 0.0f, 50.0f, "%.1f%%");
			}
			UI::SeparatorText(T("Look", "Aspect"));
			again = UI::SliderFloat(T("Relief", "Relief"), &s.relief, 0.0f, 3.0f, "%.2f") || again;
			const char* fine[]{ T("Coarse", "Grossier"), T("Fine", "Fin"), T("Finest (much video memory)", "Très fin (beaucoup de mémoire vidéo)") };
			UI::Text("%s", T("Detail", "Finesse"));
			for (int i = 0; i < 3; ++i) {
				UI::SameLine();
				if (UI::RadioButton(fine[i], s.detail == i + 1)) {
					s.detail = i + 1;
					again = true;
				}
			}
			again = UI::Checkbox(T("Cut through tattoos (RaceMenu overlays)", "Couper les tatouages (calques RaceMenu)"), &s.overlays) || again;
			again = UI::Checkbox(T("First person's arms too", "Aussi sur les bras en première personne"), &s.firstPerson) || again;
			UI::Checkbox(T("Detailed log", "Journal détaillé"), &s.debugLog);
			if (again)
				Do([]() { Scars::Rebuild(); });
			SaveRow();
			UI::TextDisabled("%s", T("No key is used by default. The INI can give some: [Care] iCareKey, and [Test]", "Aucune touche par défaut. L'INI peut en donner : [Care] iCareKey, et [Test]"));
		}
	}

	void Register()
	{
		if (!SKSEMenuFramework::IsInstalled()) {
			logger::info("menu: SKSE Menu Framework not installed - keys and INI only");
			return;
		}
		SKSEMenuFramework::SetSection("Combat Scars ENB");
		SKSEMenuFramework::AddSectionItem(T("Scars", "Cicatrices"), RenderScars);
		SKSEMenuFramework::AddSectionItem(T("Care", "Soins"), RenderCare);
		SKSEMenuFramework::AddSectionItem(T("Who and where", "Qui et où"), RenderWho);
		SKSEMenuFramework::AddSectionItem(T("Maluses", "Malus"), RenderMalus);
		SKSEMenuFramework::AddSectionItem(T("Last blows", "Derniers coups"), RenderBlows);
		SKSEMenuFramework::AddSectionItem(T("Settings", "Réglages"), RenderSettings);
		logger::info("menu: added to SKSE Menu Framework");
	}
}
