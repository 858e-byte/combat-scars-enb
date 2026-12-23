// Procedural Combat Scars - what is held while a wound is treated: a roll of cloth, a pot of balm (0.9.34, 0.9.36)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Roll.h"

#include <set>

namespace PCS::Roll
{
	namespace
	{
		std::unordered_map<RE::FormID, RE::NiPointer<RE::NiNode>> g_held;  // who -> ours: a node that holds a copy of the model

		// 0.9.49: loaded once, kept: let go when the hand emptied, a model was read again with its textures the next time (a log: 15 to
		// 26 ms at each bandage). Never freed, not even as the game closes: its memory is gone before our statics are
		auto& g_models = *new std::unordered_map<std::string, RE::NiPointer<RE::NiNode>>();

		void NoCollision(RE::NiAVObject* a_object)  // held, it must push nothing
		{
			if (!a_object)
				return;
			a_object->collisionObject.reset();
			if (auto* node = a_object->AsNode())
				for (auto& child : node->GetChildren())
					NoCollision(child.get());
		}
	}

	RE::NiPointer<RE::NiNode> Model(const std::string& a_model)
	{
		if (const auto it = g_models.find(a_model); it != g_models.end())
			return it->second;
		RE::NiPointer<RE::NiNode>         node;
		RE::BSModelDB::DBTraits::ArgsType args{};
		for (const auto& path : { a_model, "Meshes\\" + a_model })
			if (RE::BSModelDB::Demand(path.c_str(), node, args) == RE::BSResource::ErrorCode::kNone && node) {
				g_models.emplace(a_model, node);
				return node;
			}
		return nullptr;
	}

	void Preload()
	{
		const auto start = std::chrono::steady_clock::now();
		int        there = 0, all = 0;
		for (const char* m : { "PCS\\BandageRoll.nif", "PCS\\BalmPot.nif", "PCS\\SlingL.nif", "PCS\\SlingR.nif", "PCS\\SplintArmL.nif", "PCS\\SplintArmR.nif", "PCS\\SplintLegL.nif", "PCS\\SplintLegR.nif" }) {
			++all;
			there += Model(m) != nullptr;
		}
		logger::info("care: {} of our {} models loaded and kept, in {:.1f} ms", there, all, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
	}

	void Hide(RE::FormID a_who)
	{
		const auto it = g_held.find(a_who);
		if (it == g_held.end())
			return;
		if (it->second)
			if (auto* parent = it->second->parent)
				parent->DetachChild(it->second.get());
		g_held.erase(it);
	}

	void HideAll()
	{
		while (!g_held.empty())
			Hide(g_held.begin()->first);
	}

	void Show(RE::Actor* a_who, What a_what, bool a_right)
	{
		if (!a_who)
			return;
		const auto start = std::chrono::steady_clock::now();
		Hide(a_who->GetFormID());
		const bool pot = a_what == What::kPot;
		auto*      body = a_who->Get3D(false);
		auto*      bone = body ? body->GetObjectByName(a_right ? "NPC R Hand [RHnd]" : "NPC L Hand [LHnd]") : nullptr;
		auto*      hand = bone ? bone->AsNode() : nullptr;
		if (!hand) {
			logger::info("care: {:08X}: no hand shown, nothing put in it", a_who->GetFormID());
			return;
		}
		// 0.9.39: our own pot too (tried in game: the game's honey pot, put in the hand, was never seen)
		auto       model = Model(pot ? "PCS\\BalmPot.nif" : "PCS\\BandageRoll.nif");
		const bool own = model != nullptr;
		if (!model)
			model = Model(pot ? "Clutter\\HoneyPot01.nif" : "Clutter\\Ruins\\RuinsLinenWrap01.nif");  // ours missing: the game's
		auto* copy = model ? model->Clone() : nullptr;
		auto* thing = copy ? netimmerse_cast<RE::NiAVObject*>(copy) : nullptr;
		if (!thing) {
			logger::info("care: nothing shown in the hand, the model was not found");
			return;
		}
		RE::NiPointer<RE::NiAVObject> keep(thing);
		NoCollision(thing);
		RE::NiPointer<RE::NiNode> held(RE::NiNode::Create(1));
		if (!held)
			return;
		held->name = "PCSHeld";
		// 0.9.37 (tried in game: the hand looked empty): a loaded model fades in by its own root, which nothing updates in a hand, and its shapes
		// are drawn as faded as the model they were copied from, never shown: 0. Its shapes go under our plain node, and fade with their holder
		if (auto* root = thing->AsNode()) {
			std::vector<RE::NiPointer<RE::NiAVObject>> shapes;
			for (auto& child : root->GetChildren())
				if (child)
					shapes.emplace_back(child);
			for (auto& s : shapes)
				held->AttachChild(s.get(), true);
		} else
			held->AttachChild(thing, true);
		std::set<const void*> theirs;
		RE::BSVisit::TraverseScenegraphGeometries(model.get(), [&](RE::BSGeometry* g) {
			theirs.insert(g->GetGeometryRuntimeData().shaderProperty.get());
			return RE::BSVisit::BSVisitControl::kContinue;
		});
		auto* fade = body->AsFadeNode();
		int   shown = 0, alone = 0;
		RE::BSVisit::TraverseScenegraphGeometries(held.get(), [&](RE::BSGeometry* g) {
			g->SetAppCulled(false);
			g->GetFlags().reset(RE::NiAVObject::Flag::kHidden);
			auto& property = g->GetGeometryRuntimeData().shaderProperty;
			if (property && theirs.contains(property.get())) {  // shared with the loaded model: one of its own
				++alone;
				if (auto* mine = property->Clone())
					if (auto* p = netimmerse_cast<std::remove_reference_t<decltype(*property)>*>(mine))
						property.reset(p);
			}
			if (auto* p = property.get(); p && !theirs.contains(p)) {
				p->fadeNode = fade;
				p->alpha = 1.0f;
				++shown;
			}
			return RE::BSVisit::BSVisitControl::kContinue;
		});
		// in the hand's own axes (measured on the skeleton, work\anim\voir_tissu.py): the fingers, the palm, across them; the left is the mirror
		const float        s = a_right ? 1.0f : -1.0f;
		const RE::NiPoint3 fingers{ 0.043f * s, 0.024f, 0.999f }, palm{ 0.357f * s, -0.934f, 0.007f }, across = palm.Cross(fingers);
		const float        length = pot || own ? 1.0f : 0.45f;  // the game's cloth is a long roll: shorter, for its width
		auto&              r = held->local.rotate;
		for (int i = 0; i < 3; ++i) {
			r.entry[i][0] = fingers[i];
			r.entry[i][1] = across[i] * length;
			r.entry[i][2] = palm[i];
		}
		held->local.translate = RE::NiPoint3{ 0.16f * s, 0.09f, 3.62f } + palm * (pot ? 2.3f : own ? 5.2f : 3.8f) + fingers * (pot ? 1.0f : own ? 2.4f : 1.5f);  // the pot stands on the palm
		held->local.scale = pot ? (own ? 1.0f : 0.16f) : own ? 1.3f : 0.38f;  // ours is made to size (6.6 units, as the gesture's pot)
		hand->AttachChild(held.get(), true);
		RE::NiUpdateData update{};
		held->Update(update);
		g_held[a_who->GetFormID()] = held;
		logger::info("care: {:08X}: {} in the {} hand, {} shape(s) shown ({} shared a shader), in {:.1f} ms", a_who->GetFormID(), pot ? (own ? "our pot of balm" : "the game's honey pot") : own ? "the roll of bandage" : "a linen wrap", a_right ? "right" : "left", shown, alone,
			std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
	}
}
