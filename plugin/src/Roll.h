// Procedural Combat Scars - what is held while a wound is treated: a roll of cloth, a pot of balm (0.9.34, 0.9.36)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace PCS::Roll  // main thread
{
	enum class What { kCloth, kPot };
	void Show(RE::Actor* a_who, What a_what, bool a_right);  // the game's own linen wrap or honey pot, small, in their right or left hand (third person)
	void Hide(RE::FormID a_who);
	void HideAll();
	RE::NiPointer<RE::NiNode> Model(const std::string& a_model);  // 0.9.49: loaded once, then kept (null: not found). To be copied, never shown itself
	void                      Preload();                        // ours, as the game starts
}
