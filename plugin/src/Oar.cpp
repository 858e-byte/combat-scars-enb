// Procedural Combat Scars - conditions for Open Animation Replacer (0.9.27)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Oar.h"

#include "GearRules.h"
#include "Magic.h"
#include "Roll.h"
#include "Rules.h"
#include "Settings.h"
#include "oar/OpenAnimationReplacerAPI-Conditions.h"

#include <algorithm>
#include <cctype>
#include <memory>
#include <mutex>
#include <string>

namespace PCS::Oar
{
	namespace
	{
		std::mutex                                                      g_lock;
		std::shared_ptr<const std::unordered_map<RE::FormID, Summary>> g_now;

		std::shared_ptr<const std::unordered_map<RE::FormID, Summary>> Now()
		{
			std::scoped_lock l(g_lock);
			return g_now;
		}
		const Summary* Find(const std::unordered_map<RE::FormID, Summary>* a_all, RE::TESObjectREFR* a_refr)
		{
			if (!a_all || !a_refr)
				return nullptr;
			const auto it = a_all->find(a_refr->GetFormID());
			return it == a_all->end() ? nullptr : &it->second;
		}

		bool IsBurn(int a_family)
		{
			switch (a_family) {
			case Magic::kFire:
			case Magic::kColdfire:
			case Magic::kLava:
			case Magic::kSun:
			case Magic::kScald:
				return true;
			default:
				return false;
			}
		}

		// "legs", "Legs", "leg", "left leg", "" (anywhere)...: the part told in the editor
		int PartNamed(std::string a_text)
		{
			std::erase_if(a_text, [](unsigned char c) { return std::isspace(c); });
			std::ranges::transform(a_text, a_text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			if (a_text.empty() || a_text == "any" || a_text == "anywhere" || a_text == "all" || a_text == "body")
				return Rules::kAnywhere;
			int side = 0;
			for (auto& [word, n] : { std::pair{ "left"sv, static_cast<int>(Fine::kPlaces) }, std::pair{ "right"sv, 2 * static_cast<int>(Fine::kPlaces) } })
				if (a_text.starts_with(word)) {
					side = n;
					a_text.erase(0, word.size());
				}
			constexpr std::pair<const char*, int> names[]{ { "wrist", Fine::kWrist }, { "elbow", Fine::kElbow }, { "forearm", Fine::kElbow }, { "shoulder", Fine::kShoulder }, { "upperarm", Fine::kShoulder },
				{ "thigh", Fine::kThigh }, { "knee", Fine::kShin }, { "shin", Fine::kShin }, { "calf", Fine::kShin }, { "rib", Fine::kRibs }, { "belly", Fine::kBelly }, { "face", Fine::kFace }, { "skull", Fine::kSkull }, { "forehead", Fine::kSkull }, { "neck", Fine::kNeck }, { "throat", Fine::kNeck }, { "chest", Fine::kChest },
				{ "head", Rules::kHead }, { "arm", Rules::kArms }, { "hand", Rules::kHands }, { "torso", Rules::kTorso },
				{ "back", Rules::kBack }, { "leg", Rules::kLegs }, { "foot", Rules::kFeet }, { "feet", Rules::kFeet } };
			for (auto& [n, p] : names)
				if (a_text.starts_with(n))
					return p + side;
			return -1;  // not understood: never true
		}

		const char* kPartHelp = "Part of the body: any, head, arms, hands, torso, back, legs or feet. More finely: wrist, elbow, shoulder, thigh, shin, chest, ribs, belly, neck, face, skull. \"left arm\", \"right leg\"...: that side only.";

		std::string Told(const Summary& s)
		{
			std::string out;
			constexpr const char* names[]{ "any", "head", "arms", "hands", "torso", "back", "legs", "feet" };
			for (int p = 1; p < 8; ++p) {
				const auto& x = s[p];
				if (!x.unhealed && !x.bandaged)
					continue;
				const auto on = [&](int a_side) { return s[p + a_side * Fine::kPlaces].unhealed || s[p + a_side * Fine::kPlaces].bandaged; };
				out += std::format("{}{}{}: {}{}{}{}", out.empty() ? "" : "; ", on(1) == on(2) ? "" : on(1) ? "left " : "right ", names[p], x.open ? std::format("open {}", x.open - 1) : x.unhealed ? std::format("scab {}", x.unhealed - 1) : "",
					x.bandaged ? " bandaged" : "", x.burned ? " burned" : "", x.poisoned ? " poisoned" : "");
			}
			if (s.worstSide) {
				constexpr const char* fine[]{ "wrist", "elbow", "shoulder", "thigh", "shin", "ribs", "belly", "face", "skull", "neck", "chest" };
				out += std::format("; worst: {} {}", s.worstSide == 1 ? "left" : "right", s.worstPlace ? fine[s.worstPlace - Rules::kParts] : names[s.worstPart]);
			}
			return out.empty() ? "no unhealed wound" : out;
		}

		class Base : public Conditions::CustomCondition
		{
		public:
			[[nodiscard]] REL::Version GetRequiredVersion() const override { return { 0, 9, 27 }; }
			[[nodiscard]] RE::BSString GetCurrent(RE::TESObjectREFR* a_refr) const override
			{
				const auto all = Now();
				const auto* s = Find(all.get(), a_refr);
				return s ? Told(*s).c_str() : "no wound";
			}

		protected:
			Conditions::ITextConditionComponent* AddPart()
			{
				return static_cast<Conditions::ITextConditionComponent*>(AddBaseComponent(Conditions::ConditionComponentType::kText, "Part", kPartHelp));
			}
			Conditions::IBoolConditionComponent* AddOpenOnly()
			{
				return static_cast<Conditions::IBoolConditionComponent*>(AddBaseComponent(Conditions::ConditionComponentType::kBool, "Open only",
					"Checked: only a fresh, open wound. Unchecked: an open wound or a scab."));
			}
			// the part asked for, from this actor's summary; null: none, or a part not understood
			static const Part* Asked(RE::TESObjectREFR* a_refr, const Conditions::ITextConditionComponent* a_part, std::shared_ptr<const std::unordered_map<RE::FormID, Summary>>& o_hold)
			{
				o_hold = Now();
				const auto* s = Find(o_hold.get(), a_refr);
				const int   p = a_part ? PartNamed(a_part->GetTextValue().c_str()) : Rules::kAnywhere;
				return s && p >= 0 ? &(*s)[p] : nullptr;
			}
		};

		class Wound : public Base
		{
		public:
			static constexpr std::string_view CONDITION_NAME = "PCS_Wound"sv;
			Wound()
			{
				_part = AddPart();
				_least = static_cast<Conditions::INumericConditionComponent*>(AddBaseComponent(Conditions::ConditionComponentType::kNumeric, "Minimum severity",
					"0: any wound, 1: serious or worse, 2: deep (a scar for life)."));
				_open = AddOpenOnly();
			}
			[[nodiscard]] RE::BSString GetName() const override { return CONDITION_NAME.data(); }
			[[nodiscard]] RE::BSString GetDescription() const override
			{
				return "Procedural Combat Scars: true if the actor has an unhealed wound on that part of the body, at least that severe.";
			}

		protected:
			bool EvaluateImpl(RE::TESObjectREFR* a_refr, RE::hkbClipGenerator*, void*) const override
			{
				std::shared_ptr<const std::unordered_map<RE::FormID, Summary>> hold;
				const auto* p = Asked(a_refr, _part, hold);
				if (!p)
					return false;
				const int level = (_open && _open->GetBoolValue()) ? p->open : p->unhealed;
				const float least = _least ? _least->GetNumericValue(a_refr) : 0.0f;
				return level > 0 && static_cast<float>(level - 1) + 0.001f >= least;
			}

		private:
			Conditions::ITextConditionComponent*    _part = nullptr;
			Conditions::INumericConditionComponent* _least = nullptr;
			Conditions::IBoolConditionComponent*    _open = nullptr;
		};

		class Bandaged : public Base
		{
		public:
			static constexpr std::string_view CONDITION_NAME = "PCS_Bandaged"sv;
			Bandaged() { _part = AddPart(); }
			[[nodiscard]] RE::BSString GetName() const override { return CONDITION_NAME.data(); }
			[[nodiscard]] RE::BSString GetDescription() const override { return "Procedural Combat Scars: true if a bandage is on a wound of that part of the body."; }

		protected:
			bool EvaluateImpl(RE::TESObjectREFR* a_refr, RE::hkbClipGenerator*, void*) const override
			{
				std::shared_ptr<const std::unordered_map<RE::FormID, Summary>> hold;
				const auto* p = Asked(a_refr, _part, hold);
				return p && p->bandaged;
			}

		private:
			Conditions::ITextConditionComponent* _part = nullptr;
		};

		class Burned : public Base
		{
		public:
			static constexpr std::string_view CONDITION_NAME = "PCS_Burned"sv;
			Burned()
			{
				_part = AddPart();
				_open = AddOpenOnly();
			}
			[[nodiscard]] RE::BSString GetName() const override { return CONDITION_NAME.data(); }
			[[nodiscard]] RE::BSString GetDescription() const override
			{
				return "Procedural Combat Scars: true if an unhealed burn (fire, frostfire, lava, sun, steam) is on that part of the body.";
			}

		protected:
			bool EvaluateImpl(RE::TESObjectREFR* a_refr, RE::hkbClipGenerator*, void*) const override
			{
				std::shared_ptr<const std::unordered_map<RE::FormID, Summary>> hold;
				const auto* p = Asked(a_refr, _part, hold);
				return p && ((_open && _open->GetBoolValue()) ? p->burnedOpen : p->burned);
			}

		private:
			Conditions::ITextConditionComponent* _part = nullptr;
			Conditions::IBoolConditionComponent* _open = nullptr;
		};

		class Poisoned : public Base
		{
		public:
			static constexpr std::string_view CONDITION_NAME = "PCS_Poisoned"sv;
			Poisoned() { _part = AddPart(); }
			[[nodiscard]] RE::BSString GetName() const override { return CONDITION_NAME.data(); }
			[[nodiscard]] RE::BSString GetDescription() const override
			{
				return "Procedural Combat Scars: true if a poisoned wound, not yet cured by an antidote, is on that part of the body.";
			}

		protected:
			bool EvaluateImpl(RE::TESObjectREFR* a_refr, RE::hkbClipGenerator*, void*) const override
			{
				std::shared_ptr<const std::unordered_map<RE::FormID, Summary>> hold;
				const auto* p = Asked(a_refr, _part, hold);
				return p && p->poisoned;
			}

		private:
			Conditions::ITextConditionComponent* _part = nullptr;
		};

		// 0.9.32: one pose at a time: that of the wound that hurts the most
		class Worst : public Base
		{
		public:
			static constexpr std::string_view CONDITION_NAME = "PCS_Worst"sv;
			Worst()
			{
				_part = AddPart();
				_least = static_cast<Conditions::INumericConditionComponent*>(AddBaseComponent(Conditions::ConditionComponentType::kNumeric, "Minimum severity",
					"1: serious or worse, 2: deep."));
			}
			[[nodiscard]] REL::Version GetRequiredVersion() const override { return { 0, 9, 32 }; }
			[[nodiscard]] RE::BSString GetName() const override { return CONDITION_NAME.data(); }
			[[nodiscard]] RE::BSString GetDescription() const override
			{
				return "Procedural Combat Scars: true if the open wound that hurts the actor the most (serious or worse) is on that part of the body.";
			}

		protected:
			bool EvaluateImpl(RE::TESObjectREFR* a_refr, RE::hkbClipGenerator*, void*) const override
			{
				const auto  all = Now();
				const auto* s = Find(all.get(), a_refr);
				const int   p = _part ? PartNamed(_part->GetTextValue().c_str()) : Rules::kAnywhere;
				if (!s || p < 0 || !s->worstSide || static_cast<float>(s->worstLevel) + 0.001f < (_least ? _least->GetNumericValue(a_refr) : 0.0f))
					return false;
				const int place = p % Fine::kPlaces, side = p / Fine::kPlaces;
				return (place == Rules::kAnywhere || place == s->worstPart || place == s->worstPlace) && (!side || side == s->worstSide);
			}

		private:
			Conditions::ITextConditionComponent*    _part = nullptr;
			Conditions::INumericConditionComponent* _least = nullptr;
		};

		// 0.9.34: the gesture of a bandage put on or taken off, played once. It waits for the menu to close: its time begins when an animation
		// first asks for it, and it is forgotten if none does (walking, weapons out)
		constexpr std::int64_t    kGesture = 7600;  // ms, of the 8 s of the clip: the blend out takes the rest
		struct Act  // 0.9.36: one for each who treats a wound now; OAR's threads read it
		{
			std::atomic<RE::FormID>   who{ 0 };
			std::atomic<int>          what{ 0 }, part{ 0 }, fine{ 0 }, side{ 0 };
			std::atomic<std::int64_t> from{ 0 };
			int                       wait = 0;      // main thread
			bool                      held = false;  // main thread: something is in the hand
		};
		std::array<Act, 8> g_acts;
		Act*               ActOf(RE::FormID a_who)
		{
			for (auto& a : g_acts)
				if (a.what.load() && a.who.load() == a_who)
					return &a;
			return nullptr;
		}
		std::int64_t              Ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

		class Treats : public Base
		{
		public:
			static constexpr std::string_view CONDITION_NAME = "PCS_Treating"sv;
			Treats()
			{
				_part = AddPart();
				_what = static_cast<Conditions::INumericConditionComponent*>(AddBaseComponent(Conditions::ConditionComponentType::kNumeric, "Action",
					"0: any, 1: a bandage is put on, 2: a bandage is taken off, 3: a balm is spread."));
			}
			[[nodiscard]] REL::Version GetRequiredVersion() const override { return { 0, 9, 34 }; }
			[[nodiscard]] RE::BSString GetName() const override { return CONDITION_NAME.data(); }
			[[nodiscard]] RE::BSString GetDescription() const override
			{
				return "Procedural Combat Scars: true for about 8 seconds after the actor puts a bandage or a balm on that part of the body, or takes a bandage off.";
			}

		protected:
			bool EvaluateImpl(RE::TESObjectREFR* a_refr, RE::hkbClipGenerator*, void*) const override
			{
				auto* now_ = a_refr ? ActOf(a_refr->GetFormID()) : nullptr;
				if (!now_)
					return false;
				const int act = now_->what.load();
				const int what = _what ? static_cast<int>(_what->GetNumericValue(a_refr) + 0.5f) : 0;
				const int p = _part ? PartNamed(_part->GetTextValue().c_str()) : Rules::kAnywhere;
				if (!act || p < 0 || (what && what != act))
					return false;
				const int place = p % Fine::kPlaces, side = p / Fine::kPlaces;
				if ((place != Rules::kAnywhere && place != now_->part.load() && place != now_->fine.load()) || (side && side != now_->side.load()))
					return false;
				const auto   now = Ms();
				std::int64_t none = 0;
				now_->from.compare_exchange_strong(none, now);
				return now - now_->from.load() < kGesture;
			}

		private:
			Conditions::ITextConditionComponent*    _part = nullptr;
			Conditions::INumericConditionComponent* _what = nullptr;
		};

		// 0.9.41: the arm of that side in a sling: the poses add-on holds it so, standing still
		class Sling : public Base
		{
		public:
			static constexpr std::string_view CONDITION_NAME = "PCS_Sling"sv;
			Sling() { _part = AddPart(); }
			[[nodiscard]] REL::Version GetRequiredVersion() const override { return { 0, 9, 41 }; }
			[[nodiscard]] RE::BSString GetName() const override { return CONDITION_NAME.data(); }
			[[nodiscard]] RE::BSString GetDescription() const override { return "Procedural Combat Scars: true if that arm (\"left arm\", \"right arm\") is in a sling: a deep wound of it, bandaged."; }

		protected:
			bool EvaluateImpl(RE::TESObjectREFR* a_refr, RE::hkbClipGenerator*, void*) const override
			{
				std::shared_ptr<const std::unordered_map<RE::FormID, Summary>> hold;
				const auto* p = Asked(a_refr, _part, hold);
				return p && p->sling;
			}

		private:
			Conditions::ITextConditionComponent* _part = nullptr;
		};

		template <class T>
		void Add()
		{
			// ENB edition: told under the main mod's name and the version it comes from, which the Poses add-on and the animation patches ask
			// for ("requiredPlugin"): the same add-ons serve both editions (never installed together)
			auto*      api = OAR_API::Conditions::GetAPI();
			const auto done = api ? api->AddCustomCondition(SKSE::GetPluginHandle(), "ProceduralCombatScars", REL::Version(0, 9, 47, 0), T::CONDITION_NAME.data(), ::Conditions::CustomCondition::GetFactory<T>()) :
			                        OAR_API::Conditions::APIResult::Failed;
			switch (done) {
			case OAR_API::Conditions::APIResult::OK:
				logger::info("oar: condition {} added", T::CONDITION_NAME);
				break;
			case OAR_API::Conditions::APIResult::AlreadyRegistered:
				break;
			default:
				logger::info("oar: {} not added (Open Animation Replacer missing or too old)", T::CONDITION_NAME);
				break;
			}
		}
	}

	Summary Of(const std::vector<Skin::Mark>& a_marks)
	{
		Summary s{};
		for (auto& m : a_marks) {
			if (m.age >= 2.0f || m.strength <= 0.0f || Rules::IsBruise(m))
				continue;
			const int  part = std::clamp(Rules::PartAt(m.at, m.face, m.head != 0), 1, 7);
			const int  fine = Fine::Of(m), side = Fine::Side(m) * Fine::kPlaces;
			const auto level = static_cast<std::uint8_t>(1 + (std::min)(m.level, 2u));
			for (const int p : { part, part + side, fine, fine ? fine + side : 0, static_cast<int>(Rules::kAnywhere) }) {  // no finer place: anywhere, told already
				auto& x = s[p];
				x.unhealed = (std::max)(x.unhealed, level);
				if (m.age < 1.0f)
					x.open = (std::max)(x.open, level);
				x.bandaged = x.bandaged || m.rate > 1.01f;
				if (IsBurn(m.family)) {
					x.burned = true;
					x.burnedOpen = x.burnedOpen || m.age < 1.0f;
				}
				x.poisoned = x.poisoned || (m.family == Magic::kVenom && m.care < 0.59f);
			}
		}
		if (const auto gear = GearRules::Wants(a_marks); gear.any() && Settings::Get().gear)  // 0.9.41
			for (int side = 0; side < 2; ++side)
				if (gear.on[GearRules::kSling][side])
					for (const int p : { static_cast<int>(Rules::kArms), Rules::kArms + (side + 1) * static_cast<int>(Fine::kPlaces), static_cast<int>(Rules::kAnywhere) })
						s[p].sling = true;
		if (const auto* w = Fine::Worst(a_marks)) {
			s.worstPart = std::clamp(Rules::PartAt(w->at, w->face, w->head != 0), 1, 7);
			s.worstPlace = Fine::Of(*w);
			s.worstSide = Fine::Side(*w);
			s.worstLevel = static_cast<int>((std::min)(w->level, 2u));
		}
		return s;
	}

	void Publish(std::unordered_map<RE::FormID, Summary>&& a_everyone)
	{
		auto now = std::make_shared<const std::unordered_map<RE::FormID, Summary>>(std::move(a_everyone));
		std::scoped_lock l(g_lock);
		g_now = std::move(now);
	}

	void Treating(int a_what, const Skin::Mark& a_mark, RE::FormID a_who)
	{
		auto* a = ActOf(a_who);
		for (auto& x : g_acts)
			if (!a && !x.what.load() && !x.held)
				a = &x;
		if (!a)
			return;  // eight at once already: treated, not shown
		a->what = 0;
		a->who = a_who;
		a->part = std::clamp(Rules::PartAt(a_mark.at, a_mark.face, a_mark.head != 0), 1, 7);
		a->fine = Fine::Of(a_mark);
		a->side = Fine::Side(a_mark);
		a->wait = 12;
		a->from = 0;
		a->what = a_what;
	}

	void Tick()
	{
		auto*       ui = RE::UI::GetSingleton();
		const bool  paused = ui && ui->GameIsPaused();
		for (auto& a : g_acts) {
			const int what = a.what.load();
			auto*     who = what ? RE::TESForm::LookupByID<RE::Actor>(a.who.load()) : nullptr;
			bool      hold = false;
			if (what) {
				if (const auto from = a.from.load()) {
					const auto past = Ms() - from;
					if (past >= kGesture || !who || !who->Is3DLoaded() || who->IsDead() || who->IsMoving() || who->AsActorState()->IsWeaponDrawn())
						a.what = 0;  // done, or they went on with something else
					else
						hold = past < 6800 && Settings::Get().clothInHand;
				} else if (!paused && --a.wait <= 0)
					a.what = 0;
			}
			if (hold == a.held)
				continue;
			a.held = hold;
			if (!hold) {
				Roll::Hide(a.who.load());
				continue;
			}
			const int  part = a.part.load();
			const bool left = a.side.load() == 1;
			if (what == 3)  // the pot: the hand that does not spread it. A leg, the face: spread by the hand of that side; an arm, the trunk: by the other
				Roll::Show(who, Roll::What::kPot, part == Rules::kLegs || part == Rules::kFeet || part == Rules::kHead ? left : !left);
			else {
				const bool limb = part == Rules::kArms || part == Rules::kHands || part == Rules::kLegs || part == Rules::kFeet;
				Roll::Show(who, Roll::What::kCloth, limb && left);  // the hand that goes round: the other side's
			}
		}
	}

	void Forget()
	{
		for (auto& a : g_acts) {
			a.what = 0;
			a.held = false;
		}
		Roll::HideAll();
	}

	void Register()
	{
		Add<Wound>();
		Add<Bandaged>();
		Add<Burned>();
		Add<Poisoned>();
		Add<Worst>();
		Add<Treats>();
		Add<Sling>();
	}
}
