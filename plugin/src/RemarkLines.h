// Procedural Combat Scars - the remarks' lines. Written by plugin\voices\gen\Program.cs from plugin\voices\lines.tsv: do not edit by hand.
// Row i is the voice add-on's topic i (its list 0x801).
#pragma once

namespace PCS::Remarks
{
	enum Kind : int
	{
		kFresh,
		kBurn,
		kPoison,
		kBandage,
		kFace,
		kVeteran,
		kReply,
		kKinds
	};
	struct LineRow
	{
		Kind        kind;
		const char* en;
		const char* fr;
	};
	inline constexpr LineRow kLines[]{
		{ kFresh, "You're bleeding. You should see a healer.", "Tu saignes. Tu devrais voir un guérisseur." },
		{ kFresh, "That wound looks fresh. Don't let it fester.", "Cette plaie a l'air fraîche. Ne la laisse pas s'infecter." },
		{ kFresh, "By the gods, what happened to you?", "Par les dieux, que t'est-il arrivé ?" },
		{ kFresh, "You'll want to bind that before it gets worse.", "Tu devrais bander ça avant que ça empire." },
		{ kBurn, "Those burns... a dragon, or a mage?", "Ces brûlures... un dragon, ou un mage ?" },
		{ kBurn, "Smells like scorched skin. Put some salve on that.", "Ça sent la peau brûlée. Mets un baume là-dessus." },
		{ kBurn, "Got too close to the fire, did you?", "Trop près du feu, hein ?" },
		{ kPoison, "Your veins look black. Poison? Find an antidote.", "Tes veines sont noires. Du poison ? Trouve un antidote." },
		{ kPoison, "That's venom in that wound. Don't wait.", "C'est du venin, dans cette plaie. N'attends pas." },
		{ kBandage, "Keep that dressing clean.", "Garde ce pansement propre." },
		{ kBandage, "Rough day?", "Dure journée ?" },
		{ kBandage, "Someone patched you up. Good.", "Quelqu'un s'est occupé de ta blessure. Tant mieux." },
		{ kFace, "That's quite a scar. Bet there's a story behind it.", "Sacrée cicatrice. Il y a une histoire derrière, je parie." },
		{ kFace, "Whoever gave you that scar, I hope they look worse.", "J'espère que celui qui t'a fait cette cicatrice est en pire état." },
		{ kFace, "That face has seen a few fights.", "Ce visage a connu quelques combats." },
		{ kVeteran, "You've got more scars than a sabre cat.", "Tu as plus de cicatrices qu'un tigre à dents de sabre." },
		{ kVeteran, "Someone who's seen a lot of battles, I see.", "Quelqu'un qui a vu bien des batailles, à ce que je vois." },
		{ kReply, "Hush, don't stare.", "Chut, ne fixe pas comme ça." },
		{ kReply, "Leave it be. Not our business.", "Laisse. Ce ne sont pas nos affaires." },
		{ kReply, "Mind your tongue.", "Tiens ta langue." },
	};
	inline constexpr char kVoicePlugin[] = "ProceduralCombatScars - Voices.esp";
	inline constexpr unsigned kVoiceList = 0x801;
}
