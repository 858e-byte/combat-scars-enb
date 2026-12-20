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

		RE::NiPointer<RE::NiNode> Load(const std::string& a_model)
		{
			RE::NiPointer<RE::NiNode>         node;
			RE::BSModelDB::DBTraits::ArgsType args{};
			for (const auto& path : { a_model, "Meshes\\" + a_model })
				if (RE::BSModelDB::Demand(path.c_str(), node, args) == RE::BSResource::ErrorCode::kNone && node)
					return node;
			return nullptr;
		}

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
		Hide(a_who->GetFormID());
		const bool pot = a_what == What::kPot;
		auto*      body = a_who->Get3D(false);
		auto*      bone = body ? body->GetObjectByName(a_right ? "NPC R Hand [RHnd]" : "NPC L Hand [LHnd]") : nullptr;
		auto*      hand = bone ? bone->AsNode() : nullptr;
		if (!hand) {
			logger::info("care: {:08X}: no hand shown, nothing put in it", a_who->GetFormID());
			return;
		}
		auto       model = Load(pot ? "Clutter\\HoneyPot01.nif" : "PCS\\BandageRoll.nif");
		const bool own = model && !pot;
		if (!model && !pot)
			model = Load("Clutter\\Ruins\\RuinsLinenWrap01.nif");  // our roll is missing: the game's cloth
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
		// 0.9.37 (his test: the hand looked empty): a loaded model fades in by its own root, which nothing updates in a hand, and its shapes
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
		held->local.scale = pot ? 0.16f : own ? 1.3f : 0.38f;
		logger::info("care: {:08X}: {} in the {} hand, {} shape(s) shown ({} shared a shader)", a_who->GetFormID(), pot ? "a pot" : own ? "the roll of bandage" : "a linen wrap", a_right ? "right" : "left", shown, alone);
		hand->AttachChild(held.get(), true);
		RE::NiUpdateData update{};
		held->Update(update);
		g_held[a_who->GetFormID()] = held;
	}
}
