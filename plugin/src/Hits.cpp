// Procedural Combat Scars - the blows the player takes, from Core Impact Framework when it is there, else from the game
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// How a blow is read comes from Procedural Armor Destruction (main.cpp), tried for a week in the same game. Here: the player
// only, never a blow that was blocked. Spells come from the game (SpellSink), their place from Core Impact Framework when it saw it.
#include "Hits.h"

#include "Magic.h"
#include "Rules.h"
#include "Scars.h"
#include "Settings.h"

#include "CoreImpactFramework/ModAPI.h"

#include <mutex>

namespace PCS::Hits
{
	namespace
	{
		CIF_API::Interface_V1* g_cif = nullptr;
		std::uint32_t          g_hint = 0;  // the kind of beast of the last WeaponOf (main thread)

		std::mutex                            g_spellLock;  // where Core Impact Framework last saw a spell land
		RE::FormID                            g_spellOn = 0;
		RE::NiPoint3                          g_spellAt, g_spellIn;
		std::chrono::steady_clock::time_point g_spellWhen{};

		// 0.9.4: an enchanted weapon's effect, or its poison, goes onto the wound its blow made, never elsewhere (0.9.0: a burn somewhere at
		// random on the side struck). The effect comes before the blow or after it, some tens of ms apart (a log: 50 ms before):
		// each waits a little for the other. No wound (an armour, luck): no mark of the element either. Main thread only
		using Clock = std::chrono::steady_clock;
		constexpr auto kPair = std::chrono::milliseconds(600);
		struct Blow
		{
			RE::FormID    by = 0, on = 0;
			std::uint32_t made = 0;  // the wound it opened; 0: none
			Clock::time_point when{};
		};

		// 0.9.18: the health each one struck had after its last blow (main thread). A few seconds at most: a troll mends, a potion heals
		struct Seen
		{
			float             health = 0;
			Clock::time_point when{};
		};
		std::unordered_map<RE::FormID, Seen> g_seen;
		float HealthLost(RE::FormID a_who, float a_now)
		{
			const auto t = Clock::now();
			float      lost = 0.0f;
			if (const auto it = g_seen.find(a_who); it != g_seen.end() && t - it->second.when < std::chrono::seconds(4) && std::isfinite(a_now))
				lost = (std::max)(0.0f, it->second.health - a_now);
			if (g_seen.size() > 256)
				g_seen.clear();
			g_seen[a_who] = { a_now, t };
			return lost;
		}
		struct Waiting
		{
			Scars::Spell      s;
			RE::FormID        by = 0, on = 0;
			Clock::time_point when{};
		};
		std::vector<Blow>                                  g_blows;
		std::vector<Waiting>                               g_waiting;
		std::vector<std::pair<std::uint32_t, int>>         g_carried;  // (wound, family): one of each, though two mods add the same

		void Prune()
		{
			const auto now = Clock::now();
			std::erase_if(g_blows, [&](const Blow& b) { return now - b.when > kPair; });
			std::erase_if(g_waiting, [&](const Waiting& w) {
				if (now - w.when <= kPair)
					return false;
				if (Settings::Get().debugLog)
					logger::info("enchantment: {}, no blow came with it: no mark", Magic::kInfo[w.s.cast.family].en);
				return true;
			});
			if (g_carried.size() > 64)
				g_carried.erase(g_carried.begin(), g_carried.end() - 32);
		}

		void Carry(Scars::Spell a_s, std::uint32_t a_made)
		{
			const auto& info = Magic::kInfo[a_s.cast.family];
			if (!a_made) {
				if (Settings::Get().debugLog)
					logger::info("enchantment: {}, the blow opened no wound: no mark", info.en);
				return;
			}
			if (std::ranges::find(g_carried, std::pair{ a_made, a_s.cast.family }) != g_carried.end())
				return;
			g_carried.emplace_back(a_made, a_s.cast.family);
			if (Settings::Get().debugLog)
				logger::info("enchantment: {}, onto the wound {}", info.en, a_made);
			a_s.onto = a_made;
			a_s.placed = false;
			Scars::Cast(a_s);
		}

		// the way the attacker's weapon moves at that moment (world, unit); zero when it cannot be told
		RE::NiPoint3 SwingOf(RE::Actor* a_attacker, bool a_left, const RE::NiPoint3& a_at, RE::NiPoint3 a_in, RE::NiPoint3& o_blade, RE::NiPoint3& o_hand, const char*& o_how)
		{
			auto* root = a_attacker ? a_attacker->Get3D(false) : nullptr;
			o_how = "no 3D";
			if (!root)
				return {};
			RE::NiAVObject* node = nullptr;
			bool            weapon = false;
			if (auto held = a_attacker->GetEquippedObject(a_left); held && held->As<RE::TESObjectWEAP>()) {
				node = root->GetObjectByName(a_left ? "SHIELD" : "WEAPON");
				weapon = node != nullptr;
			}
			if (!node)
				node = root->GetObjectByName(a_left ? "NPC L Hand [LHnd]" : "NPC R Hand [RHnd]");
			o_how = "not known";
			if (!node)
				return {};
			o_hand = node->world.translate;
			if (a_in.Length() > 1e-3f)
				a_in.Unitize();
			if (weapon)
				o_blade = RE::NiPoint3(node->world.rotate.entry[0][1], node->world.rotate.entry[1][1], node->world.rotate.entry[2][1]);
			RE::NiPoint3 on = node->world.Invert() * a_at;
			if (const float l = on.Length(); l > 120.0f)
				on = on * (120.0f / l);
			const RE::NiPoint3 moved = node->world * on - node->previousWorld * on;
			const float        dist = moved.Length();
			if (std::isfinite(dist) && dist > 0.8f && dist < 250.0f) {
				o_how = "measured";
				return moved / dist;
			}
			if (weapon) {
				RE::NiPoint3 side = o_blade.Cross(a_in);
				if (side.Length() > 0.35f) {
					side.Unitize();
					o_how = "from the blade";
					return side;
				}
			}
			return {};
		}

		bool LeftAttack(RE::Actor* a_attacker)
		{
			auto* process = a_attacker ? a_attacker->GetActorRuntimeData().currentProcess : nullptr;
			return process && process->high && process->high->attackData && process->high->attackData->IsLeftAttack();
		}

		// may this one have scars? The player, or people near: never a child
		bool Wanted(RE::Actor* a_victim, RE::FormID a_by)
		{
			if (!a_victim)
				return false;
			const auto& set = Settings::Get();
			if (a_victim->IsPlayerRef())
				return set.For(0).on;
			const int   who = set.others;
			auto*       player = RE::PlayerCharacter::GetSingleton();
			const bool  person = a_victim->HasKeywordString("ActorTypeNPC") && !Scars::BeastWithSkin(a_victim), follower = a_victim->IsPlayerTeammate();
			if (!player || a_victim->IsChild() || !a_victim->Is3DLoaded() || (!person && !Scars::BeastWithSkin(a_victim)))
				return false;
			// 0.9.11: followers by their own group, whatever iOthers says; the others by iOthers (those I strike, or everyone near)
			if (!set.For(!person ? 3 : follower ? 1 : 2).on)
				return false;
			if (!follower && (!who || (who == 1 && a_by != 0x14)))
				return false;
			if (a_victim->GetPosition().GetDistance(player->GetPosition()) > 2500.0f)
				return false;
			if (a_by != 0x14) {  // a battle: not every blow of it
				static std::atomic<std::int64_t> last{ 0 };
				const auto                       now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
				if (now - last.load() < 150)
					return false;
				last = now;
			}
			return true;
		}

		// what struck: -1 when it leaves no scar of its own (a staff, a trap)
		int WeaponOf(RE::TESObjectWEAP* a_weapon, RE::Actor* a_attacker, bool a_arrow, float& o_grow, int& o_touch)
		{
			if (a_arrow)
				return Rules::kArrow;
			const bool person = a_attacker && a_attacker->HasKeywordString("ActorTypeNPC");
			if (a_weapon) {
				switch (a_weapon->GetWeaponType()) {
				case RE::WEAPON_TYPE::kOneHandSword:
					return Rules::kSword;
				case RE::WEAPON_TYPE::kOneHandDagger:
					return Rules::kDagger;
				case RE::WEAPON_TYPE::kOneHandAxe:
					return Rules::kAxe;
				case RE::WEAPON_TYPE::kOneHandMace:
					return Rules::kMace;
				case RE::WEAPON_TYPE::kTwoHandSword:
					return Rules::kGreatsword;
				case RE::WEAPON_TYPE::kTwoHandAxe:
					return a_weapon->HasKeywordString("WeapTypeWarhammer") ? Rules::kWarhammer : Rules::kBattleaxe;
				case RE::WEAPON_TYPE::kBow:
				case RE::WEAPON_TYPE::kCrossbow:
					return Rules::kFist;  // struck with the bow itself
				case RE::WEAPON_TYPE::kStaff:
					return -1;
				default:
					break;
				}
			}
			if (person)
				return Rules::kFist;
			if (!a_attacker)
				return -1;
			if (a_attacker->HasKeywordString("ActorTypeGiant"))
				return Rules::kWarhammer;  // its club
			if (a_attacker->HasKeywordString("ActorTypeDwarven"))
				return Rules::kSword;  // blades
			const auto* race = a_attacker->GetRace();
			static int  turn = 0;
			const auto  id = Magic::Lower(race && race->GetFormEditorID() ? race->GetFormEditorID() : "");
			const auto  b = Rules::BeastOf(id, ++turn);
			o_touch = Magic::TouchOf(id);
			g_hint = Rules::HintOf(id);
			if (o_touch == Magic::kVenom && b.weapon != Rules::kBite && id.find("poison") == std::string::npos)
				o_touch = Magic::kNone;  // the venom is in the jaws
			o_grow = b.grow;
			return b.weapon;
		}

		struct Told
		{
			RE::FormID   attacker = 0, weapon = 0, victim = 0x14;
			RE::NiPoint3 at, in;  // zero: not told
			RE::NiPoint3 swing, blade, hand;  // the attacker's weapon at that very moment: a frame later it has bounced off
			const char*  how = "";
			bool         power = false, crit = false, arrow = false, left = false;
			float        damage = 0;  // Core Impact Framework's "percentDamage": points, by a log (45 told, 2% of the health lost)
			const char*  source = "";
		};

		void Land(const Told& a_t)  // main thread
		{
			auto*      player = RE::TESForm::LookupByID<RE::Actor>(a_t.victim);  // the one struck
			const bool other = a_t.victim != 0x14;
			if (!player || !player->Is3DLoaded() || (player->IsDead() && !other) || (other && !Scars::Known(a_t.victim)))
				return;
			auto* attacker = RE::TESForm::LookupByID<RE::Actor>(a_t.attacker);
			auto* weapon = RE::TESForm::LookupByID<RE::TESObjectWEAP>(a_t.weapon);
			float     grow = 1.0f;
			int       touch = Magic::kNone;
			g_hint = 0;
			const int kind = WeaponOf(weapon, attacker, a_t.arrow, grow, touch);
			if (kind < 0)
				return;
			auto* process = player->GetActorRuntimeData().currentProcess;
			auto* hit = process && process->middleHigh ? process->middleHigh->lastHitData : nullptr;
			Scars::Strike s;
			s.who = other ? a_t.victim : 0;
			s.blow.weapon = kind;
			s.hint = g_hint;
			s.blow.grow = grow;
			s.blow.power = a_t.power;
			s.blow.crit = a_t.crit;
			auto*       values = player->AsActorValueOwner();
			const float full = (std::max)(1.0f, values->GetPermanentActorValue(RE::ActorValue::kHealth));
			const float now = values->GetActorValue(RE::ActorValue::kHealth);
			// the game keeps no hit data for the player most of the time: Core Impact Framework's figure, else the weapon's own
			float       points = a_t.damage;
			const char* said = "CIF";
			// 0.9.18: on others, Core Impact Framework's figure is far under what the blow took (a log: a snow bear lost 27
			// points, CIF said 5.0; a troll 50, CIF 9.8; a bandit chief 40 to 60, CIF 2 to 5): their wounds were all light and pale. The
			// most of it, the game's own hit data (when it is this very blow's) and the health it really lost since its last blow
			if (other) {
				if (hit && hit->target.get().get() == player && (!attacker || hit->aggressor.get().get() == attacker) && std::isfinite(hit->totalDamage) &&
					hit->totalDamage > (std::isfinite(points) ? points : 0.0f)) {
					points = hit->totalDamage;
					said = "the game";
				}
				const float lost = HealthLost(a_t.victim, now);
				if (lost > (std::isfinite(points) ? points : 0.0f)) {
					points = lost;
					said = "its health";
				}
			} else if (!(std::isfinite(points) && points > 0.0f) && hit) {
				points = hit->totalDamage;
				said = "the game";
			}
			if (!(std::isfinite(points) && points > 0.0f)) {
				points = (weapon ? (std::max)(6.0f, static_cast<float>(weapon->GetAttackDamage())) : kind == Rules::kFist ? 6.0f : 18.0f) * (a_t.power ? 1.5f : 1.0f);
				said = "the weapon";
			}
			s.blow.hurt = Rules::Hurt(points, full);
			s.left = a_t.left;
			s.blow.left = std::clamp(now / full, 0.0f, 1.0f);
			s.at = a_t.at;
			s.in = a_t.in;
			const auto nothing = [](const RE::NiPoint3& p) { return p.x == 0.0f && p.y == 0.0f && p.z == 0.0f; };
			if (nothing(s.at) && hit) {
				s.at = hit->hitPosition;
				s.in = hit->hitDirection;
			}
			s.placed = !nothing(s.at) && std::isfinite(s.at.x + s.at.y + s.at.z);
			RE::NiPoint3 toward = attacker ? attacker->GetPosition() - player->GetPosition() : RE::NiPoint3(0, 1, 0);
			toward.z *= 0.3f;
			if (toward.Length() < 1e-3f)
				toward = RE::NiPoint3(0, 1, 0);
			toward.Unitize();
			s.toward = toward;
			if (!std::isfinite(s.in.x + s.in.y + s.in.z) || s.in.Length() < 0.1f || s.in.Dot(toward) > 0.3f)
				s.in = toward * -1.0f;  // not told, or told from inside out
			s.in.Unitize();
			s.swing = a_t.swing;
			s.blade = a_t.blade;
			s.hand = a_t.hand;
			s.measured = std::string_view(a_t.how) == "measured";
			s.by = a_t.attacker;
			s.with = a_t.weapon;
			s.sure = touch != Magic::kNone;
			const char* how = a_t.how;
			if (Settings::Get().debugLog)
				logger::info("blow ({}) by {}{}: {}{}{}, {:.1f} points by {} (hurt {:.2f}; {:.0f} of {:.0f} health left), place {}, swing {}", a_t.source, attacker ? attacker->GetDisplayFullName() : "?", other ? std::format(" on {}", player->GetDisplayFullName()) : "",
					Rules::kNames[kind].en, a_t.power ? ", power" : "", a_t.crit ? ", critical" : "", points, said, s.blow.hurt, now, full, s.placed ? "told" : "not told", how);
			const auto was = Scars::Newest();
			Scars::Take(s);
			{
				Prune();
				const auto made = Scars::Newest() != was && Scars::Reached(s.who, Scars::Newest()) ? Scars::Newest() : 0u;
				g_blows.push_back({ a_t.attacker, a_t.victim, made, Clock::now() });
				for (auto it = g_waiting.begin(); it != g_waiting.end();)
					if (it->by == a_t.attacker && it->on == a_t.victim) {
						Carry(it->s, made);
						it = g_waiting.erase(it);
					} else
						++it;
			}
			// its element, where it struck: only if the skin was reached
			if (const auto made = Scars::Newest(); touch != Magic::kNone && made != was && Settings::Get().magic) {
				Scars::Spell e;
				e.who = s.who;
				e.cast.family = touch;
				e.cast.hurt = (std::max)(0.08f, s.blow.hurt * 0.7f);
				e.cast.left = s.blow.left;
				e.toward = s.toward;
				e.onto = made;
				Scars::Cast(e);
			}
		}

		void OnCIF(const std::string, const CIF_API::Interface_V1::RuntimeHitContext a_ctx)
		{
			using F = CIF_API::Interface_V1::Filter;
			if (!Settings::Get().hits || !Wanted(RE::TESForm::LookupByID<RE::Actor>(a_ctx.victimFormID), a_ctx.attackerFormID))
				return;
			if (a_ctx.weaponType == F::WeaponType::kMagic || (a_ctx.magicItemFormID && !a_ctx.weaponFormID))
			{
				// a spell: only its place is kept, for the effect that comes with it (SpellSink)
				if (a_ctx.hitPosition.x != 0.0f || a_ctx.hitPosition.y != 0.0f || a_ctx.hitPosition.z != 0.0f) {
					std::scoped_lock l(g_spellLock);
					g_spellOn = a_ctx.victimFormID;
					g_spellAt = a_ctx.hitPosition;
					g_spellIn = a_ctx.hitDirection;
					g_spellWhen = std::chrono::steady_clock::now();
				}
				return;
			}
			if (a_ctx.blocked != F::BlockedFilter::kNo && a_ctx.blocked != F::BlockedFilter::kAny)
				return;
			Told t;
			t.victim = a_ctx.victimFormID;
			t.attacker = a_ctx.attackerFormID;
			t.weapon = a_ctx.weaponFormID;
			t.at = a_ctx.hitPosition;
			t.in = a_ctx.hitDirection;
			t.power = a_ctx.attack == F::AttackFilter::kPower;
			t.crit = a_ctx.criticalAttack == F::CriticalAttackFilter::kYes;
			t.arrow = a_ctx.weaponType == F::WeaponType::kRanged && a_ctx.projectileFormID != 0;
			t.left = a_ctx.source == F::SourceFilter::kLeftHand || LeftAttack(RE::TESForm::LookupByID<RE::Actor>(a_ctx.attackerFormID));
			t.damage = a_ctx.percentDamage;
			t.source = "CIF";
			if (auto* attacker = RE::TESForm::LookupByID<RE::Actor>(t.attacker); attacker && !t.arrow)
				t.swing = SwingOf(attacker, t.left, t.at, t.in, t.blade, t.hand, t.how);
			SKSE::GetTaskInterface()->AddTask([t]() { Land(t); });
		}

		// which scar an effect leaves, asked once each
		int FamilyOf(RE::EffectSetting* a_effect)
		{
			static std::mutex                          lock;
			static std::unordered_map<RE::FormID, int> known;
			std::scoped_lock                           l(lock);
			auto [it, fresh] = known.try_emplace(a_effect->GetFormID(), Magic::kNone);
			if (fresh) {
				std::string words;
				a_effect->ForEachKeyword([&](RE::BGSKeyword* a_kw) {
					const char* id = a_kw ? a_kw->GetFormEditorID() : nullptr;
					words += std::string(id ? id : "") + " ";
					return RE::BSContainer::ForEachResult::kContinue;
				});
				const auto* file = a_effect->GetFile(0);
				const char* name = a_effect->GetFullName();
				it->second = Magic::Of(static_cast<int>(a_effect->data.resistVariable), name ? name : "", words, file ? file->GetFilename() : "");
				if (Settings::Get().debugLog)
					logger::info("spell effect '{}' of {} [{}]: {}", name ? name : "", file ? file->GetFilename() : "?", words, it->second < 0 ? "no scar" : Magic::kInfo[it->second].en);
			}
			return it->second;
		}

		class SpellSink : public RE::BSTEventSink<RE::TESMagicEffectApplyEvent>
		{
		public:
			static SpellSink* Get()
			{
				static SpellSink s;
				return &s;
			}
			RE::BSEventNotifyControl ProcessEvent(const RE::TESMagicEffectApplyEvent* a_event, RE::BSTEventSource<RE::TESMagicEffectApplyEvent>*) override
			{
				if (!a_event || !a_event->target || !Settings::Get().magic)
					return RE::BSEventNotifyControl::kContinue;
				auto* effect = RE::TESForm::LookupByID<RE::EffectSetting>(a_event->magicEffect);
				if (!effect || !effect->IsHostile() || (effect->data.primaryAV != RE::ActorValue::kHealth && effect->data.secondaryAV != RE::ActorValue::kHealth))
					return RE::BSEventNotifyControl::kContinue;
				if (a_event->caster && a_event->caster.get() == a_event->target.get())
					return RE::BSEventNotifyControl::kContinue;  // what they do to themself
				const auto on = a_event->target->GetFormID();
				if (on != 0x14 && !Wanted(a_event->target->As<RE::Actor>(), a_event->caster ? a_event->caster->GetFormID() : 0))
					return RE::BSEventNotifyControl::kContinue;
				const int family = FamilyOf(effect);
				if (family < 0)
					return RE::BSEventNotifyControl::kContinue;
				const auto what = a_event->magicEffect, by = a_event->caster ? a_event->caster->GetFormID() : RE::FormID{ 0 };
				SKSE::GetTaskInterface()->AddTask([what, by, family, on]() { Burn(what, by, family, on); });
				return RE::BSEventNotifyControl::kContinue;
			}

		private:
			static void Burn(RE::FormID a_what, RE::FormID a_by, int a_family, RE::FormID a_on)  // main thread
			{
				auto* player = RE::TESForm::LookupByID<RE::Actor>(a_on);  // the one it struck
				auto* effect = RE::TESForm::LookupByID<RE::EffectSetting>(a_what);
				auto* caster = RE::TESForm::LookupByID<RE::Actor>(a_by);
				if (!player || !effect || !player->Is3DLoaded() || (player->IsDead() && a_on == 0x14) || (a_on != 0x14 && !Scars::Known(a_on)))
					return;
				Scars::Spell s;
				s.cast.family = a_family;
				s.by = a_by;
				s.with = a_what;
				s.who = a_on == 0x14 ? 0 : a_on;
				float force = 0.0f;
				bool  borne = false;  // by a weapon: its enchantment, or a poison on it
				if (auto* list = player->AsMagicTarget()->GetActiveEffectList())
					for (auto* e : *list)
						if (e && e->GetBaseObject() == effect) {
							if (e->spell && (e->spell->GetSpellType() == RE::MagicSystem::SpellType::kEnchantment || e->spell->GetSpellType() == RE::MagicSystem::SpellType::kPoison) &&
								(!e->caster || e->caster.get().get() == caster))
								borne = true;
							const float lasts = e->effect ? static_cast<float>(e->effect->effectItem.duration) : e->duration;
							const float m = std::fabs(e->magnitude) > 0.0f ? std::fabs(e->magnitude) : e->effect ? std::fabs(e->effect->effectItem.magnitude) : 0.0f;
							force = (std::max)(force, m * std::sqrt(std::clamp(lasts, 1.0f, 12.0f)));
							if (e->effect)
								s.cast.area = (std::max)(s.cast.area, static_cast<float>(e->effect->effectItem.area) * 21.33f);  // told in feet
						}
				if (!std::isfinite(force) || force <= 0.0f)
					force = 15.0f;  // already over
				const auto radius = [](RE::BGSExplosion* x) { return x && std::isfinite(x->data.radius) ? x->data.radius : 0.0f; };
				s.cast.area = (std::max)(s.cast.area, radius(effect->data.explosion));
				using P = RE::BGSProjectileData::Type;
				if (auto* p = effect->data.projectileBase) {
					s.cast.area = (std::max)(s.cast.area, radius(p->data.explosionType));
					const bool stream = p->data.types.any(P::kCone, P::kFlamethrower);
					s.cast.breath = stream && (force >= 40.0f || s.cast.area >= 150.0f);
				}
				s.cast.dragon = caster && caster->HasKeywordString("ActorTypeDragon");
				s.cast.breath = s.cast.breath || s.cast.dragon;
				auto*       values = player->AsActorValueOwner();
				const float full = (std::max)(1.0f, values->GetPermanentActorValue(RE::ActorValue::kHealth));
				s.cast.hurt = Rules::Hurt(force, full);
				s.cast.left = std::clamp(values->GetActorValue(RE::ActorValue::kHealth) / full, 0.0f, 1.0f);
				RE::NiPoint3 toward = caster ? caster->GetPosition() - player->GetPosition() : RE::NiPoint3(0, 0, 0);
				toward.z *= 0.3f;
				if (toward.Length() < 1.0f) {
					const float h = player->GetAngleZ();
					toward = RE::NiPoint3(std::sin(h), std::cos(h), 0.0f);
				}
				toward.Unitize();
				s.toward = toward;
				{
					std::scoped_lock l(g_spellLock);
					if (std::chrono::steady_clock::now() - g_spellWhen < 350ms && g_spellOn == a_on) {
						s.at = g_spellAt;
						s.placed = std::isfinite(s.at.x + s.at.y + s.at.z);
					}
				}
				if (borne && Settings::Get().hits) {  // onto its blow's wound: the blow came already, or will
					Prune();
					for (auto it = g_blows.rbegin(); it != g_blows.rend(); ++it)
						if (it->by == a_by && it->on == a_on)
							return Carry(s, it->made);
					g_waiting.push_back({ s, a_by, a_on, Clock::now() });
					return;
				}
				Scars::Cast(s);
			}
		};

		class HitSink : public RE::BSTEventSink<RE::TESHitEvent>
		{
		public:
			static HitSink* Get()
			{
				static HitSink s;
				return &s;
			}
			RE::BSEventNotifyControl ProcessEvent(const RE::TESHitEvent* a_event, RE::BSTEventSource<RE::TESHitEvent>*) override
			{
				if (g_cif || !a_event || !a_event->target || !Settings::Get().hits || !Wanted(a_event->target->As<RE::Actor>(), a_event->cause ? a_event->cause->GetFormID() : 0))
					return RE::BSEventNotifyControl::kContinue;
				auto* weapon = RE::TESForm::LookupByID<RE::TESObjectWEAP>(a_event->source);
				auto* proj = a_event->projectile ? RE::TESForm::LookupByID<RE::BGSProjectile>(a_event->projectile) : nullptr;
				if ((proj ? !proj->IsArrow() : !weapon) || a_event->flags.any(RE::TESHitEvent::Flag::kHitBlocked))
					return RE::BSEventNotifyControl::kContinue;  // a spell, a trap, a parry
				Told t;
				t.attacker = a_event->cause ? a_event->cause->GetFormID() : RE::FormID{ 0 };
				t.victim = a_event->target->GetFormID();
				t.weapon = a_event->source;
				t.power = a_event->flags.any(RE::TESHitEvent::Flag::kPowerAttack);
				t.arrow = proj != nullptr;
				t.source = "game";
				SKSE::GetTaskInterface()->AddTask([t]() mutable {
					auto* attacker = RE::TESForm::LookupByID<RE::Actor>(t.attacker);
					t.left = LeftAttack(attacker);
					if (auto* player = RE::TESForm::LookupByID<RE::Actor>(t.victim); attacker && player && !t.arrow)
						t.swing = SwingOf(attacker, t.left, player->GetPosition() + RE::NiPoint3(0, 0, 80), player->GetPosition() - attacker->GetPosition(), t.blade, t.hand, t.how);
					Land(t);
				});
				return RE::BSEventNotifyControl::kContinue;
			}
		};
	}

	void Connect()
	{
		g_cif = static_cast<CIF_API::Interface_V1*>(CIF_API::GetAPI(CIF_API::InterfaceVersion::V2));
		if (g_cif) {
			g_cif->RegisterPostHitCallback("ProceduralCombatScarsENB", 0, OnCIF);
			logger::info("blows: from Core Impact Framework {}", g_cif->GetVersion().string("."));
		} else {
			logger::info("blows: from the game (Core Impact Framework not found: places are less exact)");
		}
		if (auto* events = RE::ScriptEventSourceHolder::GetSingleton()) {
			events->AddEventSink<RE::TESHitEvent>(HitSink::Get());
			events->AddEventSink<RE::TESMagicEffectApplyEvent>(SpellSink::Get());
		}
	}
}
