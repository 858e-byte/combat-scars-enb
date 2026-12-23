// Procedural Combat Scars - care: potions, bandages, balms, with the objects the game already has
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// No plugin, nothing taken from another mod: the objects are only recognised, by the list of ProceduralCombatScars_Care.ini. Those of
// a mod that is not installed are passed over.
#include "Care.h"

#include "Scars.h"
#include "Settings.h"

#include <fstream>
#include <map>
#include <mutex>
#include <set>

namespace PCS::Care
{
	namespace
	{
		struct Known
		{
			RE::TESBoundObject* form = nullptr;
			bool                balm = false;
			float               power = 1;
			bool                own = false;  // 0.9.34, our add-on's: given back when there is nothing to treat
		};
		constexpr char            kOwnPlugin[] = "ProceduralCombatScars - Care.esp";  // 0.9.34: optional (care\gen)
		std::set<RE::FormID>      g_soothing;  // 0.9.36: [Alchemy]: mixed with one another only, they give a balm too
		std::set<RE::FormID>      g_tools;                                              // 0.9.34: scissors: chosen, they ask which bandage to take off
		std::vector<Known> g_known;  // in the order of the file: the first carried is the first used

		std::mutex          g_lock;
		std::vector<Object> g_carried;

		const char* T(const char* a_en, const char* a_fr) { return Scars::French() ? a_fr : a_en; }
		void        Tell(const std::string& a_text) { RE::SendHUDMessage::ShowHUDMessage(a_text.c_str()); }

		std::string Trim(std::string s)
		{
			const auto a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
			return a == s.npos ? "" : s.substr(a, b - a + 1);
		}

		// 0.9.11: "Plugin|0xID x3" -> the object and how many
		std::pair<RE::TESForm*, int> FormAndCount(const std::string& a_text)
		{
			const std::string t = Trim(a_text);
			const auto        bar = t.find('|');
			if (bar == t.npos)
				return { nullptr, 0 };
			const auto id = static_cast<RE::FormID>(std::strtoul(t.c_str() + bar + 1, nullptr, 0));
			int        n = 1;
			if (const auto x = t.find_last_of("xX"); x != t.npos && x > bar + 3 && t.find("0x", x - 1) != x - 1)
				n = (std::max)(1, static_cast<int>(std::strtol(t.c_str() + x + 1, nullptr, 10)));
			auto* data = RE::TESDataHandler::GetSingleton();
			return { data ? data->LookupForm(id, Trim(t.substr(0, bar))) : nullptr, n };
		}

		// 0.9.11: a recipe made while the game runs (no plugin): "made x2 @ bench keyword : needed x1, needed x2". It makes an object
		// the game has, so nothing of it needs to be in a save; made again at each start
		bool AddRecipe(const std::string& a_line)
		{
			const auto at = a_line.find('@'), colon = a_line.find(':', at == a_line.npos ? 0 : at);
			if (at == a_line.npos || colon == a_line.npos)
				return false;
			const auto [made, count] = FormAndCount(a_line.substr(0, at));
			const auto [bench, one] = FormAndCount(a_line.substr(at + 1, colon - at - 1));
			auto* object = made ? made->As<RE::TESBoundObject>() : nullptr;
			auto* keyword = bench ? bench->As<RE::BGSKeyword>() : nullptr;
			auto* factory = RE::IFormFactory::GetConcreteFormFactoryByType<RE::BGSConstructibleObject>();
			if (!object || !keyword || !factory)
				return false;
			std::vector<std::pair<RE::TESBoundObject*, int>> needs;
			for (std::size_t from = colon + 1; from <= a_line.size();) {
				const auto comma = (std::min)(a_line.find(',', from), a_line.size());
				const auto [what, n] = FormAndCount(a_line.substr(from, comma - from));
				auto* thing = what ? what->As<RE::TESBoundObject>() : nullptr;
				if (!thing)
					return false;
				needs.emplace_back(thing, n);
				from = comma + 1;
			}
			auto* recipe = factory->Create();
			if (!recipe || needs.empty())
				return false;
			recipe->createdItem = object;
			recipe->data.numConstructed = static_cast<std::uint16_t>(count);
			recipe->benchKeyword = keyword;
			for (auto& [thing, n] : needs)
				recipe->requiredItems.AddObjectToContainer(thing, n, nullptr);
			RE::TESDataHandler::GetSingleton()->GetFormArray<RE::BGSConstructibleObject>().push_back(recipe);
			return true;
		}

		// 0.9.11: what merchants sell, put in their chests (their base containers, in memory: filled again at each restock, kept in no save)
		int AddToMerchants(const std::vector<std::string>& a_lines)
		{
			auto* data = RE::TESDataHandler::GetSingleton();
			if (!data || a_lines.empty())
				return 0;
			const auto kw = [&](RE::FormID a_id) { return data->LookupForm(a_id, "Skyrim.esm"); };
			auto *ingredient = kw(0x8CDEB), *potion = kw(0x8CDEC), *food = kw(0x8CDEA), *weapon = kw(0x8F958), *armour = kw(0x8F959);
			std::set<RE::TESObjectCONT*> done[3];
			int                          added = 0;
			for (auto* faction : data->GetFormArray<RE::TESFaction>()) {
				if (!faction || !faction->IsVendor() || !faction->vendorData.merchantContainer)
					continue;
				auto* base = faction->vendorData.merchantContainer->GetBaseObject();
				auto* chest = base ? base->As<RE::TESObjectCONT>() : nullptr;
				if (!chest)
					continue;
				auto*      list = faction->vendorData.vendorSellBuyList;
				const auto has = [&](RE::TESForm* a_k) { return list && a_k && list->HasForm(a_k); };
				const bool all = !list || faction->vendorData.vendorValues.notBuySell;
				// 0 general goods, 1 apothecary, 2 innkeeper
				const int kind = all ? 0 : has(ingredient) && has(potion) ? 1 : has(food) && !has(weapon) && !has(armour) ? 2 : -1;
				if (kind < 0 || !done[kind].insert(chest).second)
					continue;
				for (auto& l : a_lines) {
					const auto at = l.find('@');
					if (at == l.npos)
						continue;
					const auto who = Trim(l.substr(at + 1));
					if (!(who == "all" || (who == "general" && kind == 0) || (who == "apothecary" && kind == 1) || (who == "inn" && kind == 2)))
						continue;
					const auto [what, n] = FormAndCount(l.substr(0, at));
					if (auto* thing = what ? what->As<RE::TESBoundObject>() : nullptr) {
						chest->AddObjectToContainer(thing, n, nullptr);
						++added;
					}
				}
			}
			return added;
		}

		void Read()
		{
			std::ifstream in("Data\\SKSE\\Plugins\\ProceduralCombatScarsENB_Care.ini");
			auto*         data = RE::TESDataHandler::GetSingleton();
			std::string   line;
			int           section = -1, absent = 0, recipes = 0, bad = 0;
			std::vector<std::string> sold;
			while (data && std::getline(in, line)) {
				if (line.starts_with("\xEF\xBB\xBF"))
					line.erase(0, 3);
				line = Trim(line.substr(0, line.find(';')));
				if (line.empty())
					continue;
				if (line[0] == '[') {
					section = line == "[Bandages]" ? 0 : line == "[Balms]" ? 1 : line == "[Recipes]" ? 2 : line == "[Merchants]" ? 3 : line == "[Scissors]" ? 4 : line == "[Alchemy]" ? 5 : -1;
					continue;
				}
				if (section == 2) {
					(AddRecipe(line) ? recipes : bad)++;
					continue;
				}
				if (section == 3) {
					sold.push_back(line);
					continue;
				}
				const auto bar = line.find('|'), eq = line.find('=');
				if (section < 0 || bar == line.npos || (eq != line.npos && eq < bar))
					continue;
				const auto  file = Trim(line.substr(0, bar));
				const auto  id = static_cast<RE::FormID>(std::strtoul(line.c_str() + bar + 1, nullptr, 0));
				const float power = eq == line.npos ? 0.0f : std::strtof(line.c_str() + eq + 1, nullptr);
				auto*       form = data->LookupForm(id, file);
				auto*       object = form ? form->As<RE::TESBoundObject>() : nullptr;
				if (!object) {
					++absent;
					continue;
				}
				if (section == 5) {
					g_soothing.insert(object->GetFormID());
					continue;
				}
				if (section == 4) {
					g_tools.insert(object->GetFormID());
					continue;
				}
				g_known.push_back({ object, section == 1, std::isfinite(power) && power > 0.0f ? std::clamp(power, 0.05f, 3.0f) : section ? 0.25f : 1.0f, file == kOwnPlugin });
			}
			logger::info("care: {} object(s) known, {} not in this game", g_known.size(), absent);
			logger::info("care: {} recipe(s) made ({} not understood or not in this game), {} object(s) put in merchants' chests", recipes, bad, AddToMerchants(sold));
		}

		void Count()  // main thread
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player)
				return;
			const auto          all = player->GetInventoryCounts([](RE::TESBoundObject& o) { return std::ranges::any_of(g_known, [&](const Known& k) { return k.form == &o; }); });
			std::vector<Object> list;
			for (auto& k : g_known)
				if (const auto it = all.find(k.form); it != all.end() && it->second > 0)
					list.push_back({ k.form->GetName(), k.balm, k.power, it->second });
			std::scoped_lock l(g_lock);
			g_carried = std::move(list);
		}

		const Known* First(bool a_balm)  // the first carried
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player)
				return nullptr;
			const auto all = player->GetInventoryCounts([](RE::TESBoundObject& o) { return std::ranges::any_of(g_known, [&](const Known& k) { return k.form == &o; }); });
			for (auto& k : g_known)
				if (k.balm == a_balm)
					if (const auto it = all.find(k.form); it != all.end() && it->second > 0)
						return &k;
			return nullptr;
		}

		void Say(int a_done, bool a_balm, const char* a_with)
		{
			Tell(std::format("{} ({})", a_done == 2 ? T("The mark is gone", "La marque a disparu") : a_balm ? T("The mark fades a little", "La marque s'atténue") : T("Wound bandaged", "Plaie bandée"), a_with));
		}

		// 0.9.34: our own objects, in French when the game is (an ESL has one language)
		void Translate()
		{
			auto* data = RE::TESDataHandler::GetSingleton();
			if (!data || !Scars::French() || !data->LookupModByName(kOwnPlugin))
				return;
			constexpr std::pair<RE::FormID, const char*> texts[]{
				{ 0x800, "Se met sur une plaie ouverte ou une croûte : elle guérit deux fois plus vite, et une plaie ouverte fait moins mal." },
				{ 0x801, "Se met sur une plaie ouverte ou une croûte : elle guérit trois fois plus vite, et une plaie ouverte fait moins mal." },
				{ 0x802, "Se met sur une croûte ou une cicatrice, jamais sur une plaie ouverte : la marque s'atténue. Une fois par demi-journée." },
				{ 0x803, "Se met sur une croûte ou une cicatrice, jamais sur une plaie ouverte : la marque s'atténue beaucoup. Une fois par demi-journée." },
				{ 0x804, "Bandage" }, { 0x805, "Bandage au miel" }, { 0x806, "Baume cicatrisant" }, { 0x807, "Baume cicatrisant puissant" }, { 0x808, "Ciseaux à bandages" }
			};
			for (auto& [id, text] : texts) {
				auto* form = data->LookupForm(id, kOwnPlugin);
				if (auto* effect = form ? form->As<RE::EffectSetting>() : nullptr)
					effect->magicItemDescription = text;
				else if (auto* name = form ? form->As<RE::TESFullName>() : nullptr)
					name->fullName = text;
			}
		}

		void GiveBack(const Known& a_what)
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player)
				return;
			player->AddObjectToContainer(a_what.form, nullptr, 1, nullptr);
			RE::SendUIMessage::SendInventoryUpdateMessage(player, a_what.form);
		}

		std::vector<Scars::View> Wrapped()  // the worst first
		{
			auto v = Scars::List();
			std::erase_if(v, [](const Scars::View& w) { return !w.unwrap; });
			std::ranges::stable_sort(v, [](const Scars::View& a, const Scars::View& b) { return a.age < 1.0f != b.age < 1.0f ? a.age < 1.0f : a.level > b.level; });
			return v;
		}

		std::string Named(const Scars::View& w)  // "Left arm: serious, open"
		{
			constexpr const char* en[]{ "Body", "Head", "arm", "hand", "Torso", "Back", "leg", "foot" };
			constexpr const char* fr[]{ "Corps", "Tête", "Bras", "Main", "Torse", "Dos", "Jambe", "Pied" };
			constexpr const char* levelsEn[]{ "light", "serious", "deep" };
			constexpr const char* levelsFr[]{ "légère", "sérieuse", "profonde" };
			const int             p = std::clamp(w.part, 0, 7);
			const bool            sided = p == Rules::kArms || p == Rules::kHands || p == Rules::kLegs || p == Rules::kFeet, open = w.age < 1.0f;
			const auto            level = (std::min)(w.level, 2u);
			if (Scars::French())
				return std::format("{}{} : {}, {}", fr[p], !sided ? "" : w.side == 1 ? " gauche" : p == Rules::kHands || p == Rules::kLegs ? " droite" : " droit", levelsFr[level], open ? "ouverte" : "croûte");
			return std::format("{}{}: {}, {}", !sided ? "" : w.side == 1 ? "Left " : "Right ", en[p], levelsEn[level], open ? "open" : "scab");
		}

		constexpr std::uint32_t kMore = 0xFFFFFFFF;
		void                    AskUnwrap(std::size_t a_from);

		class UnwrapBox : public RE::IMessageBoxCallback
		{
		public:
			UnwrapBox(std::vector<std::uint32_t> a_ids, std::size_t a_next) :
				ids(std::move(a_ids)), next(a_next) {}
			void Run(std::uint8_t a_button) override
			{
				if (a_button < ids.size() && ids[a_button] == kMore)
					SKSE::GetTaskInterface()->AddTask([from = next]() { AskUnwrap(from); });
				else if (a_button < ids.size())
					SKSE::GetTaskInterface()->AddTask([id = ids[a_button]]() { Unwrap(id); });
			}
			std::vector<std::uint32_t> ids;  // 0: all; kMore: the next page; the last button, to leave them, has none
			std::size_t                next;
		};

		bool Busy()
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player || player->IsDead())
				return true;
			if (!player->IsInCombat())
				return false;
			Tell(T("Not in a fight", "Pas en plein combat"));
			return true;
		}

		bool Use(std::uint32_t a_mark, bool a_balm)
		{
			const auto* with = First(a_balm);
			if (!with || !a_mark)
				return false;
			const int done = Scars::Treat(a_mark, a_balm, with->power);
			if (!done)
				return false;
			RE::PlayerCharacter::GetSingleton()->RemoveItem(with->form, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
			RE::PlaySound(a_balm ? "ITMPotionUse" : "ITMClothingUpSD");
			Say(done, a_balm, with->form->GetName());
			Count();
			return true;
		}

		// a healing potion, a healing spell, a follower's: all come as an effect that gives health back
		class HealSink : public RE::BSTEventSink<RE::TESMagicEffectApplyEvent>
		{
		public:
			static HealSink* Get()
			{
				static HealSink s;
				return &s;
			}
			RE::BSEventNotifyControl ProcessEvent(const RE::TESMagicEffectApplyEvent* a_event, RE::BSTEventSource<RE::TESMagicEffectApplyEvent>*) override
			{
				if (!a_event || !a_event->target || !a_event->target->IsPlayerRef() || !Settings::Get().potions)
					return RE::BSEventNotifyControl::kContinue;
				auto* effect = RE::TESForm::LookupByID<RE::EffectSetting>(a_event->magicEffect);
				using E = RE::EffectArchetypes::ArchetypeID;
				if (effect && effect->data.archetype == E::kCurePoison) {  // 0.9.26: an antidote: on the poison in the wounds
					SKSE::GetTaskInterface()->AddTask([]() {
						static std::chrono::steady_clock::time_point last{};
						const auto                                   now = std::chrono::steady_clock::now();
						if (now - last < 1500ms)
							return;
						last = now;
						if (Scars::Antidote() > 0)
							Tell(T("The poison leaves your wounds", "Le poison quitte tes plaies"));
					});
					return RE::BSEventNotifyControl::kContinue;
				}
				if (!effect || effect->IsHostile() || effect->IsDetrimental() || effect->data.primaryAV != RE::ActorValue::kHealth || effect->data.archetype != E::kValueModifier)
					return RE::BSEventNotifyControl::kContinue;
				SKSE::GetTaskInterface()->AddTask([what = a_event->magicEffect]() {
					static std::chrono::steady_clock::time_point last{};
					const auto                                   now = std::chrono::steady_clock::now();
					if (now - last < 1500ms)
						return;  // a spell held on comes many times a second
					last = now;
					auto* player = RE::PlayerCharacter::GetSingleton();
					float points = 25.0f;  // already over: an ordinary one
					if (auto* list = player ? player->AsMagicTarget()->GetActiveEffectList() : nullptr)
						for (auto* e : *list)
							if (e && e->GetBaseObject() && e->GetBaseObject()->GetFormID() == what && std::isfinite(e->magnitude))
								points = (std::max)(points, std::fabs(e->magnitude) * std::clamp(e->duration, 1.0f, 10.0f));
					Scars::Close(points);
				});
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		// 0.9.35: why a balm does nothing now, and what to do instead
		std::string NoBalm(bool a_back)
		{
			bool open = false, today = false, kept = false;
			for (auto& w : Scars::List()) {
				open = open || w.balm == Rules::No::kOpen;
				today = today || w.balm == Rules::No::kToday;
				kept = kept || w.balm == Rules::No::kKept;
			}
			std::string s = today ? T("Balm already used today: wait half a day", "Baume déjà mis aujourd'hui : attends une demi-journée") :
			                open  ? T("The wound is still open: bandage it. Balm works once it is a scab", "La plaie est encore ouverte : bande-la. Le baume sert une fois la croûte formée") :
			                kept  ? T("These scars are kept for life: no balm", "Ces cicatrices sont gardées à vie : pas de baume") :
			                        T("No scab or scar to treat", "Aucune croûte ni cicatrice à soigner");
			return a_back ? s + T(" (balm kept)", " (baume gardé)") : s;
		}

		// what was just eaten or drunk, and is gone from the bag already: on the worst wound. Told twice (the menu, the game): once only
		void Taken(RE::FormID a_what)
		{
			static RE::FormID                            was = 0;
			static std::chrono::steady_clock::time_point when{};
			const auto                                   now = std::chrono::steady_clock::now();
			if (a_what == was && now - when < 400ms)
				return;
			was = a_what;
			when = now;
			const auto it = std::ranges::find_if(g_known, [&](const Known& k) { return k.form->GetFormID() == a_what; });
			if (it == g_known.end())
				return;
			if (it->own && Busy())
				return GiveBack(*it);
			if (const int done = Scars::Treat(Scars::Worst(it->balm), it->balm, it->power)) {
				Say(done, it->balm, it->form->GetName());
				return;
			}
			// 0.9.11: said, not silent (0.9.10's test: honey eaten on open wounds, nothing seen, nothing in the log)
			logger::info("care: {} eaten, nothing it can treat now", it->form->GetName());
			if (it->own)
				GiveBack(*it);
			if (!it->balm && !Wrapped().empty())
				return ChooseUnwrap();
			Tell(it->balm ? NoBalm(it->own) : T("No wound to bandage", "Aucune plaie à bander"));
		}

		// a bandage chosen in the inventory: the game does nothing with such an object, we put it on
		void Chosen(RE::FormID a_what)
		{
			if (g_tools.contains(a_what))
				return ChooseUnwrap();
			const auto it = std::ranges::find_if(g_known, [&](const Known& k) { return k.form->GetFormID() == a_what; });
			auto*      player = RE::PlayerCharacter::GetSingleton();
			if (it == g_known.end() || !player || Busy())
				return;
			const auto mark = Scars::Worst(it->balm);
			const int  done = mark ? Scars::Treat(mark, it->balm, it->power) : 0;
			if (!done && !it->balm && !Wrapped().empty())
				return ChooseUnwrap();  // 0.9.34: all bandaged already: one to take off?
			if (!done)
				return Tell(it->balm ? NoBalm(false) : T("No wound to bandage", "Aucune plaie à bander"));
			player->RemoveItem(it->form, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
			RE::PlaySound("ITMClothingUpSD");
			Say(done, it->balm, it->form->GetName());
			RE::SendUIMessage::SendInventoryUpdateMessage(player, it->form);
		}

		// the inventory tells the game which line was chosen ("ItemSelect"): mouse, keyboard and gamepad alike, SkyUI or not
		using Told = RE::FxDelegateHandler::CallbackFn;
		Told* g_select = nullptr;
		void  OnSelect(const RE::FxDelegateArgs& a_args)
		{
			RE::FormID what = 0;
			bool       eaten = false;
			if (auto* menu = static_cast<RE::InventoryMenu*>(a_args.GetHandler()); menu && Settings::Get().fromBag) {
				auto* list = menu->GetRuntimeData().itemList;
				auto* item = list ? list->GetSelectedItem() : nullptr;
				auto* object = item && item->data.objDesc ? item->data.objDesc->object : nullptr;
				if (object && (g_tools.contains(object->GetFormID()) || std::ranges::any_of(g_known, [&](const Known& k) { return k.form == object; }))) {
					what = object->GetFormID();
					eaten = object->Is(RE::FormType::AlchemyItem) || object->Is(RE::FormType::Ingredient);
				}
			}
			if (g_select)
				g_select(a_args);
			if (what)
				SKSE::GetTaskInterface()->AddTask([what, eaten]() { eaten ? Taken(what) : Chosen(what); });
		}
		struct Between : RE::FxDelegateHandler::CallbackProcessor
		{
			RE::FxDelegateHandler::CallbackProcessor* to = nullptr;
			void                                      Process(const RE::GString& a_name, Told* a_fn) override
			{
				if (std::string_view(a_name.c_str()) == "ItemSelect" && a_fn != OnSelect) {
					g_select = a_fn;
					a_fn = OnSelect;
				}
				to->Process(a_name, a_fn);
			}
		};
		struct AcceptHook
		{
			static void thunk(RE::InventoryMenu* a_this, RE::FxDelegateHandler::CallbackProcessor* a_to)
			{
				Between b;
				b.to = a_to;
				func(a_this, &b);
			}
			static inline REL::Relocation<decltype(thunk)> func;
		};

		// a poultice drunk from elsewhere (favourites, a hotkey): a potion of the list, not a food
		class UseSink : public RE::BSTEventSink<RE::TESEquipEvent>
		{
		public:
			static UseSink* Get()
			{
				static UseSink s;
				return &s;
			}
			RE::BSEventNotifyControl ProcessEvent(const RE::TESEquipEvent* a_event, RE::BSTEventSource<RE::TESEquipEvent>*) override
			{
				if (!a_event || !a_event->equipped || !a_event->actor || !a_event->actor->IsPlayerRef())
					return RE::BSEventNotifyControl::kContinue;
				const auto it = std::ranges::find_if(g_known, [&](const Known& k) { return k.form->GetFormID() == a_event->baseObject; });
				auto*      drunk = it != g_known.end() ? it->form->As<RE::AlchemyItem>() : nullptr;
				if (!drunk || drunk->IsFood())
					return RE::BSEventNotifyControl::kContinue;
				SKSE::GetTaskInterface()->AddTask([what = a_event->baseObject]() { Taken(what); });
				return RE::BSEventNotifyControl::kContinue;
			}
		};
	}

	namespace
	{
		// 0.9.36: at an alchemy table, the soothing plants mixed with one another only: a Healing Balm besides the potion; three of them: the
		// strong one. Read from what leaves the bag and what comes in it while the table is open: no hook, no recipe list to fight over
		class BrewSink : public RE::BSTEventSink<RE::TESContainerChangedEvent>
		{
		public:
			static BrewSink* Get()
			{
				static BrewSink s;
				return &s;
			}
			RE::BSEventNotifyControl ProcessEvent(const RE::TESContainerChangedEvent* a_event, RE::BSTEventSource<RE::TESContainerChangedEvent>*) override
			{
				if (!a_event || (a_event->oldContainer != 0x14 && a_event->newContainer != 0x14) || (a_event->oldContainer && a_event->newContainer))
					return RE::BSEventNotifyControl::kContinue;
				auto* ui = RE::UI::GetSingleton();
				if (!ui || !ui->IsMenuOpen(RE::CraftingMenu::MENU_NAME))
					return RE::BSEventNotifyControl::kContinue;
				const auto* what = RE::TESForm::LookupByID(a_event->baseObj);
				const int   n = std::abs(a_event->itemCount);
				const bool  used = a_event->oldContainer == 0x14 && what && what->Is(RE::FormType::Ingredient);
				const bool  brewed = a_event->newContainer == 0x14 && what && what->Is(RE::FormType::AlchemyItem) && a_event->baseObj >= 0xFF000000;  // a potion of the player's own
				if (!used && !brewed)
					return RE::BSEventNotifyControl::kContinue;
				std::scoped_lock l(lock);
				if (used)
					mix[a_event->baseObj] += n;
				made = made || brewed;
				if (!std::exchange(asked, true))
					SKSE::GetTaskInterface()->AddTask([]() { Get()->Judge(); });
				return RE::BSEventNotifyControl::kContinue;
			}

		private:
			void Judge()  // main thread, after the whole mix was told
			{
				std::map<RE::FormID, int> m;
				bool                      ok = false;
				{
					std::scoped_lock l(lock);
					m.swap(mix);
					ok = std::exchange(made, false);
					asked = false;
				}
				if (!ok || m.size() < 2 || std::ranges::any_of(m, [](auto& x) { return !g_soothing.contains(x.first); }))
					return;
				auto* data = RE::TESDataHandler::GetSingleton();
				auto* player = RE::PlayerCharacter::GetSingleton();
				auto* form = data ? data->LookupForm(m.size() > 2 ? 0x807 : 0x806, kOwnPlugin) : nullptr;
				auto* balm = form ? form->As<RE::TESBoundObject>() : nullptr;
				if (!balm || !player)
					return;  // without the Care add-on there is no such object
				const int n = (std::max)(1, std::ranges::min_element(m, {}, [](auto& x) { return x.second; })->second);
				player->AddObjectToContainer(balm, nullptr, n, nullptr);
				logger::info("care: {} soothing ingredients mixed: {} x{}", m.size(), balm->GetName(), n);
				Tell(std::format("{}: {}{}", T("The mix also gives", "Le mélange donne aussi"), balm->GetName(), n > 1 ? std::format(" ({})", n) : ""));
			}
			std::mutex                lock;
			std::map<RE::FormID, int> mix;
			bool                      made = false, asked = false;
		};
	}

	void Others()
	{
		using Clock = std::chrono::steady_clock;
		static std::unordered_map<RE::FormID, Clock::time_point> next;
		auto* ui = RE::UI::GetSingleton();
		if (!Settings::Get().othersTreat || g_known.empty() || (ui && ui->GameIsPaused()))
			return;
		const auto now = Clock::now();
		const auto near_ = Scars::Wounded();
		if (next.size() > 256)
			next.clear();
		for (const auto id : near_) {
			auto* who = RE::TESForm::LookupByID<RE::Actor>(id);
			if (!who || !who->Is3DLoaded() || who->IsDead() || who->IsChild())
				continue;
			const auto [it, first] = next.try_emplace(id, now + 10s + std::chrono::seconds(id % 10));  // not all at the same time
			if (who->IsInCombat()) {
				it->second = now + 10s + std::chrono::seconds(id % 10);  // a moment to breathe after a fight
				continue;
			}
			if (first || now < it->second)
				continue;
			const auto* state = who->AsActorState();
			if (who->IsMoving() || state->IsWeaponDrawn() || state->GetSitSleepState() != RE::SIT_SLEEP_STATE::kNormal)
				continue;  // later, when they stand still
			it->second = now + 20s;
			const auto has = who->GetInventoryCounts([](RE::TESBoundObject& o) { return std::ranges::any_of(g_known, [&](const Known& k) { return k.form == &o; }); });
			for (const bool balm : { false, true }) {
				const auto mark = Scars::WorstOf(id, balm);
				const auto with = mark ? std::ranges::find_if(g_known, [&](const Known& k) {
					const auto f = has.find(k.form);
					return k.balm == balm && f != has.end() && f->second > 0;
				}) : g_known.end();
				if (with == g_known.end() || !Scars::TreatOther(id, mark, balm, with->power))
					continue;
				who->RemoveItem(with->form, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
				logger::info("care: {} ({:08X}) uses {} on scar {}", who->GetName(), id, with->form->GetName(), mark);
				if (who->IsPlayerTeammate())
					Tell(std::format("{} {}", who->GetName(), balm ? T("spreads a balm on a scar", "met du baume sur une marque") : T("bandages a wound", "bande une plaie")));
				return;  // one at a time
			}
		}
	}

	// 0.9.41: the player treats a follower's wound with what the player carries
	void TreatFollower(RE::FormID a_who, std::uint32_t a_mark, bool a_balm)
	{
		auto*       player = RE::PlayerCharacter::GetSingleton();
		auto*       who = RE::TESForm::LookupByID<RE::Actor>(a_who);
		const auto* with = First(a_balm);
		if (Busy() || !who || !player)
			return;
		if (!with) {
			Tell(a_balm ? T("No balm on you", "Pas de baume sur toi") : T("No bandage on you", "Pas de bandage sur toi"));
			return;
		}
		if (who->GetPosition().GetDistance(player->GetPosition()) > 400.0f) {
			Tell(std::format("{} {}", who->GetDisplayFullName(), T("is too far: come closer", "est trop loin : approche-toi")));
			return;
		}
		if (!Scars::TreatOther(a_who, a_mark, a_balm, with->power)) {
			Tell(T("Nothing to do on that one now", "Rien à faire sur celle-là pour l'instant"));
			return;
		}
		player->RemoveItem(with->form, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
		RE::PlaySound(a_balm ? "ITMPotionUse" : "ITMClothingUpSD");
		Tell(std::format("{} {} ({})", a_balm ? T("You spread a balm on", "Tu mets du baume sur") : T("You bandage", "Tu bandes"), who->GetDisplayFullName(), with->form->GetName()));
		logger::info("care: the player treats {:08X}'s scar {} with {}", a_who, a_mark, with->form->GetName());
		Count();
	}

	void Connect()
	{
		Read();
		Translate();
		REL::Relocation<std::uintptr_t> vtbl{ RE::InventoryMenu::VTABLE[0] };
		AcceptHook::func = vtbl.write_vfunc(0x1, AcceptHook::thunk);
		if (auto* events = RE::ScriptEventSourceHolder::GetSingleton()) {
			events->AddEventSink<RE::TESMagicEffectApplyEvent>(HealSink::Get());
			events->AddEventSink<RE::TESEquipEvent>(UseSink::Get());
			if (!g_soothing.empty())
				events->AddEventSink<RE::TESContainerChangedEvent>(BrewSink::Get());
		}
	}

	void Worst()
	{
		if (Busy())
			return;
		const auto wound = Scars::Worst(false), mark = Scars::Worst(true);
		if (Use(wound, false) || Use(mark, true))
			return;
		Tell(!wound && !mark ? T("Nothing to treat now", "Rien à soigner pour l'instant") : T("No bandage or balm for it (linen wrap, honey, troll fat...)", "Ni bandage ni baume (toile de lin, miel, graisse de troll...)"));
	}

	void Treat(std::uint32_t a_mark, bool a_balm)
	{
		if (!Busy() && !Use(a_mark, a_balm))
			Tell(a_balm ? T("No balm, or not on this one now", "Pas de baume, ou pas sur celle-ci maintenant") : T("No bandage, or not on this one now", "Pas de bandage, ou pas sur celle-ci maintenant"));
	}

	void Unwrap(std::uint32_t a_mark)
	{
		if (Busy())
			return;
		const int done = Scars::Unbandage(a_mark);
		if (!done)
			return Tell(T("No bandage to take off", "Aucun bandage à retirer"));
		RE::PlaySound("ITMClothingDownSD");
		Tell(done == 2 ? T("Bandage off: the wound is still open", "Bandage retiré : la plaie est encore ouverte") : T("Bandage off: it has closed to a scab", "Bandage retiré : la plaie a formé une croûte"));
	}

	namespace
	{
		// 0.9.43: the wounds are listed in the text, the buttons are their numbers (seen in game: eight long buttons in one line went past
		// both sides of the screen). Five to a page, the worst first
		void AskUnwrap(std::size_t a_from)
		{
			if (Busy())
				return;
			const auto list = Wrapped();
			if (list.empty())
				return Tell(T("No bandage to take off", "Aucun bandage à retirer"));
			constexpr std::size_t kPage = 5;
			if (a_from >= list.size())
				a_from = 0;
			const std::size_t          to = (std::min)(a_from + kPage, list.size());
			std::vector<std::uint32_t> ids;
			RE::BSTArray<RE::BSString> buttons;
			const auto                 add = [&](std::uint32_t a_id, const std::string& a_text) { ids.push_back(a_id); buttons.push_back(RE::BSString(a_text.c_str())); };
			std::string                text = T("Which bandage do you take off?\nA wound still open will hurt again.\n", "Quel bandage retirer ?\nUne plaie encore ouverte refera mal.\n");
			for (std::size_t i = a_from; i < to; ++i) {
				text += std::format("\n{}. {}{}", i + 1, Named(list[i]), list[i].soiled >= Rules::kFoul ? T(" (foul: change it)", " (sale : à changer)") : "");
				add(list[i].id, std::to_string(i + 1));
			}
			if (list.size() > kPage)
				add(kMore, T("More", "Suite"));
			if (list.size() > 1)
				add(0, T("All", "Tous"));
			buttons.push_back(RE::BSString(T("None", "Aucun")));
			RE::BSString                                 body(text.c_str());
			RE::BSTSmartPointer<RE::IMessageBoxCallback> then(new UnwrapBox(std::move(ids), to));
			RE::MessageBoxMenu::Create(body, then, 0, 0, 10, buttons);
		}
	}

	void ChooseUnwrap() { AskUnwrap(0); }

	void GiveForTest()
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player)
			return;
		for (const bool balm : { false, true })
			if (const auto it = std::ranges::find(g_known, balm, &Known::balm); it != g_known.end()) {
				player->AddObjectToContainer(it->form, nullptr, 2, nullptr);
				RE::SendUIMessage::SendInventoryUpdateMessage(player, it->form);
			}
		if (!g_tools.empty())
			if (auto* tool = RE::TESForm::LookupByID<RE::TESBoundObject>(*g_tools.rbegin()))
				player->AddObjectToContainer(tool, nullptr, 1, nullptr);
		SKSE::GetTaskInterface()->AddTask(Count);
	}

	std::vector<Object> Carried()
	{
		static std::atomic<std::int64_t> last{ 0 };
		const auto                       now = std::chrono::steady_clock::now().time_since_epoch() / 1s;
		if (last.exchange(now) != now)
			SKSE::GetTaskInterface()->AddTask(Count);
		std::scoped_lock l(g_lock);
		return g_carried;
	}
}
