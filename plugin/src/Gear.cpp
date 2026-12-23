// Procedural Combat Scars - an arm sling and splints (0.9.41). Our models (models\make_gear.py) are made in the axes of the bone they hang on:
// attached there as they are, as the roll in the hand (Roll.cpp). The sling fits the arm as the poses add-on holds it in the sling, standing
// still: walking, fighting, sitting, it is taken off (the arm would leave it)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Gear.h"

#include "GearRules.h"
#include "Roll.h"
#include "Settings.h"

#include <array>
#include <filesystem>
#include <set>

namespace PCS::Gear
{
	namespace
	{
		struct Worn
		{
			RE::NiPointer<RE::NiNode> node;   // ours, under the bone
			RE::NiAVObject*           bone = nullptr;
		};
		using All = std::array<std::array<Worn, 2>, GearRules::kPieces>;
		std::unordered_map<RE::FormID, All> g_worn;
		std::atomic<int>                    g_try{ 0 };  // 0.9.43: 0 none, 1 left, 2 right

		constexpr const char* kModels[GearRules::kPieces][2]{ { "PCS\\SlingL.nif", "PCS\\SlingR.nif" }, { "PCS\\SplintArmL.nif", "PCS\\SplintArmR.nif" },
			{ "PCS\\SplintLegL.nif", "PCS\\SplintLegR.nif" } };
		constexpr const char* kBones[GearRules::kPieces][2]{ { "NPC L Forearm [LLar]", "NPC R Forearm [RLar]" }, { "NPC L Forearm [LLar]", "NPC R Forearm [RLar]" },
			{ "NPC L Calf [LClf]", "NPC R Calf [RClf]" } };

		void Off(Worn& w)
		{
			if (w.node)
				if (auto* parent = w.node->parent)
					parent->DetachChild(w.node.get());
			w = {};
		}

		// a copy of the model under a plain node of ours, its shapes fading with the one who wears it (Roll.cpp, 0.9.37: else never shown)
		bool On(RE::Actor* a_who, Worn& w, int a_piece, int a_side)
		{
			auto* body = a_who->Get3D(false);
			auto* bone = body ? body->GetObjectByName(kBones[a_piece][a_side]) : nullptr;
			auto* at = bone ? bone->AsNode() : nullptr;
			auto  model = at ? Roll::Model(kModels[a_piece][a_side]) : nullptr;
			auto* copy = model ? model->Clone() : nullptr;
			auto* thing = copy ? netimmerse_cast<RE::NiAVObject*>(copy) : nullptr;
			if (!thing)
				return false;
			RE::NiPointer<RE::NiAVObject> keep(thing);
			RE::NiPointer<RE::NiNode>     node(RE::NiNode::Create(1));
			if (!node)
				return false;
			node->name = "PCSGear";
			if (auto* root = thing->AsNode()) {
				std::vector<RE::NiPointer<RE::NiAVObject>> shapes;
				for (auto& child : root->GetChildren())
					if (child)
						shapes.emplace_back(child);
				for (auto& s : shapes)
					node->AttachChild(s.get(), true);
			} else
				node->AttachChild(thing, true);
			std::set<const void*> theirs;
			RE::BSVisit::TraverseScenegraphGeometries(model.get(), [&](RE::BSGeometry* g) {
				theirs.insert(g->GetGeometryRuntimeData().shaderProperty.get());
				return RE::BSVisit::BSVisitControl::kContinue;
			});
			auto* fade = body->AsFadeNode();
			RE::BSVisit::TraverseScenegraphGeometries(node.get(), [&](RE::BSGeometry* g) {
				g->SetAppCulled(false);
				g->GetFlags().reset(RE::NiAVObject::Flag::kHidden);
				g->collisionObject.reset();
				auto& property = g->GetGeometryRuntimeData().shaderProperty;
				if (property && theirs.contains(property.get()))
					if (auto* mine = property->Clone())
						if (auto* p = netimmerse_cast<std::remove_reference_t<decltype(*property)>*>(mine))
							property.reset(p);
				if (auto* p = property.get()) {
					p->fadeNode = fade;
					p->alpha = 1.0f;
				}
				return RE::BSVisit::BSVisitControl::kContinue;
			});
			at->AttachChild(node.get(), true);
			RE::NiUpdateData update{};
			node->Update(update);
			w.node = node;
			w.bone = bone;
			return true;
		}

		// standing still, the weapon away, out of a fight, on foot: the pose of the sling can play
		bool Still(RE::Actor* a_who)
		{
			auto* state = a_who->AsActorState();
			return !a_who->IsInCombat() && !a_who->IsMoving() && state && !state->IsWeaponDrawn() && !state->IsSwimming() && state->GetSitSleepState() == RE::SIT_SLEEP_STATE::kNormal &&
			       !a_who->IsOnMount() && !a_who->IsDead();
		}
	}

	bool PoseThere()
	{
		static const bool there = []() {
			std::error_code e;
			const bool      yes = std::filesystem::exists("Data/meshes/actors/character/animations/OpenAnimationReplacer/ProceduralCombatScars/Arm in a sling - right", e);
			logger::info("gear: the pose of the arm in a sling {}", yes ? "is there (poses add-on 0.9.41 or later)" : "is not there: no sling shown (the arm would hang)");
			return yes;
		}();
		return there;
	}

	void Update(RE::Actor* a_who, const std::vector<Skin::Mark>& a_marks)
	{
		if (!a_who)
			return;
		const auto  id = a_who->GetFormID();
		const auto& set = Settings::Get();
		auto        want = set.gear && a_who->Is3DLoaded() ? GearRules::Wants(a_marks) : GearRules::Wear{};
		if (a_who->IsPlayerRef() && set.gear && a_who->Is3DLoaded())
			if (const int side = g_try.load(); side)  // the menu's: to see them without a wound
				for (auto& p : want.on)
					p[side == 1 ? 0 : 1] = true;
		if (!want.any() && !g_worn.contains(id))
			return;
		const bool still = Still(a_who);
		auto&      all = g_worn[id];
		auto*      body = a_who->Get3D(false);
		bool       any = false;
		for (int p = 0; p < GearRules::kPieces; ++p)
			for (int s = 0; s < 2; ++s) {
				auto& w = all[p][s];
				bool  wanted = want.on[p][s] && (p != GearRules::kSling || (still && PoseThere()));
				auto* bone = body ? body->GetObjectByName(kBones[p][s]) : nullptr;
				if (w.node && (!wanted || w.bone != bone || w.node->parent != bone))
					Off(w);  // not wanted any more, or a new 3D (a load, a change of race)
				if (wanted && !w.node) {  // told once each time, seen or not
					const auto start = std::chrono::steady_clock::now();
					const bool on = On(a_who, w, p, s);
					static std::set<std::pair<RE::FormID, int>> failed;
					if (on || failed.insert({ id, p * 2 + s }).second)
						logger::info("gear: {:08X}: {} {}, in {:.1f} ms", id, kModels[p][s], on ? "shown" : "not shown (no bone, or the model is missing)",
							std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
				}
				any = any || w.node;
			}
		if (!any)
			g_worn.erase(id);
	}

	void Try(int a_side) { g_try = a_side; }
	int  Tried() { return g_try.load(); }

	void Drop(RE::FormID a_who)
	{
		const auto it = g_worn.find(a_who);
		if (it == g_worn.end())
			return;
		for (auto& p : it->second)
			for (auto& w : p)
				Off(w);
		g_worn.erase(it);
	}

	void DropAll()
	{
		g_try = 0;
		while (!g_worn.empty())
			Drop(g_worn.begin()->first);
	}
}
