// Procedural Combat Scars - the player's scars: made, followed, shown, saved
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Scars.h"

#include "Care.h"
#include "Dirt.h"
#include "FormsRules.h"
#include "Gear.h"
#include "Foes.h"
#include "Healer.h"
#include "MalusApply.h"
#include "Melt.h"
#include "Oar.h"
#include "Remarks.h"
#include "Places.h"
#include "Render.h"
#include "SaveFormat.h"
#include "Settings.h"
#include "Sprint.h"
#include "HealRules.h"

#include <deque>
#include <execution>
#include <mutex>
#include <optional>
#include <random>
#include <set>
#include <unordered_set>

namespace PCS::Scars
{
	namespace
	{
		using Skin::V3;
		std::uint32_t           g_next = 1;
		int                     g_small = 0, g_big = 0;

		std::mutex        g_viewLock;
		// 0.9.41: the last blows on the player, what came of them
		std::mutex             g_blowLock;
		std::vector<Blow>      g_blowsSeen;
		std::uint64_t          g_blowCount = 0;
		std::vector<View> g_view;

		void Tell(const char* a_en, const char* a_fr) { RE::SendHUDMessage::ShowHUDMessage(French() ? a_fr : a_en); }

		std::string Lower(const char* a_s)
		{
			std::string s(a_s ? a_s : "");
			std::ranges::transform(s, s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return s;
		}

		// a material made by the game itself: Community Shaders' own (PBR) do not answer the same way
		bool IsGameMaterial(const RE::BSShaderMaterial* a_mat)
		{
			static const auto range = []() {
				const auto base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
				const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
				const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
				return std::pair(base, base + nt->OptionalHeader.SizeOfImage);
			}();
			if (!a_mat)
				return false;
			const auto vtable = *reinterpret_cast<const std::uintptr_t*>(a_mat);
			return vtable >= range.first && vtable < range.second;
		}

		enum class Part
		{
			kNone,
			kSkin,
			kOverlay,
			kFur  // 0.9.12: a beast's fur shell, laid out as its skin: shows the skin's paint, the wound seen through the coat
		};
		bool IsHead(RE::BSGeometry* a_geom)
		{
			if (Lower(a_geom->name.c_str()).starts_with("face ["))
				return true;  // RaceMenu's paints on it
			auto* lsp = netimmerse_cast<RE::BSLightingShaderProperty*>(a_geom->GetGeometryRuntimeData().shaderProperty.get());
			return lsp && IsGameMaterial(lsp->material) && lsp->material->GetFeature() == RE::BSShaderMaterial::Feature::kFaceGen;
		}
		// 0.9.10: the one worked on now is an animal or a monster: its whole skinned body is skin, whatever its material
		bool g_beast = false;
		// not a person: no ActorTypeNPC, or a race no one plays (a modded minotaur, a beast-man: their skin is no FaceGen)
		bool IsBeast(RE::Actor* a_actor)
		{
			if (!a_actor->HasKeywordString("ActorTypeNPC"))
				return true;
			const auto* race = a_actor->GetRace();
			if (!race || race->GetPlayable())
				return false;
			if (race->HasKeywordString("Vampire") && HasPersonsBody(race))
				return false;  // 0.9.39: the game's vampires are races no one plays
			// a race no one plays: a beast unless a person's skin (FaceGen) is on it (an elder is a person, a draugr or a minotaur is not)
			static std::unordered_map<std::uint64_t, bool> known;  // 0.9.39: by its race too, which may change
			const auto key = static_cast<std::uint64_t>(race->GetFormID()) << 32 | a_actor->GetFormID();
			if (const auto it = known.find(key); it != known.end())
				return it->second;
			auto* root = a_actor->Get3D(false);
			if (!root)
				return false;
			bool person = false;
			RE::BSVisit::TraverseScenegraphGeometries(root, [&](RE::BSGeometry* g) {
				auto* lsp = g ? netimmerse_cast<RE::BSLightingShaderProperty*>(g->GetGeometryRuntimeData().shaderProperty.get()) : nullptr;
				if (lsp && IsGameMaterial(lsp->material))
					if (const auto f = lsp->material->GetFeature(); f == RE::BSShaderMaterial::Feature::kFaceGenRGBTint || f == RE::BSShaderMaterial::Feature::kFaceGen)
						person = true;
				return person ? RE::BSVisit::BSVisitControl::kStop : RE::BSVisit::BSVisitControl::kContinue;
			});
			if (known.size() > 512)
				known.clear();
			return known[key] = !person;
		}
		// 0.2.7: the separate genital pieces of 3BA, SoftBody, SOS, TRX... (lower case name): never the skin a blow marks, nor a cover that stops one.
		// Under a fur armour the blows to the trunk went onto them, left bare by the armour; armour off, the body itself bore none of those scars
		bool IsPrivate(std::string_view a_name)
		{
			for (auto k : { "vagina"sv, "anus"sv, "schlong"sv, "penis"sv, "genital"sv, "pussy"sv, "labia"sv, "clit"sv, "scrot"sv, "testic"sv })
				if (a_name.find(k) != std::string_view::npos)
					return true;
			return false;
		}
		Part PartOf(RE::BSGeometry* a_geom)
		{
			const auto name = Lower(a_geom->name.c_str());
			if (IsPrivate(name))
				return Part::kNone;
			if (name.find("[ovl") != std::string::npos || name.find("[sovl") != std::string::npos)
				return Part::kOverlay;
			auto* lsp = netimmerse_cast<RE::BSLightingShaderProperty*>(a_geom->GetGeometryRuntimeData().shaderProperty.get());
			if (!lsp)
				return Part::kNone;
			if (g_beast) {
				auto& rd = a_geom->GetGeometryRuntimeData();
				if (!rd.skinInstance || !rd.skinInstance->skinPartition || a_geom->GetFlags().any(RE::NiAVObject::Flag::kHidden))
					return Part::kNone;
				if (auto* alpha = rd.alphaProperty.get(); alpha && alpha->GetAlphaBlending())
					return Part::kNone;  // glows, flames, veils, ghostly bones
				if (IsGameMaterial(lsp->material))
					if (const auto f = lsp->material->GetFeature(); f == RE::BSShaderMaterial::Feature::kEye || f == RE::BSShaderMaterial::Feature::kHairTint)
						return Part::kNone;
				// 0.9.11: only names that cannot be a body (read in creatures' NIFs: "GoatFur", "fur" are bodies or fur, the
				// transparency tells them apart: BeastOnly). What is worn: by its name too
				for (auto k : { "eye"sv, "teeth"sv, "tooth"sv, "tongue"sv, "blood"sv, "glow"sv, "effect"sv, "flame"sv, "ember"sv, "armor"sv, "armour"sv, "helmet"sv,
						 "gauntlet"sv, "boots"sv, "bracer"sv, "pauldron"sv, "cuirass"sv, "forsworn"sv, "_hat"sv, "sack"sv, "belt"sv, "saddle"sv, "bridle"sv, "harness"sv, "chain"sv, "ring"sv, "hood"sv, "cloth"sv, "shirt"sv, "collision"sv })
					if (name.find(k) != std::string::npos)
						return Part::kNone;
				return Part::kSkin;
			}
			if (IsGameMaterial(lsp->material))
{
				const auto f = lsp->material->GetFeature();
				if (f != RE::BSShaderMaterial::Feature::kFaceGenRGBTint && f != RE::BSShaderMaterial::Feature::kFaceGen)
					return Part::kNone;
				// 0.9.13: inside the mouth, the eyes: no skin (0.9.12's test: a follower's cut on "00UBE_FemaleMouth", never seen)
				for (auto k : { "mouth"sv, "teeth"sv, "tongue"sv, "eye"sv, "brow"sv, "lash"sv })
					if (name.find(k) != std::string::npos)
						return Part::kNone;
				return Part::kSkin;
			}
			for (auto k : { "3ba"sv, "cbbe"sv, "himbo"sv, "baseshape"sv, "malebody"sv, "ube_body"sv })  // a PBR skin: by its usual name
				if (name.find(k) != std::string::npos)
					return Part::kSkin;
			return name == "hands" || name == "feet" ? Part::kSkin : Part::kNone;
		}

		// a RaceMenu overlay with nothing drawn on it: seven of them lie on the body, each would work the marks out again for every pixel
		bool IsBlank(RE::BSGeometry* a_geom)
		{
			if (a_geom->GetFlags().any(RE::NiAVObject::Flag::kHidden))
				return true;
			auto* lsp = netimmerse_cast<RE::BSLightingShaderProperty*>(a_geom->GetGeometryRuntimeData().shaderProperty.get());
			if (!lsp || !IsGameMaterial(lsp->material))
				return false;
			const auto* m = static_cast<const RE::BSLightingShaderMaterialBase*>(lsp->material);
			const auto  name = m->diffuseTexture ? Lower(m->diffuseTexture->name.c_str()) : std::string();
			return name.find("overlays") != std::string::npos && name.ends_with("default.dds");
		}

		RE::NiSkinPartition* PartsOf(RE::BSGeometry* a_geom)
		{
			auto* skin = a_geom->GetGeometryRuntimeData().skinInstance.get();
			return skin ? skin->skinPartition.get() : nullptr;
		}

		float Half(std::uint16_t a_h);
		// a skin as it is now, its shape (OBody, RaceMenu, weight) included
		const char* Read(RE::BSGeometry* a_geom, Skin::Mesh& o_mesh)
		{
			auto* parts = PartsOf(a_geom);
			if (!parts || parts->vertexCount == 0 || parts->vertexCount > 65535 || parts->numPartitions == 0 || parts->numPartitions > 64)
				return "no skin partition";
			for (std::uint32_t j = 0; j < parts->numPartitions; ++j) {
				const auto& p = parts->partitions[j];
				if (p.strips != 0 || !p.buffData || !p.buffData->rawVertexData || !p.buffData->rawIndexData)
					return "no raw lists";
			}
			RE::BSGraphics::VertexDesc desc = parts->partitions[0].buffData->vertexDesc;
			const std::uint32_t        stride = desc.GetSize(), posAt = desc.GetAttributeOffset(RE::BSGraphics::Vertex::VA_POSITION);
			auto* dynamic = netimmerse_cast<RE::BSDynamicTriShape*>(a_geom);  // a head keeps its vertices apart: they move with its face
			if (!dynamic && (!desc.HasFlag(RE::BSGraphics::Vertex::VF_VERTEX) || stride == 0 || stride > 256 || posAt + 12 > stride))
				return "unknown vertex format";
			const std::uint8_t* raw = parts->partitions[0].buffData->rawVertexData;
			o_mesh.name = a_geom->name.c_str();
			o_mesh.pos.resize(parts->vertexCount);
			if (const std::uint32_t uvAt = desc.GetAttributeOffset(RE::BSGraphics::Vertex::VA_TEXCOORD0); desc.HasFlag(RE::BSGraphics::Vertex::VF_UV) && uvAt + 4 <= stride) {
				o_mesh.uv.resize(parts->vertexCount * std::size_t{ 2 });
				for (std::uint32_t v = 0; v < parts->vertexCount; ++v) {
					std::uint16_t h[2];
					std::memcpy(h, raw + static_cast<std::size_t>(v) * stride + uvAt, 4);
					o_mesh.uv[2 * v] = Half(h[0]);
					o_mesh.uv[2 * v + 1] = Half(h[1]);
				}
			}
			std::vector<float> own;
			if (dynamic) {
				auto&               rd = dynamic->GetDynamicTrishapeRuntimeData();
				RE::BSSpinLockGuard l(rd.lock);
				if (!rd.dynamicData || rd.dataSize < parts->vertexCount * 16u)
					return "its own vertices do not fit";
				own.resize(parts->vertexCount * std::size_t{ 4 });
				std::memcpy(own.data(), rd.dynamicData, own.size() * 4);
			}
			for (std::uint32_t v = 0; v < parts->vertexCount; ++v) {
				if (dynamic)
					std::memcpy(&o_mesh.pos[v], own.data() + static_cast<std::size_t>(v) * 4, 12);
				else
					std::memcpy(&o_mesh.pos[v], raw + static_cast<std::size_t>(v) * stride + posAt, 12);
				if (!Skin::Sane(o_mesh.pos[v]))
					return "positions out of range";
			}
			if (!g_beast)
				Skin::Lift(o_mesh, dynamic != nullptr);  // 0.2.4: the game's own bodies, told from the neck, and the heads, from their bone
			for (std::uint32_t j = 0; j < parts->numPartitions; ++j) {
				const auto& p = parts->partitions[j];
				for (std::uint32_t t = 0; t < p.triangles; ++t) {
					const auto*                  i = p.buffData->rawIndexData + 3 * static_cast<std::size_t>(t);
					std::array<std::uint16_t, 3> tri{ i[0], i[1], i[2] };
					if (tri[0] >= parts->vertexCount || tri[1] >= parts->vertexCount || tri[2] >= parts->vertexCount)
						return "an index out of range";
					o_mesh.tris.push_back(tri);
				}
			}
			return nullptr;
		}

		// 0.9.10: a skin or an armour piece read once, kept while it stays the same (a log: a blow on a body in armour took
		// 31 ms, every piece read again each time). Its own vertices, its triangles' count and a sample of its positions tell it is the same
		struct ReadKept
		{
			const void*   parts = nullptr;
			std::uint32_t vertices = 0, triangles = 0;
			std::uint64_t print = 0;
			std::shared_ptr<const Skin::Mesh> mesh;  // 0.9.48: shared, no longer copied at each blow
		};
		std::unordered_map<const RE::BSGeometry*, ReadKept> g_read;
		std::uint64_t Print(RE::BSGeometry* a_geom);

		const char* ReadKeptOr(RE::BSGeometry* a_geom, std::shared_ptr<const Skin::Mesh>& o_mesh)
		{
			const auto anew = [&]() -> const char* {
				auto  m = std::make_shared<Skin::Mesh>();
				auto* why = Read(a_geom, *m);
				if (!why)
					o_mesh = std::move(m);
				return why;
			};
			auto* parts = PartsOf(a_geom);
			if (!parts || netimmerse_cast<RE::BSDynamicTriShape*>(a_geom))  // a face moves: read each time
				return anew();
			std::uint32_t triangles = 0;
			for (std::uint32_t j = 0; j < parts->numPartitions && j < 64; ++j)
				triangles += parts->partitions[j].triangles;
			const auto print = Print(a_geom);
			if (const auto it = g_read.find(a_geom); it != g_read.end() && it->second.parts == parts && it->second.vertices == parts->vertexCount && it->second.triangles == triangles && it->second.print == print && print) {
				o_mesh = it->second.mesh;
				return nullptr;
			}
			// 0.9.21: the same piece made again (a log: 'PAD own body', a new one at each blow, read whole each time):
			// as one read already with the same name, counts and vertices
			if (print)
				for (auto& [g, r] : g_read)
					if (r.print == print && r.vertices == parts->vertexCount && r.triangles == triangles && r.mesh->name == a_geom->name.c_str()) {
						o_mesh = r.mesh;
						auto kept = r;
						kept.parts = parts;
						if (g_read.size() > 96)
							g_read.clear();
						g_read[a_geom] = std::move(kept);
						return nullptr;
					}
			if (auto* why = anew())
				return why;
			if (g_read.size() > 96)
				g_read.clear();
			g_read[a_geom] = { parts, parts->vertexCount, triangles, print, o_mesh };
			return nullptr;
		}

		// changes when the vertices do (RaceMenu may write them in place)
		std::uint64_t Print(RE::BSGeometry* a_geom)
		{
			auto* parts = PartsOf(a_geom);
			if (!parts || !parts->numPartitions || !parts->vertexCount || !parts->partitions[0].buffData || !parts->partitions[0].buffData->rawVertexData)
				return 0;
			RE::BSGraphics::VertexDesc desc = parts->partitions[0].buffData->vertexDesc;
			const std::uint32_t        stride = desc.GetSize(), posAt = desc.GetAttributeOffset(RE::BSGraphics::Vertex::VA_POSITION);
			if (!desc.HasFlag(RE::BSGraphics::Vertex::VF_VERTEX) || stride == 0 || posAt + 12 > stride)
				return 0;
			const std::uint8_t* raw = parts->partitions[0].buffData->rawVertexData;
			std::uint64_t       h = 1469598103934665603ull ^ parts->vertexCount;
			const std::uint32_t step = (std::max)(1u, parts->vertexCount / 251u);
			for (std::uint32_t v = 0; v < parts->vertexCount; v += step) {
				std::uint32_t q[3];
				std::memcpy(q, raw + static_cast<std::size_t>(v) * stride + posAt, 12);
				for (auto x : q)
					h = (h ^ x) * 1099511628211ull;
			}
			return h;
		}

		struct Shown
		{
			RE::NiPointer<RE::BSGeometry> geom;
			Part                          part = Part::kNone;
			bool                          first = false;  // the first person's arms
			bool                          head = false;
			std::uint64_t                 host = 0;       // a fur shell: the Kind of the skin whose paint it shows (0.9.12)
		};
		// ENB edition: the skin's own colour and normal textures, as the graphics card has them; 0.2.0: and a model-space body's specular
		// map (its texture set's eighth, bound in t2). A tattoo may have no normal map
		bool OwnTextures(RE::BSGeometry* a_geom, Merge::Sources& o)
		{
			auto* lsp = netimmerse_cast<RE::BSLightingShaderProperty*>(a_geom->GetGeometryRuntimeData().shaderProperty.get());
			if (!lsp || !lsp->material)
				return false;
			auto*      m = static_cast<RE::BSLightingShaderMaterialBase*>(lsp->material);
			const auto view = [](RE::NiSourceTexture* a_t) -> ID3D11ShaderResourceView* {
				auto* r = a_t ? reinterpret_cast<RE::NiTexture::RendererData*>(a_t->rendererTexture) : nullptr;
				return r ? reinterpret_cast<ID3D11ShaderResourceView*>(r->resourceView) : nullptr;
			};
			o.colour = view(m->diffuseTexture.get());
			o.normal = view(m->normalTexture.get());
			o.modelSpace = lsp->flags.any(RE::BSShaderProperty::EShaderPropertyFlag::kModelSpaceNormals);
			o.specular = o.modelSpace ? view(m->specularBackLightingTexture.get()) : nullptr;
			return o.colour != nullptr;
		}

		RE::Actor* Self();     // the one whose scars are worked on
		bool       IsOther();  // not the player
		// 0.9.11: a beast's body, not the fur over it. In creatures' NIFs the body is opaque (BearNew, highlandcow, a troll's
		// "body", horse:0, SabreCat, a draugr's Body_L) and the fur is 16 to 20 shells drawn with an alpha test over it, or fur cards,
		// hair, beards. Some have no opaque body (a wolf, a goat, a dragon, a vampire lord): then what is named as fur is left out,
		// unless nothing would be left
		void BeastOnly(std::vector<Shown>& io)
		{
			const auto tested = [](const Shown& a) {
				auto* alpha = a.geom->GetGeometryRuntimeData().alphaProperty.get();
				return alpha && alpha->GetAlphaTesting();
			};
			const auto furry = [](const Shown& a) {
				const auto n = Lower(a.geom->name.c_str());
				return std::ranges::any_of(std::array{ "shell"sv, "fur"sv, "hair"sv, "mane"sv, "beard"sv }, [&](std::string_view k) { return n.find(k) != std::string::npos; });
			};
			// a body is big: a small opaque piece (a dragon's 418 vertices, a giant's 74) does not make the rest fur
			const auto size = [](const Shown& a) { auto* p = PartsOf(a.geom.get()); return p ? p->vertexCount : 0u; };
			std::uint32_t most = 0;
			for (auto& a : io)
				if (a.part == Part::kSkin)
					most = (std::max)(most, size(a));
			// 0.9.13: what it wears or holds is not its skin (0.9.12's test: an undead archer's gloves and bow were): an armour that is not
			// its own skin (its race's, its own), a weapon
			if (auto* who = Self())
				if (const auto& biped = who->GetBiped(false)) {
					const auto* race = who->GetRace();
					const auto* base = who->GetActorBase();
					const auto  worn = [&](RE::NiAVObject* a_g) {
						for (auto* n = a_g; n; n = n->parent)
							for (auto& o : biped->objects)
								if (o.partClone && o.partClone.get() == n) {
									if (!o.item)
										return false;
									if (o.item->Is(RE::FormType::Weapon) || o.item->Is(RE::FormType::Light))
										return true;
									const auto* armo = o.item->As<RE::TESObjectARMO>();
									return armo && armo != (race ? race->skin : nullptr) && armo != (base ? base->skin : nullptr);
								}
						return false;
					};
					std::erase_if(io, [&](const Shown& a) { return a.part == Part::kSkin && worn(a.geom.get()); });
				}
			std::uint32_t most2 = 0;
			for (auto& a : io)
				if (a.part == Part::kSkin)
					most2 = (std::max)(most2, size(a));
			most = most2;
			const bool solid = std::ranges::any_of(io, [&](const Shown& a) { return a.part == Part::kSkin && !tested(a) && size(a) * 10 >= most * 3; });
			const bool bare = std::ranges::any_of(io, [&](const Shown& a) { return a.part == Part::kSkin && !furry(a); });
			static std::set<std::string> told;
			const auto out = [&](const Shown& a) -> const char* { return solid && tested(a) ? "fur or hair over an opaque body" : !solid && bare && furry(a) ? "named as fur" : nullptr; };
			// 0.9.12: what is left out but laid on a kept skin's own texture is one of its fur shells: it shows that skin's paint. In the
			// NIFs a shell is a smaller copy of part of the body (the bear's: 1950 vertices of 4495), 0.3 units further out each,
			// with the body's very uv there; a fur card (a wolf's "Fur") has others, and is left out. Found once for each shell
			static std::unordered_map<const RE::BSGeometry*, std::pair<const void*, std::uint64_t>> furOf;
			std::vector<std::pair<std::uint64_t, std::shared_ptr<Skin::Mesh>>>                    bodies;
			const auto body = [&](std::size_t i) -> const Skin::Mesh* {
				return i < bodies.size() ? bodies[i].second.get() : nullptr;
			};
			bool read = false;  // the bodies are read only when a shell is new
			for (auto& a : io) {
				if (a.part != Part::kSkin || !out(a))
					continue;
				const void* parts = PartsOf(a.geom.get());
				auto        it = furOf.find(a.geom.get());
				if (it == furOf.end() || it->second.first != parts) {
					if (!std::exchange(read, true))
						for (auto& c : io)
							if (c.part == Part::kSkin && !out(c))
								if (auto m = std::make_shared<Skin::Mesh>(); !Read(c.geom.get(), *m) && !m->uv.empty())
									bodies.emplace_back(m->Kind(), std::move(m));
					std::uint64_t host = 0;
					Skin::Mesh    m;
					if (!Read(a.geom.get(), m) && !m.uv.empty())
						for (std::size_t b = 0; b < bodies.size() && !host; ++b) {
							const auto* bm = body(b);
							int         n = 0, same = 0;
							// the shell's points against the 8 nearest of the body's, within 8 units (the outermost shell lies some 5 out):
							// one with nearly its uv (0.04) is a match; 7 in 10 make it a shell of that body (checked on the bear, cow, dog,
							// sabre cat: every shell; a troll's fur, a horker's: none)
							for (std::size_t v = 0; v < m.pos.size(); v += (std::max)(std::size_t{ 1 }, m.pos.size() / 40), ++n) {
								std::array<std::pair<float, std::size_t>, 8> closest;
								closest.fill({ 64.0f, 0 });
								for (std::size_t w = 0; w < bm->pos.size(); ++w)
									if (const auto e = m.pos[v] - bm->pos[w]; Skin::Dot(e, e) < closest.back().first) {
										closest.back() = { Skin::Dot(e, e), w };
										std::ranges::sort(closest);
									}
								same += std::ranges::any_of(closest, [&](const auto& c) {
									return c.first < 64.0f && std::fabs(m.uv[2 * v] - bm->uv[2 * c.second]) < 0.04f && std::fabs(m.uv[2 * v + 1] - bm->uv[2 * c.second + 1]) < 0.04f;
								});
							}
							if (n && same * 10 >= n * 7)
								host = bodies[b].first;
						}
					if (furOf.size() > 512)
						furOf.clear();
					it = furOf.insert_or_assign(a.geom.get(), std::pair{ parts, host }).first;
				}
				if (it->second.second) {
					a.part = Part::kFur;
					a.host = it->second.second;
				}
			}
			std::erase_if(io, [&](const Shown& a) {
				if (a.part == Part::kOverlay)
					return false;
				const char* why = a.part == Part::kFur ? nullptr : out(a);
				if (Settings::Get().debugLog && told.insert(std::string(a.geom->name.c_str()) + (why ? "-" : a.part == Part::kFur ? "~" : "+")).second)
					logger::info("beast's '{}': {}", a.geom->name.c_str(), why ? std::string("left out, ") + why : a.part == Part::kFur ? std::string("a fur shell over its skin: shows its wounds") : std::string("its skin"));
				return why != nullptr;
			});
		}

		std::vector<Shown> Skins()
		{
			std::vector<Shown> out;
			auto*              player = Self();
			if (!player)
				return out;
			auto* third = player->Get3D(false);
			for (int k = 0; k < (Settings::Get().firstPerson && !IsOther() ? 2 : 1); ++k) {
				auto* root = k ? player->Get3D(true) : third;
				if (!root || (k == 1 && root == third))
					continue;
				RE::BSVisit::TraverseScenegraphGeometries(root, [&](RE::BSGeometry* g) {
					if (const auto p = g ? PartOf(g) : Part::kNone; p != Part::kNone && !(p == Part::kOverlay && IsBlank(g)))
						if (const bool head = IsHead(g); !head || k == 0)
							out.push_back({ RE::NiPointer<RE::BSGeometry>(g), p, k == 1, head });
					return RE::BSVisit::BSVisitControl::kContinue;
				});
			}
			if (g_beast)
				BeastOnly(out);
			// the skins a scar can be made on first: they tell the others where it is now
			std::ranges::stable_sort(out, {}, [](const Shown& s) { return (s.first ? 2 : 0) + (s.part != Part::kSkin ? 1 : 0); });
			return out;
		}

		// what was read last second, so that a still body costs next to nothing
		struct Kept
		{
			const void*                                         parts = nullptr;
			std::uint64_t                                       print = 0, marks = 0;
			std::shared_ptr<Skin::Mesh>                         mesh;
			std::vector<std::pair<std::uint32_t, Skin::Placed>> placed;  // a mark's id -> its place
			std::unordered_map<std::uint32_t, std::uint64_t>    known;   // a mark's id -> what it was when placed (or found not to be here)
			bool                                                seen = false;
			bool                                                head = false, moves = false;  // 0.9.18: as last seen, for gone
			std::string                                         name;                         // 0.9.20: and its name, its vertices' count
			std::uint32_t                                       verts = 0;
			// painted: the textures, the mesh on the graphics card, and what they show (0: nothing yet)
			std::shared_ptr<Bake::Target>                       skin;
			std::shared_ptr<Bake::Geometry>                     loaded;
			std::uint64_t                                       painted = 0, under = 0;  // under: the skin itself, the settings
			struct Was
			{
				std::uint64_t what = 0;
				Bake::Area    where;
				std::array<float, 16> v{};  // 0.3.2: its numbers, for a wound whose healing waits
			};
			std::chrono::steady_clock::time_point               healsAt{};  // 0.3.2: not painted again for healing alone before that
			std::unordered_map<std::uint32_t, Was>              shown;  // a mark's id -> as it was painted
			// 0.9.10: a face, read again only when its marks change, or every half minute (it was each second: 30 to 50 ms with 96 marks)
			std::chrono::steady_clock::time_point               read{};
			const Skin::Mesh*                                   loadedOf = nullptr;  // the reading the graphics card has
			// ENB edition: the skin's own textures with the scars in them, and what they were made of (the painting, the skin's textures)
			std::shared_ptr<Merge::Merged>                      merged;
			std::uint64_t                                       mergedAt = 0;
			const void*                                         mergedFrom[3]{};
			UINT                                                mergedMost = 0;
		};

		// one who has scars: the player, or another. Main thread. What follows works on g_me; Scope says who that is
		struct Body
		{
			RE::FormID                                      id = 0;  // 0: the player
			std::vector<Skin::Mark>                         marks;
			std::unordered_map<const RE::BSGeometry*, Kept> kept;
			std::unordered_map<std::uint32_t, std::uint64_t> stays;           // 0.9.48: marks whose own skin is hidden, and no other to tie them to (Retie)
			bool                                            waiting = false;  // 0.9.45: some of it is left for the next frames
			// 0.9.18: a skin that went and came back the same (a log: with 96 marks, one skin of the player's
			// placed and painted again in full every 1 to 3 s, 30 to 50 ms each: the drops felt in game). By its vertices
			std::unordered_map<std::uint64_t, std::pair<Kept, std::chrono::steady_clock::time_point>> gone;
			std::shared_ptr<const Skin::Mesh>               bare;  // the body as it was last seen bare
			std::uint32_t                                   kin = 0;        // 0.9.39: Kin::Kin, as last seen
			float                                           pace = -1.0f;   // the speed its marks' days are told by; < 0: not told yet
			float                                           base = -1.0f;   // 0.9.41: and a human's (its banes' wounds), as last told
			float                                           keeps = 1.0f;   // and the share of deep ones that stay
			std::set<std::uint32_t>                         onShow;         // 0.9.39: the marks laid on a skin drawn now (not under what is worn)
			std::shared_ptr<Render::Snapshot>               drawn;
			bool                                            atOnce = false;    // 0.3.2: healing too is painted now (the menu's ages, a balm)
			bool                                            mayMerge = false;  // ENB edition 0.2.0: another, within the video memory given (Tick)
			using Time = std::chrono::steady_clock::time_point;
			Time                                  last{}, lastBig{}, lastScar{}, lastBare{};
			std::array<Time, Magic::kFamilies>    spell{};
			std::array<float, Magic::kFamilies>   gathered{};
		};
		Body                                 g_player;
		std::unordered_map<RE::FormID, Body> g_others;
		Body*                                g_me = &g_player;
		std::size_t                          MostPlayer() { return static_cast<std::size_t>(std::clamp(Settings::Get().most, 16, static_cast<int>(Bake::kMost))); }
		constexpr std::size_t                kMostOther = 16, kMostOthers = 48, kMostFollower = 48;  // 0.9.15: a follower is seen all along

		struct Scope
		{
			Body* was = g_me;
			bool  wasBeast = g_beast;
			explicit Scope(RE::FormID a_who)
			{
				if (a_who && a_who != 0x14) {
					auto& b = g_others[a_who];
					b.id = a_who;
					g_me = &b;
					auto* actor = RE::TESForm::LookupByID<RE::Actor>(a_who);
					g_beast = actor && IsBeast(actor);
				} else {
					g_me = &g_player;
					g_beast = false;
				}
			}
			~Scope()
			{
				g_me = was;
				g_beast = wasBeast;
			}
			Scope(const Scope&) = delete;
		};
		// 0.9.45: the time the main thread gives us, for the log's hitches (Render.cpp). The outermost alone
		struct Timer
		{
			static inline int                           depth = 0;
			const std::chrono::steady_clock::time_point from = std::chrono::steady_clock::now();
			Timer() { ++depth; }
			~Timer()
			{
				if (!--depth)
					Render::Spent(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count());
			}
			Timer(const Timer&) = delete;
		};
		// whose marks are to be placed and painted in the next frames, one a frame (main thread)
		std::deque<RE::FormID> g_later;
		int                    g_steps = 0;  // since the last Tick
		std::deque<Strike>     g_strikes;    // 0.9.48: the second wounds to come, one a frame
		void                   Later(RE::FormID a_who)
		{
			if (std::ranges::find(g_later, a_who) == g_later.end())
				g_later.push_back(a_who);
			Render::WantStep();
		}
		// after a blow: in the next frame: several struck at once were all done in one. 0.9.48: the player too. The menu's (a_now): at once
		void Soon(bool a_now)
		{
			if (a_now)
				return Rebuild();
			g_me->waiting = true;
			Later(g_me->id);
		}
		std::size_t SkinsShown()  // 0.3.2: how many skins with scars are drawn now, everyone's
		{
			std::size_t n = g_player.drawn ? g_player.drawn->map.size() : 0;
			for (auto& [id, b] : g_others)
				n += b.drawn ? b.drawn->map.size() : 0;
			return n;
		}
		RE::Actor* Self() { return g_me->id ? RE::TESForm::LookupByID<RE::Actor>(g_me->id) : RE::PlayerCharacter::GetSingleton(); }

		// 0.9.11: the one worked on now, by the menu's groups (0 me, 1 followers, 2 people, 3 beasts)
		// 0.9.12: a beast's wounds as large as its body: a person is about 70 units around (its bound's radius); a wolf as one, a bear a
		// little more, a giant three times, a dragon five (at most)
		float BeastScale()
		{
			auto* a = Self();
			auto* root = a ? a->Get3D(false) : nullptr;
			if (!g_beast || !root)
				return 1.0f;
			const float r = root->worldBound.radius / (std::max)(0.1f, a->GetScale());
			return std::isfinite(r) ? std::clamp(r / 70.0f, 1.0f, 5.0f) : 1.0f;
		}

		int Group()
		{
			auto* a = Self();
			if (!g_me->id || !a)
				return 0;
			if (g_beast)
				return 3;
			return a->IsPlayerTeammate() ? 1 : 2;
		}
		// the settings as they are for that one: its face, its gore
		Settings ForThem()
		{
			Settings    s = Settings::Get();
			const auto& g = s.For(Group());
			s.face = s.face && (g.parts & 1);
			s.gore = g.gore;
			s.goreFace = g.goreFace != 0;
			return s;
		}
		// may a mark be there on that one, and how bad at most
		const char* Allowed(Skin::Mark& io)
		{
			const auto& g = Settings::Get().For(Group());
			if (!g.on)
				return "they are off in the settings";
			constexpr int bit[Rules::kParts]{ 127, 1, 2, 4, 8, 16, 32, 64 };
			if (!g_beast)
				if (const int part = Rules::PartAt(io.at, io.face, io.head != 0); !(g.parts & bit[std::clamp(part, 0, Rules::kParts - 1)]))
					return "that part of the body is off for them in the settings";
			io.level = (std::min)(io.level, static_cast<std::uint32_t>(g.worst));
			return nullptr;
		}
		bool       IsOther() { return g_me->id != 0; }
		int        OpenWounds() { return static_cast<int>(std::ranges::count_if(g_me->marks, [](const Skin::Mark& m) { return m.age < 1.0f && !Rules::IsBruise(m); })); }

		// 0.9.27: what Open Animation Replacer's conditions read (Oar.h), for everyone with marks
		void PublishStatus()
		{
			std::unordered_map<RE::FormID, Oar::Summary> all;
			if (!g_player.marks.empty())
				all[0x14] = Oar::Of(g_player.marks);
			if (const int side = Gear::Tried(); side && Settings::Get().gear) {  // 0.9.43: tried from the menu: the pose of the sling with it
				auto& me = all[0x14];
				for (const int p : { static_cast<int>(Rules::kArms), Rules::kArms + side * static_cast<int>(Fine::kPlaces), static_cast<int>(Rules::kAnywhere) })
					me[p].sling = true;
			}
			for (auto& [id, b] : g_others)
				if (!b.marks.empty())
					all[id] = Oar::Of(b.marks);
			Oar::Publish(std::move(all));
		}

		// what everyone shows, together
		void Publish()
		{
			PublishStatus();
			auto all = std::make_shared<Render::Snapshot>();
			const auto add = [&](const Body& b) {
				if (!b.drawn)
					return;
				for (auto& [g, d] : b.drawn->map)
					all->map[g] = d;
				all->keep.insert(all->keep.end(), b.drawn->keep.begin(), b.drawn->keep.end());
			};
			add(g_player);
			for (auto& [id, b] : g_others)
				add(b);
			Render::Publish(all->map.empty() ? nullptr : std::move(all));
		}

		std::uint64_t PrintOf(const Skin::Mark& m)
		{
			std::uint32_t q[8];
			std::memcpy(q, &m.at, 12);
			std::memcpy(q + 3, &m.way, 12);
			std::memcpy(q + 6, &m.half, 4);
			std::memcpy(q + 7, &m.wide, 4);
			std::uint64_t h = 1469598103934665603ull ^ m.id;
			for (auto x : q)
				h = (h ^ x) * 1099511628211ull;
			return h;
		}

		// which marks there are, and where: a mark that moved is placed again on the other skins
		std::uint64_t MarksPrint(bool a_head)  // the head's apart: they move with its face every second
		{
			std::uint64_t h = 7;
			for (auto& m : g_me->marks) {
				if ((m.head != 0) != a_head)
					continue;
				h = (h ^ PrintOf(m)) * 1099511628211ull;
			}
			return h;
		}

		float Roll()
		{
			static std::mt19937 rng{ std::random_device{}() };
			return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng);
		}

		// 0.9.6: the kinds of wounds the player accepts (Settings, [Kinds])
		bool KindOn(int a_weapon)
		{
			const auto& s = Settings::Get();
			switch (a_weapon) {
			case Rules::kMace:
			case Rules::kWarhammer:
			case Rules::kFist:
			case Rules::kHooves:
				return s.blunt;
			case Rules::kClaws:
			case Rules::kBite:
			case Rules::kHorns:
				return s.beasts;
			default:
				return s.cuts;
			}
		}
		bool FamilyOn(int a_family)
		{
			const auto& s = Settings::Get();
			switch (a_family) {
			case Magic::kFire:
			case Magic::kColdfire:
			case Magic::kLava:
			case Magic::kSun:
			case Magic::kScald:
			case Magic::kAcid:
				return s.burns;
			case Magic::kFrost:
				return s.cold;
			case Magic::kShock:
				return s.lightning;
			case Magic::kVenom:
			case Magic::kBlood:
			case Magic::kNecrotic:
				return s.rot;
			default:
				return s.strange;
			}
		}

		float Today()
		{
			auto* c = RE::Calendar::GetSingleton();
			const float d = c ? c->GetDaysPassed() : 0.0f;
			return std::isfinite(d) ? d : 0.0f;
		}
		// 0.9.41: what made a mark, kept with it: who, with what, where, the day (the menu tells it); silver, for a werewolf. a_how: said
		// when the weapon has no name (a claw, a fist, a spell's kind)
		void Story(Skin::Mark& k, RE::FormID a_by, RE::FormID a_with, const char* a_how)
		{
			auto*       by = a_by ? RE::TESForm::LookupByID(a_by) : nullptr;
			auto*       with = a_with ? RE::TESForm::LookupByID(a_with) : nullptr;
			auto*       actor = by ? by->As<RE::Actor>() : nullptr;
			const char* who = actor ? actor->GetDisplayFullName() : nullptr;
			Skin::Name(k.by, who ? who : "");
			const char* what = with ? with->GetName() : nullptr;
			Skin::Name(k.with, what && *what ? what : a_how ? a_how : "");
			std::string place;
			if (auto* self = Self()) {
				if (auto* l = self->GetCurrentLocation(); l && l->GetName() && *l->GetName())
					place = l->GetName();
				else if (auto* c = self->GetParentCell(); c && c->GetName() && *c->GetName())
					place = c->GetName();
			}
			Skin::Name(k.where, place);
			if (auto* cal = RE::Calendar::GetSingleton())
				Skin::Name(k.when, std::format("{} {}", static_cast<int>(cal->GetDay()), cal->GetMonthName()));
			if (auto* w = with ? with->As<RE::TESObjectWEAP>() : nullptr; w && w->HasKeywordString("WeapMaterialSilver"))
				k.cause |= Skin::Mark::kSilver;
		}
		// 0.9.41: in water, under the rain a minute, the blood that ran from the fresh wounds goes (not the wounds); a new one bleeds again
		bool Wash(RE::Actor* a_who, std::vector<Skin::Mark>& io_marks)
		{
			static std::unordered_map<RE::FormID, int> rained;
			if (!a_who || !Settings::Get().waterWashes)
				return false;
			auto*      state = a_who->AsActorState();
			auto*      cell = a_who->GetParentCell();
			auto*      sky = RE::Sky::GetSingleton();
			const bool wet = sky && sky->currentWeather && sky->currentWeather->data.flags.any(RE::TESWeather::WeatherDataFlag::kRainy) && cell && !cell->IsInteriorCell();
			int&       under = rained[a_who->GetFormID()];
			under = wet ? under + 1 : 0;
			if (rained.size() > 512)
				rained.clear();
			if (!(state && state->IsSwimming()) && under < 60)
				return false;
			bool changed = false;
			for (auto& m : io_marks)
				if (m.age < 1.0f && !(m.cause & Skin::Mark::kWashed) && !Rules::IsBruise(m)) {
					m.cause |= Skin::Mark::kWashed;
					changed = true;
				}
			if (changed && Settings::Get().debugLog)
				logger::info("{:08X}: the blood washed off the fresh wounds ({})", a_who->GetFormID(), state && state->IsSwimming() ? "water" : "rain");
			return changed;
		}
		// 0.9.41: a blow or a spell on the player, for the menu's "Last blows"; 0: on someone else, not kept
		std::uint64_t NewBlow(RE::FormID a_by, RE::FormID a_with, const char* a_kind, float a_hurt, bool a_spell)
		{
			if (IsOther())
				return 0;
			Blow  b;
			auto* by = a_by ? RE::TESForm::LookupByID<RE::Actor>(a_by) : nullptr;
			auto* with = a_with ? RE::TESForm::LookupByID(a_with) : nullptr;
			b.by = by && by->GetDisplayFullName() ? by->GetDisplayFullName() : "";
			const char* name = with ? with->GetName() : nullptr;
			b.with = name && *name ? std::format("{} ({})", name, a_kind ? a_kind : "") : a_kind ? a_kind : "";
			b.hurt = std::isfinite(a_hurt) ? a_hurt : 0.0f;
			b.spell = a_spell;
			if (auto* cal = RE::Calendar::GetSingleton(); cal && std::isfinite(cal->GetHour())) {
				const int minutes = static_cast<int>(cal->GetHour() * 60.0f);
				b.at = std::format("{:02}:{:02}", minutes / 60 % 24, minutes % 60);
			}
			std::scoped_lock l(g_blowLock);
			b.n = ++g_blowCount;
			g_blowsSeen.push_back(b);
			if (g_blowsSeen.size() > 12)
				g_blowsSeen.erase(g_blowsSeen.begin());
			return b.n;
		}
		// what came of it: the last word said is kept
		void SayBlow(std::uint64_t a_n, const std::string& a_why)
		{
			if (!a_n)
				return;
			std::scoped_lock l(g_blowLock);
			const auto it = std::ranges::find(g_blowsSeen, a_n, &Blow::n);
			if (it == g_blowsSeen.end())
				return;
			it->why = a_why;
			it->made = a_why.starts_with("scar ") || a_why.starts_with("bruise ") || a_why.starts_with("second wound");
			it->level = a_why.find("(lasting)") != std::string::npos ? 2u : a_why.find("(serious)") != std::string::npos ? 1u : 0u;
			it->part = -1;
			for (int p = 0; p < Rules::kParts; ++p)
				if (a_why.find(std::format(", {},", Rules::kPartNames[p].en)) != std::string::npos || a_why.find(std::format("({})", Rules::kPartNames[p].en)) != std::string::npos)
					it->part = p;
		}
		// 0.9.39: a vampire, a werewolf (werebear): by the race, by what the game tells of the player, by the power to change
		std::atomic<std::uint32_t> g_playerKin{ 0 };
		std::uint32_t              KinNow()
		{
			const auto& set = Settings::Get();
			auto*       who = Self();
			if (!who || !who->GetRace())
				return g_me->kin;  // not there: as last seen
			const auto on = [](RE::FormID a_global) {
				const auto* g = RE::TESForm::LookupByID<RE::TESGlobal>(a_global);
				return g && g->value > 0.0f;
			};
			const auto in = [&](RE::FormID a_faction) {
				const auto* f = RE::TESForm::LookupByID<RE::TESFaction>(a_faction);
				return f && who->IsInFaction(f);
			};
			const auto    id = Lower(who->GetRace()->GetFormEditorID() ? who->GetRace()->GetFormEditorID() : "");
			const bool    me = !IsOther();
			std::uint32_t k = Kin::kHuman;
			if (who->HasKeywordString("Vampire") || id.find("vampire") != std::string::npos || (me && on(0x0ED06D)))  // PlayerIsVampire
				k |= Kin::kVampire;
			auto* change = RE::TESForm::LookupByID<RE::SpellItem>(0x092C48);  // WerewolfChange, the beast form's power
			if (id.find("werewol") != std::string::npos || id.find("werebear") != std::string::npos || (change && who->HasSpell(change)) || (me && on(0x0ED06C)) ||  // PlayerIsWerewolf
				(!me && (in(0x043594) || in(0x0FF234))))  // WerewolfFaction, CompanionsCircle
				k |= Kin::kWerewolf;
			if (me)
				g_playerKin = k;
			return set.kin && (me || set.kinOthers) ? k : 0u;
		}
		Kin::Gift GiftOf(std::uint32_t a_kin) { return Kin::Of(a_kin, Settings::Get().vampire, Settings::Get().werewolf); }
		// 0.9.41: a vampire outdoors by day
		bool InSun()
		{
			auto* who = Self();
			auto* cell = who ? who->GetParentCell() : nullptr;
			auto* cal = RE::Calendar::GetSingleton();
			const float hour = cal ? cal->GetHour() : 12.0f;
			return cell && !cell->IsInteriorCell() && hour >= 6.0f && hour < 20.0f;
		}
		// the pace of that kind of being now: x the days of the game
		float PaceOf(std::uint32_t a_kin)
		{
			const auto& set = Settings::Get();
			if ((a_kin & Kin::kVampire) && set.banes && set.vampireSun != 1.0f && InSun())
				return set.healing * set.vampireSun;
			return set.healing * GiftOf(a_kin).speed;
		}
		// 0.9.41: a wound of its bane heals as a human's: silver on a werewolf, fire, lava, sun magic on a vampire
		bool Bane(const Skin::Mark& m, std::uint32_t a_kin)
		{
			if (!Settings::Get().banes)
				return false;
			return ((a_kin & Kin::kWerewolf) && (m.cause & Skin::Mark::kSilver)) || ((a_kin & Kin::kVampire) && (m.family == Magic::kFire || m.family == Magic::kLava || m.family == Magic::kSun));
		}
		// the one worked on now: x the days of the game
		float Speed() { return PaceOf(g_me->kin); }
		float SpeedOf(const Skin::Mark& m) { return Bane(m, g_me->kin) ? Settings::Get().healing : Speed(); }
		bool  Stays(const Skin::Mark& m) { return Kin::Stays(m, Settings::Get().permanent, Bane(m, g_me->kin) ? 1.0f : GiftOf(g_me->kin).keeps); }

		// the pace as it should be now: changed since the last look (bitten, cured, a setting, a save of before 0.9.39), each mark keeps its look
		void Repace()
		{
			const auto& set = Settings::Get();
			const auto  kin = KinNow();
			const auto  gift = GiftOf(kin);
			const float now = PaceOf(kin), was = g_me->pace < 0.0f ? now : g_me->pace, kept = g_me->pace < 0.0f ? gift.keeps : g_me->keeps;
			const float base = set.healing, baseWas = g_me->base < 0.0f ? base : g_me->base;   // 0.9.41: the pace of a bane's wound (a human's)
			if (kin != g_me->kin || now != was || gift.keeps != kept || base != baseWas) {
				for (auto& m : g_me->marks) {
					const bool  bw = Bane(m, g_me->kin), bn = Bane(m, kin);
					const float wasM = bw ? baseWas : was, nowM = bn ? base : now, keptM = bw ? 1.0f : kept, keepsM = bn ? 1.0f : gift.keeps;
					if (wasM != nowM || keptM != keepsM)
						Kin::Repace(m, Today(), wasM, nowM, Kin::Stays(m, set.permanent, keptM), Kin::Stays(m, set.permanent, keepsM), set.realTime);
				}
				if (set.debugLog && !g_me->marks.empty())
					logger::info("healing of {}: {}{}{}, x{:.2f} -> x{:.2f}, {:.0f}% of the deep scars stay", g_me->id ? std::format("{:08X}", g_me->id) : "the player", kin == 0 ? "human" : "", kin & Kin::kVampire ? "vampire " : "",
						kin & Kin::kWerewolf ? "werewolf" : "", was, now, gift.keeps * 100.0f);
			}
			g_me->kin = kin;
			g_me->pace = now;
			g_me->base = base;
			g_me->keeps = gift.keeps;
		}

		// the scars grow older with the days of the game; those that are over are forgotten
		void Heal()
		{
			Repace();
			const float today = Today();
			const bool  real = Settings::Get().realTime;
			for (auto& m : g_me->marks) {
				const float speed = SpeedOf(m);   // 0.9.41: a bane's wound at a human's pace
				m.soiled = Rules::Soiled(m, today);
				if (m.born <= Skin::kNotTold * 0.5f || m.born > today + 0.01f)  // a save of the 0.1, or an earlier day (a console, another calendar)
					Rules::SetBorn(m, today, speed, real);
				if (speed <= 0.0f) {
					m.strength = (std::min)(m.strength, 1.0f - m.care);
					continue;
				}
				const auto s = Rules::At(m.level, Stays(m), (today - m.born) * speed * m.rate, real);
				m.age = s.age;
				m.strength = s.strength * (1.0f - m.care);
				if (m.chop == Rules::kCut && m.level == Rules::kLasting && m.id % 10 == 3 && m.age > 1.6f)
					m.chop = Rules::kKeloid;  // 0.9.8: one deep cut in ten heals into a keloid
			}
			if (const auto n = std::erase_if(g_me->marks, [](const Skin::Mark& m) { return m.strength <= 0.001f; }); n && Settings::Get().debugLog)
				logger::info("{} scar(s) healed away, {} left", n, g_me->marks.size());
		}

		// room for one more. Full: the oldest light mark goes, never one kept for life; with none, the least worth keeping, unless the new
		// one is worth less (0.9.0: 70 blows on the player were lost so)
		bool Room(const Skin::Mark& a_new)
		{
			const bool other = g_me->id != 0;
			if (g_me->marks.size() < (!other ? MostPlayer() : Group() == 1 ? kMostFollower : kMostOther))
				return true;
			// 0.9.29: small old marks near one another become one patch; on the player and followers, who are seen all along
			if (const auto& set = Settings::Get(); set.melt && !g_beast && Group() <= 1)
				if (const int freed = Melt::Once(g_me->marks, Today(), Speed(), set.realTime)) {
					if (set.debugLog)
						logger::info("  full: {} old marks melted into one patch ({:.0f} lines)", freed + 1, g_me->marks.back().deep);
					return true;
				}
			// 0.9.15: someone else, full: a new wound always gets in (0.9.14's test: a follower with 16 marks, every one of 63 blows
			// refused, "the scars there matter more", and none of the 16 seen: under the armour, or inside the mouth, a skin no longer
			// read as one). First a mark shown on no skin at all, then the oldest; never one kept by choice
			if (other) {
				std::set<std::uint32_t> shown;
				for (auto& [g, k] : g_me->kept)
					for (auto& pl : k.placed)
						shown.insert(pl.first);
				auto pick = g_me->marks.end();
				for (int pass = g_me->waiting ? 1 : 0; pass < 2 && pick == g_me->marks.end(); ++pass)
					for (auto it = g_me->marks.begin(); it != g_me->marks.end(); ++it)
						if (it->fate != Rules::kKeep && (pass == 1 || !shown.contains(it->id)) && (pick == g_me->marks.end() || it->age > pick->age))
							pick = it;
				if (pick != g_me->marks.end()) {
					if (Settings::Get().debugLog)
						logger::info("  full: mark {} gives its room ({})", pick->id, shown.contains(pick->id) ? "the oldest" : "shown nowhere");
					g_me->marks.erase(pick);
					return true;
				}
			}
			const int  p = Settings::Get().permanent;
			auto       oldest = g_me->marks.end();
			for (auto it = g_me->marks.begin(); it != g_me->marks.end(); ++it)
				if (it->level == Rules::kLight && it->fate != Rules::kKeep && !Stays(*it) && (oldest == g_me->marks.end() || it->age > oldest->age))
					oldest = it;
			if (oldest != g_me->marks.end() && (a_new.age < 0.5f || Rules::Worth(*oldest, p) <= Rules::Worth(a_new, p))) {
				if (Settings::Get().debugLog)
					logger::info("  full: the oldest light mark ({}) gives its room", oldest->id);
				g_me->marks.erase(oldest);
				return true;
			}
			const auto least = std::ranges::min_element(g_me->marks, {}, [&](const Skin::Mark& m) { return Rules::Worth(m, p); });
			if (Rules::Worth(*least, p) > Rules::Worth(a_new, p))
				return false;
			g_me->marks.erase(least);
			return true;
		}

		float HalfOnce(std::uint16_t a_h)
		{
			const std::uint32_t s = (a_h >> 15) & 1, e = (a_h >> 10) & 31, f = a_h & 1023;
			const float         v = e == 0 ? std::ldexp(static_cast<float>(f), -24) : e == 31 ? 0.0f : std::ldexp(static_cast<float>(f | 1024), static_cast<int>(e) - 25);
			return s ? -v : v;
		}
		// 0.9.21: the 65536 values worked out once (a log: posing a body took most of a blow's 6.5 ms, two calls of ldexp
		// for each weight of each vertex)
		float Half(std::uint16_t a_h)
		{
			static const std::vector<float> table = [] {
				std::vector<float> t(65536);
				for (std::uint32_t i = 0; i < 65536; ++i)
					t[i] = HalfOnce(static_cast<std::uint16_t>(i));
				return t;
			}();
			return table[a_h];
		}

		// a mesh as it stands in the world at this moment: every vertex carried by its bones. False: no bones to carry it
		bool Pose(RE::BSGeometry* a_geom, Skin::Mesh& io_mesh)
		{
			auto* skin = a_geom->GetGeometryRuntimeData().skinInstance.get();
			auto* data = skin ? skin->skinData.get() : nullptr;
			auto* parts = PartsOf(a_geom);
			if (!data || !parts || !skin->bones)
				return false;
			RE::BSGraphics::VertexDesc desc = parts->partitions[0].buffData->vertexDesc;
			const std::uint32_t        stride = desc.GetSize(), at = desc.GetAttributeOffset(RE::BSGraphics::Vertex::VA_SKINNING), n = data->GetBoneCount();
			if (!desc.HasFlag(RE::BSGraphics::Vertex::VF_SKINNED) || at + 12 > stride || n == 0 || n > 512 || io_mesh.pos.size() != parts->vertexCount)
				return false;
			thread_local std::vector<RE::NiTransform> to;
			thread_local std::vector<char>            has;
			to.assign(n, RE::NiTransform{});
			has.assign(n, 0);
			for (std::uint32_t b = 0; b < n; ++b)
				if (skin->bones[b]) {
					to[b] = skin->bones[b]->world * data->GetBoneData()[b].skinToBone;
					has[b] = 1;
				}
			const std::uint8_t* raw = parts->partitions[0].buffData->rawVertexData;
			for (std::uint32_t v = 0; v < parts->vertexCount; ++v) {
				const std::uint8_t* q = raw + static_cast<std::size_t>(v) * stride + at;
				std::uint16_t       w[4];
				std::memcpy(w, q, 8);
				const RE::NiPoint3 p(io_mesh.pos[v].x - io_mesh.lift.x, io_mesh.pos[v].y - io_mesh.lift.y, io_mesh.pos[v].z - io_mesh.lift.z);
				RE::NiPoint3       sum(0, 0, 0);
				float              all = 0;
				for (int k = 0; k < 4; ++k) {
					const float x = Half(w[k]);
					if (x <= 0.0f || q[8 + k] >= n || !has[q[8 + k]])
						continue;
					sum += (to[q[8 + k]] * p) * x;
					all += x;
				}
				if (all < 0.01f)
					return false;
				io_mesh.pos[v] = { sum.x / all, sum.y / all, sum.z / all };
			}
			return true;
		}

		bool Helmet(RE::Actor* a_actor)
		{
			using S = RE::BGSBipedObjectForm::BipedObjectSlot;
			for (auto slot : { S::kHead, S::kHair })
				if (auto* a = a_actor->GetWornArmor(slot); a && !a->IsClothing() && a->armorRating > 0)
					return true;
			return false;
		}

		// the body as it was last seen bare: an armour takes it away, but a heavy blow still bruises what is under
		void                              Remember()
		{
			auto&      last = g_me->lastBare;
			const auto now = std::chrono::steady_clock::now();
			auto*      player = Self();
			if (now - last < (g_me->bare ? 60s : 5s) || !player || !player->Is3DLoaded() || player->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kBody))
				return;
			last = now;
			for (auto& s : Skins()) {
				auto m = std::make_shared<Skin::Mesh>();
				if (s.part != Part::kSkin || s.first || s.head || Read(s.geom.get(), *m))
					continue;
				float trunk = 0;
				for (auto& t : m->tris)
					if (const auto c = m->pos[t[0]]; c.z > 68.0f && std::fabs(c.x) < 16.0f)
						trunk += 0.5f * Skin::Len(Skin::TriNormal(*m, t));
				if (trunk > 1700.0f) {
					if (Settings::Get().debugLog && !g_me->bare)
						logger::info("body remembered: '{}' ({} vertices)", m->name, m->pos.size());
					g_me->bare = std::move(m);
					return;
				}
			}
		}

		// clothes, not an armour: they stop no blade
		bool IsCloth(RE::Actor* a_actor, RE::NiAVObject* a_geom)
		{
			const auto& biped = a_actor->GetBiped(false);
			if (!biped)
				return false;
			for (auto* n = a_geom; n; n = n->parent)
				for (auto& o : biped->objects)
					if (o.partClone && o.partClone.get() == n) {
						const auto* worn = o.item ? o.item->As<RE::TESObjectARMO>() : nullptr;
						return worn && worn->IsClothing();
					}
			return false;
		}

		// its angle on the skin, in degrees from the level: 90 is upright
		float AngleOf(const V3& a_way, const V3& a_n)
		{
			const V3 across = Skin::Unit(Skin::Cross(std::fabs(a_n.z) < 0.9f ? V3{ 0, 0, 1 } : V3{ 1, 0, 0 }, a_n)), up = Skin::Cross(a_n, across);
			float    a = std::atan2(Skin::Dot(a_way, up), Skin::Dot(a_way, across)) * 57.29578f;
			return a > 90.0f ? a - 180.0f : a < -90.0f ? a + 180.0f : a;
		}

		V3 Of(const RE::NiPoint3& p) { return { p.x, p.y, p.z }; }

		// what is worn over the skin, and can stop a blow: everything else that is skinned and drawn, hair, eyes and face left out
		bool IsCover(RE::BSGeometry* a_geom)
		{
			if (PartOf(a_geom) != Part::kNone || a_geom->GetFlags().any(RE::NiAVObject::Flag::kHidden) || !PartsOf(a_geom) || netimmerse_cast<RE::BSDynamicTriShape*>(a_geom))
				return false;
			const auto name = Lower(a_geom->name.c_str());
			if (IsPrivate(name))
				return false;  // 0.2.7: bare skin, not worn
			if (name.find("[ovl") != std::string::npos || name.find("[sovl") != std::string::npos || name.find("virtual") != std::string::npos || name.find("collision") != std::string::npos ||
				name.find("hair") != std::string::npos)
				return false;
			// hair stops nothing (0.9.4's log: "stopped by 'Hair'"): a piece worn only on the hair's slots (31, 41)
			if (auto* d = netimmerse_cast<RE::BSDismemberSkinInstance*>(a_geom->GetGeometryRuntimeData().skinInstance.get())) {
				const auto& r = d->GetRuntimeData();
				bool        hair = r.numPartitions > 0 && r.partitions;
				for (std::int32_t i = 0; hair && i < r.numPartitions; ++i)
					hair = r.partitions[i].slot % 100 == 31 || r.partitions[i].slot % 100 == 41;
				if (hair)
					return false;
			}
			auto* lsp = netimmerse_cast<RE::BSLightingShaderProperty*>(a_geom->GetGeometryRuntimeData().shaderProperty.get());
			if (!lsp)
				return false;
			if (IsGameMaterial(lsp->material)) {
				using F = RE::BSShaderMaterial::Feature;
				const auto f = lsp->material->GetFeature();
				return f != F::kHairTint && f != F::kEye && f != F::kFaceGen;
			}
			return true;
		}

		// a scar made on a bit of skin (the body shown in an armour's hole) is tied to the whole body as soon as that is bare
		void Retie(const std::vector<Shown>& a_skins)
		{
			std::vector<const Skin::Mesh*> at[2];  // the body's, the head's
			std::uint64_t                  shown[2]{ 1469598103934665603ull, 1469598103934665603ull };  // which ones, and their shape
			for (auto& s : a_skins)
				if (s.part == Part::kSkin && !s.first)
					if (const auto it = g_me->kept.find(s.geom.get()); it != g_me->kept.end() && it->second.mesh && !it->second.mesh->pos.empty()) {
						at[s.head].push_back(it->second.mesh.get());
						for (const auto x : { it->second.print, it->second.mesh->Kind() })
							shown[s.head] = (shown[s.head] ^ x) * 1099511628211ull;
					}
			if (g_me->stays.size() > 1024)
				g_me->stays.clear();
			for (auto& m : g_me->marks) {
				// the same mark, the same skins: the same answer (boots over scarred feet: 5 to 14 ms at each blow)
				const auto asked = (PrintOf(m) ^ shown[m.head != 0] ^ m.kind) * 1099511628211ull;
				if (const auto it = g_me->stays.find(m.id); it != g_me->stays.end() && it->second == asked)
					continue;
				const auto* best = Skin::Better(at[m.head != 0], m);
				if (!best) {
					g_me->stays[m.id] = asked;
					continue;
				}
				Skin::Mark again = m;
				if (Skin::Tie(*best, Skin::Closest(*best, m.at, m.face, 1.2f), m.way, again)) {
					m = again;
					if (Settings::Get().debugLog)
						logger::info("scar {} now tied to '{}' ({} vertices)", m.id, best->name, best->pos.size());
				}
			}
		}

		// 0.9.48: the skins of someone and what covers them, as they stand at one moment. Kept a moment: the second wound of a blow is worked out
		// in the next frame on the same, and so are two blows in the same frame
		struct Posed
		{
			std::string                       name;
			std::shared_ptr<const Skin::Mesh> rest, now;  // now: empty if it cannot be told
			bool                              head = false;
			V3                                lo{ 1e9f, 1e9f, 1e9f }, hi{ -1e9f, -1e9f, -1e9f };  // around `now`: a ray that misses it misses the piece
		};
		struct Stand
		{
			RE::FormID                            who = 0;
			bool                                  armour = false, face = false;
			std::vector<Posed>                    skins, covers;  // covers: what can stop a blow: not the clothes
			std::string                           why = "no bare skin shown";
			std::chrono::steady_clock::time_point at{};
		};
		std::optional<Stand> g_stand;

		const Stand& StandOf(RE::Actor* a_who, bool a_armour, bool a_face, std::chrono::milliseconds a_old)
		{
			if (g_stand && g_stand->who == g_me->id && g_stand->armour == a_armour && g_stand->face == a_face && std::chrono::steady_clock::now() - g_stand->at < a_old)
				return *g_stand;
			auto& out = g_stand.emplace();
			out.who = g_me->id;
			out.armour = a_armour;
			out.face = a_face;
			std::vector<RE::NiPointer<RE::BSGeometry>> of;  // the skins', then the covers'
			for (auto& shown : Skins()) {
				if (shown.part != Part::kSkin || shown.first || (shown.head && !a_face))
					continue;
				Posed p;
				p.head = shown.head;
				p.name = shown.geom->name.c_str();
				if (auto* w = ReadKeptOr(shown.geom.get(), p.rest)) {
					out.why = p.name + ": " + w;
					continue;
				}
				out.skins.push_back(std::move(p));
				of.push_back(shown.geom);
			}
			if (a_armour)
				RE::BSVisit::TraverseScenegraphGeometries(a_who->Get3D(false), [&](RE::BSGeometry* g) {
					Posed p;
					if (g && IsCover(g) && !IsCloth(a_who, g) && !ReadKeptOr(g, p.rest)) {
						p.name = g->name.c_str();
						out.covers.push_back(std::move(p));
						of.push_back(RE::NiPointer<RE::BSGeometry>(g));
					}
					return RE::BSVisit::BSVisitControl::kContinue;
				});
			// each piece apart, on several cores: the main thread waits here, nothing moves meanwhile
			std::vector<std::size_t> each(of.size());
			for (std::size_t i = 0; i < each.size(); ++i)
				each[i] = i;
			std::for_each(std::execution::par, each.begin(), each.end(), [&](std::size_t i) {
				auto& p = i < out.skins.size() ? out.skins[i] : out.covers[i - out.skins.size()];
				auto  now = std::make_shared<Skin::Mesh>();
				now->lift = p.rest->lift;
				now->pos = p.rest->pos;  // 0.9.21: not the names and places on the texture, which the posed one never uses
				now->tris = p.rest->tris;
				if (!Pose(of[i].get(), *now))
					now->pos.clear();
				for (auto& v : now->pos) {
					p.lo = { (std::min)(p.lo.x, v.x), (std::min)(p.lo.y, v.y), (std::min)(p.lo.z, v.z) };
					p.hi = { (std::max)(p.hi.x, v.x), (std::max)(p.hi.y, v.y), (std::max)(p.hi.z, v.z) };
				}
				p.now = std::move(now);
			});
			std::erase_if(out.covers, [](const Posed& p) { return p.now->pos.empty(); });
			out.at = std::chrono::steady_clock::now();
			return out;
		}

		// 0.9.41: the marks of the one worked on now, as the menu shows them
		std::vector<View> ViewsOf();
		void ShowView()
		{
			if (g_me->id)
				return;
			auto v = ViewsOf();
			std::scoped_lock l(g_viewLock);
			g_view = std::move(v);
		}
		std::vector<View> ViewsOf()
		{
			std::vector<View> v;
			for (auto& m : g_me->marks) {
				int n = 0;
				for (auto& [g, k] : g_me->kept)
					n += static_cast<int>(std::ranges::count(k.placed, m.id, &std::pair<std::uint32_t, Skin::Placed>::first));
				View w;
			w.id = m.id;
			w.place = static_cast<int>(m.place) - 1;
			w.weapon = m.weapon;
			w.family = m.family;
			w.shape = m.chop;
			w.level = m.level;
			w.fate = m.fate;
			w.stays = Stays(m);
			w.head = m.head != 0;
			w.strength = m.strength;
			w.age = m.age;
			w.part = Rules::PartAt(m.at, m.face, m.head != 0);
			w.side = Fine::Side(m);
			w.bandaged = m.rate > 1.01f;
			w.unwrap = Rules::MayUnbandage(m);
			w.care = m.care;
			w.infection = Dirt::Risk(m);
			w.bandage = Rules::MayBandage(m);
			w.balm = Rules::MayBalm(m, Today());
			w.skins = n;
			w.by = Skin::Said(m.by);
			w.with = Skin::Said(m.with);
			w.where = Skin::Said(m.where);
			w.when = Skin::Said(m.when);
			w.bane = Bane(m, g_me->kin);
			w.soiled = m.soiled;
			v.push_back(w);
			}
			return v;
		}
		std::vector<Team> g_team;  // 0.9.41: under g_viewLock
	}

	bool French()
	{
		static const bool is = []() {
			auto* s = RE::GetINISetting("sLanguage:General");
			return s && s->GetType() == RE::Setting::Type::kString && s->GetString() && _stricmp(s->GetString(), "FRENCH") == 0;
		}();
		return is;
	}

	const char* PlaceName(int a_place)
	{
		if (a_place < 0 || a_place >= kPlaces)
			return "?";
		return French() ? Places::kAll[a_place].fr : Places::kAll[a_place].en;
	}

	std::vector<View> List()
	{
		std::scoped_lock l(g_viewLock);
		return g_view;
	}
	std::vector<Team> Followers()
	{
		std::scoped_lock l(g_viewLock);
		return g_team;
	}
	std::vector<Blow> Blows()
	{
		std::scoped_lock  l(g_blowLock);
		std::vector<Blow> out(g_blowsSeen.rbegin(), g_blowsSeen.rend());
		return out;
	}

	void Make(int a_place)
	{
		if (a_place < 0 || a_place >= kPlaces)
			return;
		const auto& s = Places::kAll[a_place];
		Skin::Found best;
		Skin::Mesh  on;
		std::string why = "no skin there (an armour on it?)";
		for (auto& shown : Skins()) {
			if (shown.part != Part::kSkin || shown.first || shown.head)
				continue;
			Skin::Mesh m;
			if (auto* w = Read(shown.geom.get(), m)) {
				why = std::string(shown.geom->name.c_str()) + ": " + w;
				continue;
			}
			const auto f = Places::Find(m, s);
			if (f.tri >= 0 && f.dist < best.dist) {
				best = f;
				on = std::move(m);
			}
		}
		Skin::Mark k = Places::Start(s);
		k.id = g_next;
		k.place = static_cast<std::uint32_t>(a_place) + 1;
		k.seed = static_cast<float>(k.id % 97) * 1.37f;
		if (best.tri < 0 || !Skin::Tie(on, best, s.way, k)) {
			logger::info("scar: '{}' not made: {}", s.en, why);
			Tell("No bare skin there: take the armour off", "Pas de peau visible ici : enlève l'armure");
			return;
		}
		k.level = Rules::kLasting;
		k.born = Today();
		++g_next;
		if (!Room(k))
			g_me->marks.erase(g_me->marks.begin());
		g_me->marks.push_back(k);
		logger::info("scar {}: '{}' on '{}' ({} vertices) at ({:.1f}, {:.1f}, {:.1f}), facing ({:.2f}, {:.2f}, {:.2f})", k.id, s.en, on.name, on.pos.size(), k.at.x, k.at.y, k.at.z, k.face.x,
			k.face.y, k.face.z);
		Tell(s.en, s.fr);
		Rebuild();
	}

	bool HasPersonsBody(const RE::TESRace* a_race)
	{
		// 0.9.39: every vampire race of the game, and those of mods (Tainted Blood's hybrids), is marked as not playable: no blow left a mark on a
		// vampire. A person's: ActorTypeNPC, and a head with a face (a werewolf's, a vampire lord's form has neither)
		return a_race && (a_race->GetPlayable() || (a_race->HasKeywordID(0x013794) && a_race->data.flags.any(RE::RACE_DATA::Flag::kFaceGenHead)));
	}
	float         Pace() { const Scope me(0); return Speed(); }
	bool          OnShow(std::uint32_t a_id) { return g_player.onShow.contains(a_id); }
	std::uint32_t PlayerKin() { return g_playerKin; }

	// said once for each race: 0.9.38 and before gave up without a word
	static void BeastForm(const RE::TESRace* a_race)
	{
		static RE::FormID told = 0;
		if (std::exchange(told, a_race->GetFormID()) != a_race->GetFormID())
			logger::info("no mark on the player's race {:08X} '{}': a beast's form", a_race->GetFormID(), a_race->GetFormEditorID() ? a_race->GetFormEditorID() : "");
	}

	// 0.9.47: [Blows] bOnlyStrong: a boss (the game's own mark on who leads a place), a dragon, or many levels above the player. Who was
	// called by one counts as that one. Nobody (a trap, a fall): no
	static bool StrongEnough(RE::FormID a_by)
	{
		auto* a = a_by && a_by != 0x14 ? RE::TESForm::LookupByID<RE::Actor>(a_by) : nullptr;
		auto* me = RE::PlayerCharacter::GetSingleton();
		if (!a || !me)
			return false;
		if (a->IsCommandedActor())
			if (const auto lord = a->GetCommandingActor(); lord && lord.get() != me)
				a = lord.get();
		const auto*              x = a->extraList.GetByType<RE::ExtraLocationRefType>();
		constexpr RE::FormID     kBoss = 0x130F7;  // Skyrim.esm, LCRT "Boss"
		const bool               boss = x && x->locRefType && reinterpret_cast<const RE::TESForm*>(x->locRefType)->GetFormID() == kBoss;
		return Rules::Strong(boss, a->HasKeywordString("ActorTypeDragon"), a->GetLevel(), me->GetLevel(), Settings::Get().strongerBy);
	}

	// 0.9.48: the second wound of a blow, in a frame of its own (Step): all of it within one took 20 to 55 ms
	static void Again(const Strike& a_s)
	{
		if (g_strikes.size() < 32)
			g_strikes.push_back(a_s);
		Render::WantStep();
	}

	void Take(const Strike& a_s)
	{
		const Timer    timer;
		const Scope    scope(a_s.who);
		const Settings theirs = ForThem();
		const auto&    set = theirs;
		auto*       player = Self();
		auto*       race = player ? player->GetRace() : nullptr;
		if (!race || a_s.blow.weapon < 0 || a_s.blow.weapon >= Rules::kWeapons)
			return;
		if (!a_s.who && !HasPersonsBody(race))
			return BeastForm(race);  // a werewolf's hide, a vampire lord's
		auto       wound = Rules::Decide(a_s.blow, a_s.test || a_s.extra || a_s.sure ? 0.0f : Roll(), a_s.test ? 1.0f : set.often);
		auto &                                       last = g_me->last, &lastBig = g_me->lastBig;
		const auto                                   now = std::chrono::steady_clock::now();
		const auto                                   blow = NewBlow(a_s.by, a_s.with, French() ? Rules::kNames[a_s.blow.weapon].fr : Rules::kNames[a_s.blow.weapon].en, a_s.blow.hurt, false);
		const auto                                   say = [&](const std::string& a_why) {
			if (set.debugLog)
				logger::info("  {} (score {:.2f}): {}", Rules::kNames[a_s.blow.weapon].en, wound.score, a_why);
			SayBlow(blow, a_why);
		};
		if (!wound.make)
			return say("no scar, by luck");
		if (!a_s.who && !a_s.test && !a_s.extra && set.onlyStrong && !StrongEnough(a_s.by))
			return say("only bosses and much stronger enemies wound you, in the settings");
		if (!a_s.test && !KindOn(a_s.blow.weapon))
			return say("that kind of wound is off in the settings");
		if (!a_s.test && !a_s.extra && std::chrono::duration<float>(now - last).count() < set.gap)
			return say("too soon after the last one");
		const auto start = std::chrono::steady_clock::now();

		// the ray through the box first (slabs, 1 unit wider)
		const auto ray = [](const Posed& a_p, const V3& a_from, const V3& a_dir) {
			float t0 = 0.0f, t1 = 1e9f;
			const float o[3]{ a_from.x, a_from.y, a_from.z }, d[3]{ a_dir.x, a_dir.y, a_dir.z }, l[3]{ a_p.lo.x - 1, a_p.lo.y - 1, a_p.lo.z - 1 }, h[3]{ a_p.hi.x + 1, a_p.hi.y + 1, a_p.hi.z + 1 };
			for (int i = 0; i < 3; ++i) {
				if (std::fabs(d[i]) < 1e-8f) {
					if (o[i] < l[i] || o[i] > h[i])
						return Skin::Found{};
					continue;
				}
				float a = (l[i] - o[i]) / d[i], b = (h[i] - o[i]) / d[i];
				if (a > b)
					std::swap(a, b);
				t0 = (std::max)(t0, a);
				t1 = (std::min)(t1, b);
				if (t0 > t1)
					return Skin::Found{};
			}
			return Skin::Ray(*a_p.now, a_from, a_dir);
		};
		using namespace std::chrono_literals;
		// 0.9.11: a beast's fur shells are no armour
		const Stand&       stand = StandOf(player, set.armour && !a_s.test && !g_beast, set.face, a_s.extra ? 250ms : 5ms);
		std::vector<Posed> skins;
		const auto&        covers = stand.covers;
		bool               bruise = false;
		Skin::Found        at_;
		const std::string& why = stand.why;
		for (auto& p : stand.skins)
			// 0.9.13: a beast has no head apart: the part the game told is not looked for (0.9.12's test: every blow on a beast, "no bare skin shown")
			if (g_beast || !((a_s.head && !p.head) || (a_s.part && (a_s.part == Rules::kHead) != p.head)))
				skins.push_back(p);
		const double readMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
		if (skins.empty() && covers.empty())
			return say(why);
		// the first armour met on a way in
		struct Met
		{
			Skin::Found  f;
			const Posed* by = nullptr;
		};
		const auto stop = [&](const V3& a_from, const V3& a_in) {
			Met m;
			m.f.dist = 1e9f;
			for (auto& c : covers)
				if (const auto f = ray(c, a_from, a_in); f.tri >= 0 && f.dist < m.f.dist)
					m = { f, &c };
			return m;
		};
		// the body is not there under most armours: the one last seen bare takes the bruise, and shows it once undressed
		const auto under = [&](const Skin::Found& a_f) {
			Posed p;
			p.name = "the body under the armour";
			p.rest = g_me->bare;
			static const auto none = std::make_shared<const Skin::Mesh>();
			p.now = none;
			skins.push_back(std::move(p));
			bruise = true;
			at_ = a_f;
			return static_cast<int>(skins.size()) - 1;
		};
		V3           in = Of(a_s.in);
		const auto   bareHead = [&] { return std::ranges::any_of(skins, &Posed::head) && !Helmet(player); };
		// what the armour stopped may still graze a bare face
		const auto   graze = [&] {
			if (a_s.test || a_s.extra || !set.face || !bareHead() || Roll() > 0.20f)
				return;
			Strike more = a_s;
			more.extra = true;
			more.part = Rules::kHead;
			more.blow.hurt *= 0.6f;
			more.blow.power = more.blow.crit = false;
			Again(more);
		};
		int          on = -1;
		Skin::Found& at = at_;
		const char*  how = "where it struck";
		bool         told = true;
		const bool   arrow = a_s.blow.weapon == Rules::kArrow;
		int          part = g_beast ? Rules::kAnywhere : a_s.part;  // a beast's body has none of a person's parts
		V3           from = Of(a_s.at) - in * 40.0f;
		bool         met_ = a_s.placed && !part && arrow;
		// a weapon seen moving is followed along its way, from several places of its length, to the first thing it meets
		if (!arrow && !part && !a_s.test && a_s.measured) {
			const V3    move = Skin::Unit(Of(a_s.swing)), blade = Of(a_s.blade), hand = Of(a_s.hand);
			const float length = Skin::Len(blade) > 0.5f ? Rules::kLength[a_s.blow.weapon] : 0.0f;
			float       best = 70.0f;
			for (const float f : { 0.9f, 0.7f, 0.5f, 0.3f }) {
				const V3 tip = hand + blade * (length * f) - move * 30.0f;
				float    d = stop(tip, move).f.dist;
				for (auto& s : skins)
					if (!s.now->pos.empty())
						if (const auto r = ray(s, tip, move); r.tri >= 0)
							d = (std::min)(d, r.dist);
				if (std::fabs(d - 30.0f) < best) {
					best = std::fabs(d - 30.0f);
					from = tip;
					in = move;
					met_ = true;
				}
				if (length <= 0.0f)
					break;
			}
			how = "where the weapon met it";
		}
		if (met_) {
			// along the way in, from outside: the first skin met, if nothing worn is met before
			for (std::size_t i = 0; i < skins.size(); ++i)
				if (!skins[i].now->pos.empty())
					if (const auto f = ray(skins[i], from, in); f.tri >= 0 && f.dist < at.dist && f.dist < 100.0f) {
						at = f;
						on = static_cast<int>(i);
					}
			if (on < 0 && arrow)  // beside it: the nearest skin
				for (std::size_t i = 0; i < skins.size(); ++i)
					if (!skins[i].now->pos.empty())
						if (const auto f = Skin::Closest(*skins[i].now, Of(a_s.at), in * -1.0f, 14.0f); f.tri >= 0 && f.dist < at.dist) {
							at = f;
							on = static_cast<int>(i);
							how = "the nearest skin to it";
						}
			const auto  met = stop(from, in);
			const float stopped = met.f.dist;
			const float reach = on >= 0 ? Skin::Dot(at.at - from, in) : 1e9f;
			if (stopped < 100.0f && stopped < reach - 0.3f) {
				graze();
				if (!Rules::Bruises(a_s.blow.weapon, wound.score))
					return say(std::format("stopped by '{}'", met.by->name));
				how = "through the armour";
				bruise = true;
				if (on < 0 || reach - stopped > 8.0f) {
					const auto& m = *met.by->rest;
					const auto& q = m.tris[met.f.tri];
					const V3    p = m.pos[q[0]] * met.f.w[0] + m.pos[q[1]] * met.f.w[1] + m.pos[q[2]] * met.f.w[2];
					const auto  f = g_me->bare ? Skin::Closest(*g_me->bare, p, Skin::Unit(Skin::TriNormal(m, q)), 9.0f) : Skin::Found{};
					if (f.tri < 0)
						return say(std::format("stopped by '{}'{}", met.by->name, g_me->bare ? "" : " (the body under it was not seen bare yet)"));
					on = under(f);
					told = false;
				}
			}
			if (bruise) {
			} else if (on < 0 && stopped > 1e8f)
				told = false;  // far from everything: the third person's body does not follow in first person
			else if (on < 0)
				return say("not on the skin");
		}
		// the rays missed (they go straight, the weapon turns): the skin nearest to the weapon's way. The weapon, from the hand to the tip,
		// swept along its movement 35 units before and after where the game told it: in a log it was 30 to 40 units from the
		// skin at that moment, gone past or not come yet. Unless an armour is nearer. One pass over the vertices of each mesh (0.9.4 asked
		// the triangles nine times, of every armour piece: a blow took 35 ms instead of 10, 157 at most)
		if (on < 0 && !bruise && !arrow && !part && !a_s.test && !a_s.extra && a_s.measured && set.bladeReach > 0.0f) {
			const V3    blade = Of(a_s.blade), hand = Of(a_s.hand), move = Skin::Unit(Of(a_s.swing));
			const float length = Skin::Len(blade) > 0.5f ? Rules::kLength[a_s.blow.weapon] : 0.0f;
			const V3    along = length > 0.0f ? Skin::Unit(blade) : V3{};
			V3          sweep = move - along * Skin::Dot(move, along);
			sweep = Skin::Len(sweep) > 0.2f ? Skin::Unit(sweep) : V3{};
			constexpr float kSweep = 35.0f;
			struct Near
			{
				float         dist = 1e9f, score = 1e9f;
				std::uint32_t v = 0;
			};
			const auto nearest = [&](const Skin::Mesh& a_m) {
				Near n;
				for (std::uint32_t i = 0; i < a_m.pos.size(); ++i) {
					const V3    e = a_m.pos[i] - hand;
					const float u = length > 0.0f ? std::clamp(Skin::Dot(e, along), 0.15f * length, length) : 0.0f;
					const float w = std::clamp(Skin::Dot(e, sweep), -kSweep, kSweep);
					const float d = Skin::Len(e - along * u - sweep * w), s = d + 0.15f * std::fabs(w);  // nearer the place told, a little
					if (s < n.score)
						n = { d, s, i };
				}
				return n;
			};
			Near skin, worn;
			int  which = -1;
			const Posed* by = nullptr;
			for (std::size_t j = 0; j < skins.size(); ++j)
				if (!skins[j].now->pos.empty())
					if (const auto n = nearest(*skins[j].now); n.score < skin.score) {
						skin = n;
						which = static_cast<int>(j);
					}
			for (auto& c : covers)
				if (const auto n = nearest(*c.now); n.score < worn.score) {
					worn = n;
					by = &c;
				}
			const bool first = !IsOther() && RE::PlayerCamera::GetSingleton() && RE::PlayerCamera::GetSingleton()->IsInFirstPerson();
			if (set.debugLog)
				logger::info("  nearest to the weapon's way: skin {}, armour {}{}", which >= 0 ? std::format("{:.1f} ('{}')", skin.dist, skins[which].name) : std::string("none"),
					by ? std::format("{:.1f} ('{}')", worn.dist, by->name) : std::string("none"), first ? ", first person" : "");
			const float reach = set.bladeReach;
			if (by && worn.dist <= reach && (which < 0 || worn.score < skin.score - 1.5f)) {
				// the armour was nearer: what it covers is struck through it
				graze();
				if (!Rules::Bruises(a_s.blow.weapon, wound.score))
					return say(std::format("stopped by '{}', nearest to the weapon", by->name));
				const auto f0 = Skin::Closest(*by->now, by->now->pos[worn.v], {}, 0.5f);
				if (f0.tri < 0)
					return say(std::format("stopped by '{}', nearest to the weapon", by->name));
				const auto& m = *by->rest;
				const auto& q = m.tris[f0.tri];
				const V3    p = m.pos[q[0]] * f0.w[0] + m.pos[q[1]] * f0.w[1] + m.pos[q[2]] * f0.w[2];
				const auto  f = g_me->bare ? Skin::Closest(*g_me->bare, p, Skin::Unit(Skin::TriNormal(m, q)), 9.0f) : Skin::Found{};
				if (f.tri < 0)
					return say(std::format("stopped by '{}', nearest to the weapon{}", by->name, g_me->bare ? "" : " (the body under it was not seen bare yet)"));
				on = under(f);
				told = false;
				how = "through the armour nearest to the weapon";
			} else if (which >= 0 && skin.dist <= reach) {
				if (const auto f = Skin::Closest(*skins[which].now, skins[which].now->pos[skin.v], {}, 0.5f); f.tri >= 0) {
					at = f;
					on = which;
					told = true;
					how = "the skin nearest to the weapon";
				}
			}
		}
		if (on < 0) {
			// not told: anywhere bare on the side the attacker is, by the surface
			const float  h = player->GetAngleZ();
			const auto&  t = a_s.toward;
			const V3     side = Skin::Unit({ t.x * std::cos(h) - t.y * std::sin(h), t.x * std::sin(h) + t.y * std::cos(h), t.z });  // in the player's own axes, as the rest pose
			const bool drawn = !part && !a_s.test && !arrow && !g_beast;
			if (drawn) {  // told nothing sure: where most blows land
				part = Rules::Likely(Roll(), side.y < 0.0f);
				if (part == Rules::kHead && !bareHead())
					part = side.y < 0.0f ? Rules::kBack : Rules::kTorso;
			}
			const auto   inPart = [&](const V3& a_c, const V3& a_n, bool a_head) { return !part || Rules::PartAt(a_c, Skin::Unit(a_n), a_head) == part; };
			float        all = 0;
			std::vector<float> share;
			const auto   measure = [&] {
				all = 0;
				share.clear();
				for (auto& p : skins) {
					float a = 0;
					if (!p.head || a_s.head || a_s.test || !Helmet(player))
						for (auto& q : p.rest->tris)
							if (const V3 n = Skin::TriNormal(*p.rest, q); !part || inPart((p.rest->pos[q[0]] + p.rest->pos[q[1]] + p.rest->pos[q[2]]) * (1.0f / 3.0f), n, p.head))
								a += Skin::Len(n);
					share.push_back(a);
					all += a;
				}
			};
			const auto   lost = [&] { return all <= 0 && (a_s.extra || a_s.test || !g_me->bare || covers.empty()); };
			measure();
			// the part drawn is covered and nothing would be left: drawn again among the bare ones (0.9.0: 21 blows on people were lost so)
			if (drawn && lost()) {
				const int was = part;
				for (int i = 0; i < 8 && all <= 0; ++i) {
					part = Rules::Likely(Roll(), side.y < 0.0f);
					if (part == was || (part == Rules::kHead && !bareHead()))
						continue;
					measure();
				}
				if (all <= 0) {
					part = Rules::kAnywhere;
					measure();
				}
				if (all > 0 && set.debugLog)
					logger::info("  {} covered: drawn again, {}", Rules::kPartNames[was].en, Rules::kPartNames[part].en);
			}
			const V3     facing_ = part == Rules::kBack ? V3{ 0, -1, 0 } : side;
			if (lost())
				return say(part ? std::format("no bare skin there ({})", Rules::kPartNames[part].en) : "a helmet covers the only skin shown");
			// hands and feet are small and struck often: twice their share
			const std::size_t largest = share.empty() ? 0 : std::ranges::max_element(share) - share.begin();
			for (std::size_t i = 0; i < share.size(); ++i)
				if (i != largest && !skins[i].head) {
					all += share[i];
					share[i] *= 2.0f;
				}
			const auto pick = [&] {
				float r = Roll() * all;
				for (std::size_t i = 0; i < skins.size(); ++i)
					if (share[i] > 0 && (r -= share[i]) <= 0)
						return i;
				return largest;
			};
			// several places at random, on every skin shown (head, body, hands, feet): the one nearest to the height struck (the first
			// person's body does not follow) that no armour covers
			const float scale = (std::max)(0.1f, player->GetScale()), height = (a_s.at.z - player->GetPosition().z) / scale;
			const bool  high = a_s.placed && !part && !a_s.test && height > -10.0f && height < 140.0f;
			std::vector<std::pair<std::size_t, Skin::Found>> tries;
			std::vector<std::optional<Skin::Scatterer>>      drawer(skins.size());
			for (int i = 0; all > 0 && i < (a_s.test ? 1 : high ? 24 : 8); ++i)
				if (const auto k = pick(); true) {
					if (!drawer[k])
						drawer[k].emplace(*skins[k].rest, facing_, [&](const V3& c, const V3& n) { return inPart(c, n, skins[k].head); });
					if (const auto f = drawer[k]->Draw(Roll(), Roll()); f.tri >= 0)
						tries.emplace_back(k, f);
				}
			if (tries.empty() && (covers.empty() || !g_me->bare || a_s.extra))
				return say("no skin on that side");
			if (high)
				std::ranges::sort(tries, {}, [&](const auto& t) { return std::fabs(t.second.at.z - height); });
			if (tries.size() > 8)
				tries.resize(8);
			at = {};
			for (auto& [k, f] : tries) {
				if (high && !covers.empty() && std::fabs(f.at.z - height) > 22.0f)
					break;  // only the head or the hands are bare, and the blow was not there
				const auto& m = *skins[k].now;
				bool        bare = covers.empty() || m.pos.empty();
				if (!bare) {
					const auto& q = m.tris[f.tri];
					const V3    n = Skin::Unit(Skin::TriNormal(m, q)), p = m.pos[q[0]] * f.w[0] + m.pos[q[1]] * f.w[1] + m.pos[q[2]] * f.w[2];
					bare = stop(p + n * 8.0f, n * -1.0f).f.dist > 7.9f;
				}
				if (bare) {
					at = f;
					on = static_cast<int>(k);
					break;
				}
			}
			how = high ? "at the height struck" : part ? "where such a blow lands" : "somewhere on the side struck";
			told = false;
			if (at.tri < 0) {
				graze();
				if (a_s.extra || !g_me->bare || !Rules::Bruises(a_s.blow.weapon, wound.score))
					return say(g_me->bare ? "the armour covers that side" : "the armour covers that side (the body under it was not seen bare yet)");
				Skin::Found best;
				const Skin::Scatterer under_(*g_me->bare, facing_, [&](const V3& c, const V3& n) { return part == Rules::kHead || inPart(c, n, false); });
				for (int i = 0; i < 12; ++i)
					if (const auto f = under_.Draw(Roll(), Roll()); f.tri >= 0 && (best.tri < 0 || (high && std::fabs(f.at.z - height) < std::fabs(best.at.z - height))))
						best = f;
				if (best.tri < 0)
					return say("no skin on that side");
				on = under(best);
				how = "through the armour";
			}
		}
		auto& body = skins[on];
		// in the rest pose: the same triangle
		if (told) {
			const auto& q = body.rest->tris[at.tri];
			at.at = body.rest->pos[q[0]] * at.w[0] + body.rest->pos[q[1]] * at.w[1] + body.rest->pos[q[2]] * at.w[2];
		}
		V3          way{};
		const char* axis = "that weapon's habit";
		bool        stab = false;
		if (!body.now->pos.empty() && !a_s.test) {
			const V3   n = Skin::Unit(Skin::TriNormal(*body.now, body.now->tris[at.tri]));
			const auto a = Rules::AxisOf(a_s.blow.weapon, n, Of(a_s.swing), Of(a_s.blade));
			stab = a.stab;
			if (Skin::Len(a.way) > 0.5f) {
				way = Skin::Carry(*body.now, *body.rest, at.tri, a.way);
				axis = a.from;
			}
		}
		const V3 facing = Skin::Unit(Skin::TriNormal(*body.rest, body.rest->tris[at.tri]));
		if (Skin::Len(way) < 0.5f) {  // not known: as that weapon strikes most often
			const V3    n = facing;
			const V3    across = Skin::Unit(Skin::Cross(std::fabs(n.z) < 0.9f ? V3{ 0, 0, 1 } : V3{ 1, 0, 0 }, n)), up = Skin::Cross(n, across);
			const float a = a_s.angle < 999.0f ? a_s.angle * 0.0174533f : Rules::Slant(a_s.blow.weapon, a_s.blow.power, a_s.left, Roll(), Roll());
			way = across * std::cos(a) + up * std::sin(a);
		}

		Skin::Mark k;
		if (bruise) {  // the skin holds, the blood spreads under it
			wound.size = { 0.6f, 0.002f, std::clamp(3.0f + 6.0f * wound.score, 3.5f, 8.0f), Rules::kCrush };
			wound.level = Rules::kLight;
		} else if (stab)
			Rules::Stab(wound.size);
		else if (!body.head && a_s.gore < 0 && (set.gaping || a_s.test) && Rules::Gapes(a_s.blow.weapon, wound.score))
			Rules::Gape(wound.size, wound.score);
		// the face has wounds of its own: most blows on the head that were not told to the finger go to one of them
		std::string onFace;
		if (body.head && !bruise && a_s.gore < 0 && (a_s.face >= 0 || (set.goreFace && Roll() < 0.7f))) {
			std::vector<std::pair<int, Rules::FaceSpot>> fit;
			for (int i = 0; i < Rules::kFaceWounds; ++i) {
				if (a_s.face >= 0 ? i != a_s.face : !(Rules::kFace[i].by >> a_s.blow.weapon & 1u))
					continue;
				for (int side : { -1, 1 }) {
					const auto spot = Rules::FaceSpotOf(*body.rest, i, side);
					if (spot.at.tri < 0 || (told && Skin::Len(spot.at.at - at.at) > 2.5f))  // told: only if it is right there
						continue;
					if (std::ranges::none_of(g_me->marks, [&](const Skin::Mark& m) { return m.head && m.chop == Rules::kFace[i].size.shape && m.age < 2.0f && Skin::Len(m.at - spot.at.at) < 0.9f; }))
						fit.emplace_back(i, spot);
				}
			}
			if (!fit.empty()) {
				const auto& [i, spot] = fit[(std::min)(fit.size() - 1, static_cast<std::size_t>(Roll() * static_cast<float>(fit.size())))];
				const float s = 0.85f + 0.25f * std::clamp(wound.score, 0.0f, 1.0f);
				at = spot.at;
				const float turn = (Roll() - 0.5f) * 0.35f;  // never twice the same
				const V3    n = Skin::Unit(Skin::TriNormal(*body.rest, body.rest->tris[at.tri]));
				way = spot.way * std::cos(turn) + Skin::Cross(n, spot.way) * std::sin(turn);
				wound.size = Rules::kFace[i].size;
				wound.size.half *= s;
				if (wound.size.shape != Rules::kCrush && wound.level == Rules::kLight && wound.score >= 0.20f)
					wound.level = Rules::kSerious;
				onFace = Rules::kFace[i].name.en;
				axis = "its place on the face";
			} else if (a_s.face >= 0)
				return say("that wound of the face is there already, or the head is not known");
		}
		// the worst blows tear, or open to the bone; on the head they split a lip, a brow, an ear
		if (body.head)
			Rules::OnHead(wound.size);
		const bool may = onFace.empty() && !bruise && !stab && !a_s.extra && (a_s.gore >= 0 || (set.gore > 0 && (!body.head || set.goreFace)));
		if (may) {
			auto what = a_s.gore == 0 ? Rules::Gore::kTear : a_s.gore == 1 ? Rules::Gore::kDeep : a_s.gore == 4 ? Rules::Gore::kGouge : a_s.gore == 5 ? Rules::Gore::kFlap :
			            a_s.gore == 6 ? Rules::Gore::kMuscle : a_s.gore == 7 ? Rules::Gore::kFlayed : a_s.gore == 8 ? Rules::Gore::kFaceTorn : a_s.gore > 1 || a_s.test ? Rules::Gore::kNo :
			                            Rules::Variant(Rules::GoreOf(a_s.blow.weapon, wound.score, set.gore, Roll()), a_s.blow.weapon, Roll());
			// 0.9.14: extreme gore: on a head, a tear may take the face open to the teeth; skin torn off wide is no head's
			if (body.head && (what == Rules::Gore::kFlayed || (a_s.gore < 0 && set.gore >= 3 && what != Rules::Gore::kNo && wound.score >= 0.60f && Roll() < 0.45f)))
				what = Rules::Gore::kFaceTorn;
			if (!body.head && what == Rules::Gore::kFaceTorn)
				what = Rules::Gore::kFlayed;
			if (what == Rules::Gore::kDeep && !Rules::BoneNear(at.at, body.head))
				what = Rules::Gore::kMuscle;  // flesh only under there: the muscle bare (0.9.6: a plain tear)
			if (what != Rules::Gore::kNo) {
				wound.size = Rules::GoreSize(what, a_s.blow.weapon, wound.score, body.head);
				wound.level = Rules::kLasting;
				// 0.9.9: half the time, one of Plaies120's gore instead (not the menu's own)
				if (a_s.gore < 0 && a_s.more == 0 && what != Rules::Gore::kFlayed && what != Rules::Gore::kFaceTorn)
					if (const auto form = Forms::PickGore(a_s.blow.weapon, a_s.hint, body.head, Roll(), Roll())) {
						const float sq = Forms::SquareFor(form, wound.size) * (body.head ? 0.45f : 1.0f);
						wound.size = { sq, sq, 3.0f, form };
					}
			} else if (body.head && (a_s.gore >= 2 || (!a_s.test && wound.score >= 0.50f))) {
				const bool edged = wound.size.shape == Rules::kCut || wound.size.shape == Rules::kChop || wound.size.shape == Rules::kRakes || wound.size.shape == Rules::kHole;
				const int  side = at.at.x < 0 ? -1 : 1;
				const auto ear = Skin::Ear(*body.rest, side);
				const bool taken = std::ranges::any_of(g_me->marks, [&](const Skin::Mark& m) { return m.chop == Rules::kEar && (m.at.x < 0) == (side < 0); });
				const bool close = ear.tri >= 0 && Skin::Len(ear.at - at.at) < 2.6f;
				if (ear.tri >= 0 && !taken && edged && (a_s.gore == 3 || (a_s.gore < 0 && close))) {
					at = ear;
					way = { 0, 0, 1 };  // along the rim: the gap opens up and down
					wound.size = { 0.95f, 0.17f, 1.5f, Rules::kEar };
					wound.level = Rules::kLasting;
				} else if (a_s.gore == 3)
					return say(taken ? "that ear is split already" : "no ear found");
				else if (wound.size.shape == Rules::kCut || a_s.gore == 2)
					wound.size = { (std::min)((std::max)(wound.size.half, 1.6f), 2.6f), 0.20f, 2.2f, Rules::kSplit };
			}
		}
		// 0.9.8: the catalogue's wounds (CATALOGUE_PLAIES.md), in the place of a plain one now and then; or the menu's
		std::string moreName;
		{
			const auto sh = wound.size.shape;
			const bool plain = sh == Rules::kCut || sh == Rules::kChop || sh == Rules::kHole || sh == Rules::kRakes || sh == Rules::kFangs;
			std::uint32_t kind = a_s.more;
			if (!kind && plain && onFace.empty() && !bruise && !body.head && !a_s.test)
				kind = Rules::MoreOf(a_s.blow.weapon, a_s.hint, sh, wound.score, stab, Roll());
			if (Rules::IsMore(kind)) {
				wound.size = Rules::MoreSize(kind, wound.size);
				if (kind == Rules::kGraze || kind == Rules::kSlash || kind == Rules::kWelt)
					wound.level = Rules::kLight;
				moreName = Rules::kMoreNames[kind - Rules::kMoreFirst].en;
			} else if (Forms::Is(kind) || (!kind && (plain || sh == Rules::kCrush) && onFace.empty() && !body.head && !a_s.test)) {
				// 0.9.9: or one of Plaies120's whose causes are this blow's (Forms::kCause); or the menu's
				const auto form = Forms::Is(kind) ? kind : Forms::PickBlow(a_s.blow.weapon, a_s.hint, sh, bruise, stab, wound.score, Roll(), Roll());
				if (form) {
					const float sq = Forms::SquareFor(form, wound.size) * (body.head ? 0.45f : 1.0f);
					wound.size = { sq, sq, 3.0f, form };
					if (Forms::IsBruise(form))
						wound.level = (std::min)(wound.level, static_cast<std::uint32_t>(Rules::kSerious));
					if (Forms::Gore(form))
						wound.level = Rules::kLasting;
					moreName = Forms::Name(form);
				}
			}
		}
		if (a_s.extra)
			wound.size.half = (std::min)(wound.size.half, 6.5f);
		if (wound.size.shape == Rules::kCrush && !body.head) {
			wound.size.deep = (std::min)(wound.size.deep, Rules::BruiseMost(Rules::PartAt(at.at, facing, body.head)));
			// a bruise on a bruise: the same one, worse
			if (bruise)
				for (auto& m : g_me->marks)
					if (Rules::IsBruise(m) && !m.head && m.age < 1.0f && Skin::Len(m.at - at.at) < 5.0f) {
						m.deep = (std::min)(m.deep + 0.4f, Rules::BruiseMost(Rules::PartAt(m.at, m.face, false)));
						m.born = Today();
						last = now;
						say(std::format("bruise {} gets worse", m.id));
						return Rebuild();
					}
		}
		// 0.9.5: a cut across a scab, or a scar still pink, along the same line opens it again: one wound, worse, rather than a second
		// beside it (and the room is kept)
		// 0.9.41: and any blow that lands on a scab tears it open (a mace, claws, a point, a blade across it); a sewn one: its stitches burst
		const bool edged = wound.size.shape == Rules::kCut || wound.size.shape == Rules::kChop || wound.size.shape == Rules::kSplit;
		if (onFace.empty() && !a_s.test && !a_s.extra)
			for (auto& m : g_me->marks) {
				if ((m.head != 0) != body.head || m.kind != body.rest->Kind() || m.fate == Rules::kKeep)
					continue;
				const V3    d = at.at - m.at;
				const float t = std::clamp(Skin::Dot(d, m.way), -m.half, m.half);
				const bool  line = edged && !bruise && !stab && (m.chop == Rules::kCut || m.chop == Rules::kChop || m.chop == Rules::kSplit || m.chop == Rules::kStitched) && m.age >= 0.8f &&
				                  m.age <= 2.3f && std::fabs(Skin::Dot(Skin::Unit(way), m.way)) >= 0.7f && Skin::Len(d - m.way * t) <= 1.5f;
				if (!line && !Rules::OnScab(m, at.at))
					continue;
				if (m.chop == Rules::kStitched)
					m.chop = Rules::kCut;  // its stitches burst
				m.wrapped = Skin::kNotTold;
				m.soiled = 0.0f;
				m.cause &= ~static_cast<std::uint32_t>(Skin::Mark::kWashed);  // it bleeds again
				m.level = (std::max)(m.level, wound.level);
				m.half = (std::max)(m.half, (std::min)(wound.size.half, m.half * 1.4f));
				m.wide = (std::max)(m.wide, wound.size.wide);
				m.age = 0.0f;
				m.born = Today();
				m.rate = 1.0f;  // the bandage is off
				m.eased = 0;
				m.care = 0.0f;
				m.strength = 1.0f;
				last = now;
				say(std::format("scar {} opened again ({})", m.id, Rules::kPartNames[Rules::PartAt(m.at, m.face, body.head)].en));
				if (!IsOther())
					Remarks::Wounded(m, a_s.by);  // 0.9.42
				else if (IsOther() && !a_s.test && (a_s.by == 0x14 || Group() == 1))
					Remarks::Struck(m, g_me->id, OpenWounds(), a_s.by);  // 0.9.44
				return Rebuild();
			}
		const bool big = wound.size.half > 11.0f;
		k.head = body.head ? 1 : 0;
		k.half = wound.size.half;
		if (big && !a_s.test && std::chrono::duration<float>(now - lastBig).count() < 180.0f)
			k.half = 8.0f;  // one across the whole body in a fight is enough
		k.wide = wound.size.wide;
		k.deep = wound.size.deep;
		k.chop = wound.size.shape;
		k.level = wound.level;
		k.weapon = a_s.blow.weapon;
		k.born = Today();
		Story(k, a_s.by, a_s.with, French() ? Rules::kNames[a_s.blow.weapon].fr : Rules::kNames[a_s.blow.weapon].en);
		k.id = g_next;
		k.seed = std::fmod(static_cast<float>(k.id) * 1.37f, 97.0f);
		if (g_beast) {  // 0.9.12: as large as the beast
			const float f = BeastScale();
			k.half *= f;
			k.wide *= f;
			k.deep *= f;
		}
		if (!Skin::Tie(*body.rest, at, way, k))
			return say("the skin is too small there");
		if (auto* no = a_s.test ? nullptr : Allowed(k))
			return say(no);
		if (!Room(k))
			return say("no room: the scars there are matter more");
		++g_next;
		last = now;
		if (big)
			lastBig = now;
		g_me->marks.push_back(k);
		if (!IsOther() && !a_s.test && !bruise)
			Dirt::Bled(static_cast<int>(k.level));
		if (!IsOther() && !a_s.test)
			Remarks::Wounded(k, a_s.by);  // 0.9.42
		else if (IsOther() && !a_s.test && (a_s.by == 0x14 || Group() == 1))
			Remarks::Struck(k, g_me->id, OpenWounds(), a_s.by);  // 0.9.44
		constexpr const char* levels[]{ "light", "serious", "lasting" };
		say(std::format("{}scar {} ({}), {}, {}, on '{}' at ({:.1f}, {:.1f}, {:.1f}), {:.1f} units long, {}{:.0f} degrees from the level by {}, found in {:.1f} ms (reading {:.1f})", a_s.extra ? "second wound, " : "", k.id, levels[k.level], Rules::kPartNames[Rules::PartAt(k.at, facing, body.head)].en, how, body.name, k.at.x, k.at.y, k.at.z, 2 * k.half,
			stab ? "a stab, " : bruise ? "a bruise, " : !onFace.empty() ? onFace + ", " : !moreName.empty() ? moreName + ", " : "", AngleOf(k.way, k.face), axis,
			std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(), readMs));
		Soon(a_s.test);
		// a fight marks more than the place struck
		if (!a_s.test && !a_s.extra && !bruise && Roll() < set.spread * (std::min)(1.0f, set.often))
			if (const int there = Rules::Elsewhere(a_s.blow.weapon, Roll()); there && (there != Rules::kHead || set.face)) {
				Strike more = a_s;
				more.extra = true;
				more.part = there;
				more.blow.hurt *= 0.6f;
				more.blow.power = more.blow.crit = false;
				if (there == Rules::kBack)
					more.swing = more.blade = {};  // the way it moves in front says nothing there
				Again(more);
			}
	}

	namespace
	{
		// what the skins shown now leave bare, in the parts of Zones.hlsli: 1 trunk, 2 arms, 4 hands, 8 legs, 16 feet
		std::uint32_t Covered(const std::vector<const Skin::Mesh*>& a_bare)
		{
			constexpr float full[5]{ 2900, 1470, 600, 3250, 700 };  // the surfaces of a bare body (Procedural Armor Destruction's Spots.h)
			float           seen[5]{};
			for (auto* m : a_bare)
				for (auto& t : m->tris) {
					const V3    c = (m->pos[t[0]] + m->pos[t[1]] + m->pos[t[2]]) * (1.0f / 3.0f);
					const float x = std::fabs(c.x);
					const int   part = c.z > 57.0f && x > 15.5f + (std::max)(0.0f, 92.0f - c.z) * 0.10f ? (x > 27.6f && c.z < 78.0f ? 2 : 1) : c.z < 12.0f ? 4 : c.z < 68.0f ? 3 : 0;
					seen[part] += 0.5f * Skin::Len(Skin::TriNormal(*m, t));
				}
			std::uint32_t mask = 0;
			for (int i = 0; i < 5; ++i)
				if (seen[i] < 0.35f * full[i])
					mask |= 1u << i;
			return mask;
		}
	}

	bool Known(RE::FormID a_who) { return g_others.contains(a_who) || g_others.size() < kMostOthers; }

	// 0.9.41: some bandits, guards, soldiers, Forsworn bear old scars already: two or three, healed, kept for life, laid by test blows where their
	// skin shows (the face, the arms, the chest). The same ones by their id; never a unique, essential or protected person, nor a follower. Their
	// marks are not saved: made again, alike, when they come back
	void Veterans()
	{
		static std::unordered_set<RE::FormID> done;
		static int                            every = 0;
		const auto&                           set = Settings::Get();
		auto*                                 player = RE::PlayerCharacter::GetSingleton();
		auto*                                 lists = RE::ProcessLists::GetSingleton();
		if (++every % 5 || !set.veterans || !set.For(2).on || !player || !lists || player->IsInCombat())
			return;
		if (done.size() > 4096)
			done.clear();
		const auto in = [](RE::Actor* a, std::initializer_list<RE::FormID> a_factions) {
			for (auto id : a_factions)
				if (auto* f = RE::TESForm::LookupByID<RE::TESFaction>(id); f && a->IsInFaction(f))
					return true;
			return false;
		};
		int made = 0;
		for (auto& h : lists->highActorHandles) {
			auto a = h.get();
			if (!a || made >= 1)
				break;
			const auto id = a->GetFormID();
			if (done.contains(id) || !a->Is3DLoaded() || a->IsDead() || a->GetPosition().GetDistance(player->GetPosition()) > 2500.0f)
				continue;
			done.insert(id);
			auto* base = a->GetActorBase();
			if (!base || base->IsUnique() || a->IsEssential() || a->IsProtected() || a->IsPlayerTeammate() || a->IsChild() || IsBeast(a.get()) || !HasPersonsBody(a->GetRace()))
				continue;
			if (!(a->IsGuard() || in(a.get(), { 0x01BCC0, 0x043599, 0x02BF9A, 0x02BF9B, 0x086EEE })))  // Bandit, Forsworn, CWImperial, CWSons, IsGuard
				continue;
			std::uint32_t r = (base->GetFormID() ^ (id & 0xFFF)) * 2654435761u;   // the same base the same: a guard of a hold looks as another, not twice
			r ^= r >> 15;
			if (static_cast<float>(r % 1000u) >= set.veteranShare * 1000.0f || (g_others.contains(id) && !g_others[id].marks.empty()) || !Known(id))
				continue;
			const auto  before = g_next;
			const int   n = 2 + static_cast<int>((r >> 10) % 2);
			const float h_ = a->GetAngleZ();
			for (int i = 0; i < n; ++i) {
				Strike s;
				s.who = id;
				s.test = true;
				constexpr int weapons[]{ Rules::kSword, Rules::kAxe, Rules::kDagger, Rules::kGreatsword, Rules::kSword, Rules::kBattleaxe };
				s.blow.weapon = weapons[(r >> (12 + 3 * i)) % 6];
				constexpr int parts[]{ Rules::kHead, Rules::kArms, Rules::kHead, Rules::kTorso, Rules::kArms };
				s.part = parts[(r >> (4 + 2 * i) ^ i) % 5];
				s.blow.hurt = 0.3f;
				s.toward = RE::NiPoint3(std::sin(h_), std::cos(h_), 0.0f);
				s.in = s.toward * -1.0f;
				Take(s);
			}
			const Scope scope(id);
			int         k = 0;
			for (auto& m : g_me->marks)
				if (m.id >= before) {
					m.level = Rules::kLasting;
					m.fate = Rules::kKeep;
					m.age = 2.7f + 0.1f * static_cast<float>(k++ % 3);
					m.strength = 0.8f;
					Rules::SetBorn(m, Today(), SpeedOf(m), set.realTime);
					Skin::Name(m.with, French() ? "une vieille blessure" : "an old wound");
					Skin::Name(m.by, "");
				}
			if (k) {
				++made;
				Rebuild();
				logger::info("veteran: {} ({:08X}) bears {} old scar(s)", a->GetDisplayFullName(), id, k);
			}
		}
	}

	std::uint32_t Newest() { return g_next - 1; }

	bool Reached(RE::FormID a_who, std::uint32_t a_id)
	{
		const Scope scope(a_who);
		const auto  m = std::ranges::find(g_me->marks, a_id, &Skin::Mark::id);
		return m != g_me->marks.end() && !Rules::IsBruise(*m);
	}

	void Cast(const Spell& a_s)
	{
		const Timer timer;
		const Scope    scope(a_s.who);
		const Settings theirs = ForThem();
		const auto&    set = theirs;
		auto*       player = Self();
		auto*       race = player ? player->GetRace() : nullptr;
		if (!race || a_s.cast.family < 0 || a_s.cast.family >= Magic::kFamilies)
			return;
		if (!a_s.who && !HasPersonsBody(race))
			return BeastForm(race);
		const auto& info = Magic::kInfo[a_s.cast.family];
		const auto  now = std::chrono::steady_clock::now();
		if (!a_s.test && !FamilyOn(a_s.cast.family)) {
			if (set.debugLog)
				logger::info("spell: {}: that kind of wound is off in the settings", info.en);
			return;
		}
		auto &last = g_me->spell;
		auto &sum = g_me->gathered;
		auto& mine = last[a_s.cast.family];
		auto& gathered = sum[a_s.cast.family];
		// a stream comes many times a second, small each time: it is one spell, that goes on
		const float since = std::chrono::duration<float>(now - mine).count();
		if (!a_s.test && !a_s.onto && since < 0.25f)
			return;
		gathered = since < 2.0f ? (std::min)(1.0f, gathered + a_s.cast.hurt * 0.5f) : a_s.cast.hurt;
		mine = now;
		auto cast = a_s.cast;
		cast.hurt = (std::max)(cast.hurt, gathered);
		const auto w = Magic::Decide(cast, a_s.test || a_s.onto ? 0.0f : Roll(), a_s.test ? 1.0f : set.often, set.zones);
		const auto blow = NewBlow(a_s.by, a_s.with, French() ? info.fr : info.en, cast.hurt, true);
		const auto say = [&](const std::string& a_why) {
			if (set.debugLog)
				logger::info("spell: {}, {:.1f}% of the health, area {:.0f}{}{} (score {:.2f}): {}", info.en, cast.hurt * 100.0f, cast.area, cast.breath ? ", breath" : "", cast.dragon ? ", dragon" : "", w.score, a_why);
			SayBlow(blow, a_why);
		};
		if (!a_s.who && !a_s.test && !a_s.onto && set.onlyStrong && !StrongEnough(a_s.by))
			return say("only bosses and much stronger enemies wound you, in the settings");
		const float today = Today();
		// the same family again while the last is fresh: it gets worse, there is no second one
		// (a stream, a cloak, or a large one; a new bolt makes its own mark, up to six of a kind)
		const auto same = [&](const Skin::Mark& m) { return m.family == a_s.cast.family && Magic::IsZone(m.chop) && m.age < 0.35f; };
		bool       spreads = false;
		const bool goesOn = (since < 2.5f && !a_s.onto) || std::ranges::count_if(g_me->marks, same) >= 6;
		for (auto& m : std::views::reverse(g_me->marks))
			if (!a_s.test && same(m) && (goesOn || (!a_s.onto && m.half > 15.0f && w.radius > 15.0f))) {
				const float was = m.wide;
				m.wide = (std::min)(1.2f, (std::max)(m.wide, w.peak) + 0.03f);
				m.level = (std::max)(m.level, w.level);
				m.half = (std::max)(m.half, (std::min)(w.radius, m.half * 1.5f));
				// a stream that goes on spreads: another burn elsewhere, now and then
				if (!a_s.onto && since < 2.5f && m.wide >= 0.95f && m.half < 15.0f && std::ranges::count_if(g_me->marks, same) < 7 && Roll() < 0.35f * set.spread) {
					spreads = true;
					break;
				}
				if (m.wide > was + 0.005f)
					say(std::format("scar {} gets worse ({:.2f})", m.id, m.wide));
				return Rebuild();
			}
		if (!w.make && !spreads)
			return say("no scar, by luck");
		auto& lastScar = g_me->lastScar;
		if (!a_s.test && !a_s.onto && std::chrono::duration<float>(now - lastScar).count() < (std::min)(set.gap, 4.0f))
			return say("too soon after the last one");

		struct Bare
		{
			std::string name;
			std::shared_ptr<const Skin::Mesh> rest;
			bool        head = false;
		};
		std::vector<Bare> skins;
		const V3 front = [&] {
			const float h = player->GetAngleZ();
			const auto& t = a_s.toward;
			return Skin::Unit({ t.x * std::cos(h) - t.y * std::sin(h), t.x * std::sin(h) + t.y * std::cos(h), t.z });
		}();
		Skin::Found  at;
		int          on = -1;
		const bool   helmet = Helmet(player);
		// 0.9.4: onto a cut (an enchanted blade's, a beast's): the element follows it, a narrow band along its length, and leaves it seen
		std::optional<Skin::Mark> cut;
		if (a_s.onto)
			if (const auto m = std::ranges::find(g_me->marks, a_s.onto, &Skin::Mark::id); m != g_me->marks.end() && !Magic::IsZone(m->chop) && m->chop != Rules::kCrush)
				cut = *m;
		for (auto& shown : Skins()) {
			if (shown.part != Part::kSkin || shown.first || (shown.head && (!set.face || helmet)))
				continue;
			Bare b;
			b.name = shown.geom->name.c_str();
			b.head = shown.head;
			if (ReadKeptOr(shown.geom.get(), b.rest))
				continue;
			// told by Core Impact Framework: the nearest skin, as the body stands now
			if (a_s.onto) {
				if (const auto m = std::ranges::find(g_me->marks, a_s.onto, &Skin::Mark::id); m != g_me->marks.end() && (m->head != 0) == b.head && m->kind == b.rest->Kind())
					if (auto f = Skin::Closest(*b.rest, m->at, m->face, 2.0f); f.tri >= 0) {
						at = f;
						on = static_cast<int>(skins.size());
					}
			} else if (a_s.placed && !a_s.head && !spreads) {
				Skin::Mesh posed = *b.rest;
				if (Pose(shown.geom.get(), posed))
					if (auto f = Skin::Closest(posed, Of(a_s.at), {}, (std::min)(at.dist, 35.0f)); f.tri >= 0) {
						at = f;
						const auto& q = b.rest->tris[f.tri];
						at.at = b.rest->pos[q[0]] * f.w[0] + b.rest->pos[q[1]] * f.w[1] + b.rest->pos[q[2]] * f.w[2];
						on = static_cast<int>(skins.size());
					}
			}
			skins.push_back(std::move(b));
		}
		const auto pick = [&](bool a_head) {  // by the surface, on the side it came from
			std::vector<float> share;
			float              all = 0;
			for (auto& b : skins) {
				float a = 0;
				if (b.head == a_head)
					for (auto& q : b.rest->tris)
						a += Skin::Len(Skin::TriNormal(*b.rest, q));
				share.push_back(a);
				all += a;
			}
			float r = Roll() * all;
			for (std::size_t i = 0; i < skins.size(); ++i)
				if (share[i] > 0 && (r -= share[i]) <= 0.001f)
					return static_cast<int>(i);
			return -1;
		};
		if (on < 0 && a_s.onto)
			return;  // through an armour: the element did not reach the skin
		if (on < 0) {
			on = pick(!g_beast && (a_s.head || Roll() < 0.18f));  // the head has its share (a beast has none apart)
			if (on < 0 && (!a_s.head || g_beast))
				on = pick(false);
			if (on < 0)
				return say(a_s.head ? "no bare head" : "no bare skin: the armour took it");
			at = Skin::Scatter(*skins[on].rest, front, Roll(), Roll());
			if (w.radius < 15.0f && !a_s.head && !a_s.test)  // arms, hands, legs and feet have their share, as for a blow
				if (const int part = Rules::Likely(Roll(), front.y < 0.0f); part != Rules::kHead || !helmet)
					for (std::size_t i = 0; i < skins.size(); ++i)
						if (skins[i].head == (part == Rules::kHead))
							if (const auto f = Skin::ScatterIn(*skins[i].rest, part == Rules::kBack ? V3{ 0, -1, 0 } : front, Roll(), Roll(),
									[&](const V3& c, const V3& n) { return Rules::PartAt(c, Skin::Unit(n), skins[i].head) == part; });
								f.tri >= 0) {
								at = f;
								on = static_cast<int>(i);
								break;
							}
			if (w.radius > 15.0f && !a_s.head)  // a large one comes on the chest, or the back
				for (std::size_t i = 0; i < skins.size(); ++i)
					if (!skins[i].head)
						if (const auto f = Skin::Ray(*skins[i].rest, V3{ 0, 0, 92 } + front * 40.0f, front * -1.0f); f.tri >= 0) {
							at = f;
							on = static_cast<int>(i);
							break;
						}
			if (at.tri < 0)
				return say("no skin on that side");
		}
		std::vector<const Skin::Mesh*> bare;
		for (auto& b : skins)
			if (!b.head)
				bare.push_back(b.rest.get());
		const std::uint32_t covered = Covered(bare);

		const auto make = [&](int a_on, const Skin::Found& a_at) {
			Skin::Mark  k;
			const auto& body = skins[a_on];
			k.head = body.head ? 1 : 0;
			k.level = w.level;
			k.family = a_s.cast.family;
			k.born = today;
			Story(k, a_s.by, a_s.with, a_s.cast.family >= 0 && a_s.cast.family < Magic::kFamilies ? (French() ? Magic::kInfo[a_s.cast.family].fr : Magic::kInfo[a_s.cast.family].en) : nullptr);
			k.id = g_next;
			k.seed = std::fmod(static_cast<float>(k.id) * 1.37f, 13.0f);
			k.from = front;
			V3 way{ 0, 0, -1 };  // acid runs down
			if (a_s.cast.family != Magic::kAcid) {
				const float a = Roll() * 6.2831853f;
				const V3    n = Skin::Unit(Skin::TriNormal(*body.rest, body.rest->tris[a_at.tri]));
				const V3    x = Skin::Unit(Skin::Cross(std::fabs(n.z) < 0.9f ? V3{ 0, 0, 1 } : V3{ 1, 0, 0 }, n));
				way = x * std::cos(a) + Skin::Cross(n, x) * std::sin(a);
			}
			k.chop = w.shape;
			if (Magic::IsZone(w.shape) && cut) {
				way = cut->way;
				k.half = (std::max)(cut->half + (body.head ? 0.8f : 1.4f), 2.5f);
				k.wide = (std::min)(w.peak, 0.64f);  // red, blistered, frosted around it: the cut stays seen
				k.deep = static_cast<float>(Magic::kPlace + 256u);  // + 256: along its way (Zones.hlsli)
				k.level = (std::min)(k.level, cut->level);
			} else if (Magic::IsZone(w.shape)) {
				k.half = body.head ? (std::min)(w.radius, w.reach == Magic::kPlace ? 3.2f : 6.5f) : w.radius;
				k.wide = w.peak;
				const auto reach = body.head && w.reach == Magic::kEnds ? Magic::kSide : static_cast<Magic::Reach>(w.reach);
				k.deep = static_cast<float>(reach + 8u * (body.head ? 0u : covered));
				if (body.head && w.reach != Magic::kPlace)
					k.level = (std::min)(k.level, static_cast<std::uint32_t>(Rules::kSerious));  // no great burn on the face for life, unless kept
			} else {
				auto size = w.size;
				if (body.head)
					Rules::OnHead(size);
				k.half = size.half;
				k.wide = size.wide;
				k.deep = size.deep;
			}
			// 0.9.9: fire carried by a blow onto what is not a cut (an atronach's fist): a burn by contact, now and then
			if (a_s.onto && !cut && !a_s.test)
				if (const auto form = Forms::PickContact(a_s.cast.family, Roll(), Roll())) {
					k.chop = form;
					k.half = k.wide = 3.5f;
					k.deep = 3.0f;
				}
			// 0.9.8: a small one of some families, now and then, as the catalogue's (CATALOGUE_PLAIES.md)
			if (!cut && !a_s.test && !a_s.onto && Magic::IsZone(w.shape) && w.radius < 15.0f && !body.head) {
				const float   r = Roll();
				std::uint32_t kind = 0;
				switch (a_s.cast.family) {
				case Magic::kFire:     kind = r < 0.35f ? Rules::kSplashes : 0u; break;
				case Magic::kColdfire: kind = r < 0.60f ? Rules::kSoulBurn : 0u; break;
				case Magic::kFrost:    kind = r < 0.25f ? Rules::kIceSpike : 0u; break;
				case Magic::kShock:    kind = r < 0.30f ? Rules::kChain : 0u; break;
				case Magic::kAcid:     kind = r < 0.50f ? Rules::kAcidRuns : 0u; break;
				case Magic::kVenom:    kind = r < 0.40f ? Rules::kVeins : 0u; break;
				default: break;
				}
				if (!kind)
					if (const auto form = Forms::PickSpell(a_s.cast.family, w.score, set.gore, Roll(), Roll())) {
						k.chop = form;
						k.half = k.wide = std::clamp(k.half * 0.9f, 3.0f, 7.0f);
						k.deep = 3.0f;
						if (Forms::Gore(form))
							k.level = Rules::kLasting;
					}
				if (kind) {
					const auto z = Rules::MoreSize(kind, { k.half, k.wide, k.deep, k.chop });
					k.chop = kind;
					k.half = z.half;
					k.wide = z.wide;
					k.deep = z.deep;
					if (kind == Rules::kVeins)
						way = { 0, 0, 1 };  // up the limb, the trunk
				}
			}
			if (g_beast) {  // 0.9.12: as large as the beast
				const float f = BeastScale();
				k.half *= f;
				k.wide *= f;
				k.deep *= f;
			}
			if (!Skin::Tie(*body.rest, a_at, way, k))
				return say("the skin is too small there");
			if (auto* no = a_s.test ? nullptr : Allowed(k))
				return say(no);
			if (!Room(k))
				return say("no room: the scars there are matter more");
			++g_next;
			lastScar = now;
			g_me->marks.push_back(k);
			if (!IsOther() && !a_s.test)
				Remarks::Wounded(k, a_s.by);  // 0.9.42
			else if (IsOther() && !a_s.test && (a_s.by == 0x14 || Group() == 1))
				Remarks::Struck(k, g_me->id, OpenWounds(), a_s.by);  // 0.9.44
			constexpr const char* levels[]{ "light", "serious", "lasting" };
			constexpr const char* reaches[]{ "a place", "a side", "hands and feet first", "everywhere" };
			say(std::format("scar {} ({}) on '{}', {}, {:.0f} units wide, covered {:#x}", k.id, levels[k.level], body.name, Magic::IsZone(k.chop) ? reaches[w.reach & 3] : "a blow", 2 * k.half, covered));
		};
		make(on, at);
		// a small one splashes: a second, elsewhere on the bare skin (arms, head, back, hands, legs, feet)
		if (!a_s.test && !a_s.onto && w.radius < 15.0f && Roll() < set.spread) {
			const int part = Rules::Elsewhere(Rules::kSword, Roll());
			constexpr std::uint32_t bit[Rules::kParts]{ 0, 0, 2, 4, 1, 1, 8, 16 };  // as Covered
			if (!(covered & bit[part]))
				for (std::size_t i = 0; i < skins.size(); ++i)
					if (skins[i].head == (part == Rules::kHead))
						if (const auto f = Skin::ScatterIn(*skins[i].rest, part == Rules::kBack ? V3{ 0, -1, 0 } : front, Roll(), Roll(),
								[&](const V3& c, const V3& n) { return Rules::PartAt(c, Skin::Unit(n), skins[i].head) == part; });
							f.tri >= 0) {
							make(static_cast<int>(i), f);
							break;
						}
		}
		// a large one takes the bare face too
		if (!skins[on].head && Magic::IsZone(w.shape) && w.reach != Magic::kPlace)
			if (const int h = pick(true); h >= 0)
				if (const auto f = Skin::Scatter(*skins[h].rest, front, Roll(), Roll()); f.tri >= 0)
					make(h, f);
		Soon(a_s.test);
	}

	void TestSpell(int a_family, bool a_large, bool a_head)
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player)
			return;
		Spell s;
		s.test = true;
		s.head = a_head;
		s.cast.family = a_family;
		s.cast.hurt = 0.40f;
		s.cast.area = a_large ? 320.0f : 0.0f;
		const float h = player->GetAngleZ();
		s.toward = RE::NiPoint3(std::sin(h), std::cos(h), 0.0f);
		const auto n = g_next;
		Cast(s);
		if (g_next == n)
			Tell("No bare skin to strike", "Pas de peau nue à frapper");
	}

	void TestGore(int a_what, bool a_head)
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player)
			return;
		Strike s;
		s.test = true;
		s.gore = a_what;
		s.head = (a_head && a_what != 7) || a_what == 2 || a_what == 3 || a_what == 8;
		if (a_what == 7 && !a_head)
			s.part = Rules::kTorso;  // 0.9.14: the belly, its gut
		s.blow.weapon = a_what == 0 ? Rules::kClaws : a_what == 1 || a_what == 6 || a_what == 7 ? Rules::kBattleaxe : a_what == 4 ? Rules::kBite : a_what == 5 ? Rules::kGreatsword : a_what == 8 ? Rules::kWarhammer : Rules::kSword;
		s.blow.hurt = 0.35f;
		s.blow.power = true;
		const float h = player->GetAngleZ();
		s.toward = RE::NiPoint3(std::sin(h), std::cos(h), 0.0f);
		s.in = s.toward * -1.0f;
		const auto n = g_next;
		Take(s);
		if (g_next == n)
			Tell(a_what == 3 ? "No bare ear left to split" : "No bare skin to strike", a_what == 3 ? "Plus d'oreille nue à fendre" : "Pas de peau nue à frapper");
	}

	void TestMore(std::uint32_t a_kind)
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player || (!Rules::IsMore(a_kind) && !Forms::Is(a_kind)))
			return;
		Strike s;
		s.test = true;
		s.more = a_kind;
		s.blow.weapon = Rules::kSword;
		s.blow.hurt = 0.35f;
		const float h = player->GetAngleZ();
		s.toward = RE::NiPoint3(std::sin(h), std::cos(h), 0.0f);
		s.in = s.toward * -1.0f;
		const auto n = g_next;
		Take(s);
		if (a_kind == Rules::kVeins)  // 0.9.33: a poisoned wound too: its pose, its cure
			if (const auto it = std::ranges::find(g_me->marks, n, &Skin::Mark::id); it != g_me->marks.end())
				it->family = Magic::kVenom;
		if (g_next == n)
			Tell("No bare skin to strike", "Pas de peau nue à frapper");
	}

	void TestFace(int a_wound)
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player || a_wound < 0 || a_wound >= Rules::kFaceWounds)
			return;
		Strike s;
		s.test = true;
		s.part = Rules::kHead;
		s.face = a_wound;
		for (int w = 0; w < Rules::kWeapons; ++w)
			if (Rules::kFace[a_wound].by >> w & 1u) {
				s.blow.weapon = w;
				break;
			}
		s.blow.hurt = 0.30f;
		const float h = player->GetAngleZ();
		s.toward = RE::NiPoint3(std::sin(h), std::cos(h), 0.0f);
		s.in = s.toward * -1.0f;
		const auto n = g_next;
		Take(s);
		if (g_next == n)
			Tell("Not possible: already there on both sides, or the head is not shown", "Impossible : déjà là des deux côtés, ou tête non visible");
	}

	void TestBlow(int a_weapon, int a_part, float a_angle)
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player)
			return;
		Strike s;
		s.test = true;
		s.part = a_part;
		s.blow.weapon = a_weapon;
		s.blow.hurt = 0.30f;
		s.angle = a_angle;
		s.blow.power = true;
		const float h = player->GetAngleZ();
		s.toward = RE::NiPoint3(std::sin(h), std::cos(h), 0.0f);
		s.in = s.toward * -1.0f;
		const auto n = g_next;
		Take(s);
		if (g_next == n)
			Tell("No bare skin to strike", "Pas de peau nue à frapper");
	}

	void TryGear(int a_side)
	{
		Gear::Try(a_side);
		PublishStatus();
		if (auto* me = RE::PlayerCharacter::GetSingleton())
			Gear::Update(me, g_player.marks);
	}

	void TestSmall() { Make(g_small++ % Places::kSmall); }
	void TestBig() { Make(Places::kSmall + g_big++ % (kPlaces - Places::kSmall)); }

	void SetAge(std::uint32_t a_id, float a_age)
	{
		for (auto& m : g_me->marks)
			if (!a_id || m.id == a_id) {
				m.age = std::clamp(a_age, 0.0f, 3.0f);
				Rules::SetBorn(m, Today(), SpeedOf(m), Settings::Get().realTime);
			}
		g_me->atOnce = true;
		Rebuild();
	}

	void SetFate(std::uint32_t a_id, std::uint32_t a_fate)
	{
		for (auto& m : g_me->marks)
			if (m.id == a_id)
				m.fate = a_fate;
		Rebuild();
	}

	std::uint32_t Worst(bool a_balm)
	{
		const Skin::Mark* best = nullptr;
		const auto        need = [&](const Skin::Mark& m) {
			return a_balm ? 3.0f * m.care + static_cast<float>(m.level) + m.strength * (std::min)(1.0f, m.half * 0.1f) + (m.age >= 2.0f ? 1.0f : 0.0f) : 4.0f * static_cast<float>(m.level) + (m.age < 1.0f ? 2.0f : 0.0f) + 0.1f * (std::min)(m.half, 10.0f);
		};
		for (auto& m : g_me->marks)
			if ((a_balm ? Rules::MayBalm(m, Today()) : Rules::MayBandage(m)) == Rules::No::kFine && (!best || need(m) > need(*best)))
				best = &m;
		return best ? best->id : 0;
	}

	int Treat(std::uint32_t a_id, bool a_balm, float a_power)
	{
		const auto& set = Settings::Get();
		const auto  it = std::ranges::find(g_me->marks, a_id, &Skin::Mark::id);
		if (it == g_me->marks.end() || (a_balm ? Rules::MayBalm(*it, Today()) : Rules::MayBandage(*it)) != Rules::No::kFine)
			return 0;
		bool gone = false;
		if (a_balm) {
			gone = Rules::Balm(*it, a_power, Today());
			Oar::Treating(3, *it, g_me->id ? g_me->id : 0x14);
		}
		else
		{
			Rules::Bandage(*it, a_power, Today(), SpeedOf(*it), set.realTime);
			Oar::Treating(1, *it, g_me->id ? g_me->id : 0x14);
		}
		if (!IsOther() || set.debugLog)
			logger::info("care: {}{} on scar {} (power {:.2f}): level {}, x{:.1f}, {:.0f}% taken away", IsOther() ? std::format("{:08X}: ", g_me->id) : "", a_balm ? "balm" : "bandage", a_id, a_power, it->level, it->rate, it->care * 100.0f);
		if (gone) {
			g_me->marks.erase(it);
			if (g_me->marks.empty()) {
				Clear();
				return 2;
			}
		}
		g_me->atOnce = true;
		Rebuild();
		return gone ? 2 : 1;
	}

	std::vector<RE::FormID> Wounded()
	{
		std::vector<RE::FormID> out;
		for (auto& [id, b] : g_others)
			if (!b.marks.empty() && b.drawn)
				if (auto* a = RE::TESForm::LookupByID<RE::Actor>(id); a && !IsBeast(a))
					out.push_back(id);
		return out;
	}

	std::uint32_t WorstOf(RE::FormID a_who, bool a_balm)
	{
		const auto b = g_others.find(a_who);
		if (b == g_others.end())
			return 0;
		const Skin::Mark* best = nullptr;
		const auto        worse = [](const Skin::Mark& m) { return 10.0f * static_cast<float>(m.level) + (std::min)(m.half, 9.0f) - m.care; };
		for (auto& m : b->second.marks) {
			const bool fine = a_balm ? Rules::MayBalm(m, Today()) == Rules::No::kFine && !Rules::IsBruise(m) : m.age < 1.0f && m.level >= Rules::kSerious && Rules::MayBandage(m) == Rules::No::kFine;
			if (fine && (!best || worse(m) > worse(*best)))
				best = &m;
		}
		return best ? best->id : 0;
	}

	int TreatOther(RE::FormID a_who, std::uint32_t a_id, bool a_balm, float a_power)
	{
		if (!a_id || !g_others.contains(a_who))
			return 0;
		const Scope scope(a_who);
		return Treat(a_id, a_balm, a_power);
	}

	int Unbandage(std::uint32_t a_id)
	{
		const auto& set = Settings::Get();
		int         done = 0;
		for (auto& m : g_me->marks) {
			if ((a_id && m.id != a_id) || !Rules::MayUnbandage(m))
				continue;
			const auto was = m.level;
			Rules::Unbandage(m, Today(), SpeedOf(m), set.realTime);
			done = (std::max)(done, m.age < 1.0f ? 2 : 1);
			Oar::Treating(2, m);
			logger::info("care: bandage off scar {}: {}, level {} -> {}", m.id, m.age < 1.0f ? "still open" : "a scab", was, m.level);
		}
		if (done)
			Rebuild();
		return done;
	}

	void Close(float a_points)
	{
		const auto& set = Settings::Get();
		int         n = 0;
		for (auto& m : g_me->marks)
			if (m.age < 1.0f) {
				Rules::Close(m, a_points, Today(), SpeedOf(m), set.realTime);
				++n;
			}
		if (n && set.debugLog)
			logger::info("care: {:.0f} points of healing, {} open wound(s) closing", a_points, n);
		if (n)
			Rebuild();
	}

	// 0.9.26: a cure for poison (the game's potions, an antidote, a poultice: any effect that cures poison) on the poison in open wounds and
	// scabs: most of their fever goes (Malus.h weighs a mark by what care has taken away) and their veins pale, as a balm would; an open one
	// closes a little. A second cure finds them cured already. Healed ones are scars: nothing left to cure
	int Antidote()
	{
		constexpr float kCured = 0.6f;
		const auto&     set = Settings::Get();
		int             n = 0;
		for (auto& m : g_me->marks)
			if (m.family == Magic::kVenom && m.age < 2.0f && m.care < kCured) {
				m.care = kCured;
				m.strength = (std::min)(m.strength, 1.0f - m.care);
				Rules::Close(m, 150.0f, Today(), SpeedOf(m), set.realTime);
				++n;
			}
		logger::info("care: a cure for poison, {} poisoned wound(s) cured", n);
		g_me->atOnce = g_me->atOnce || n;
		if (n)
			Rebuild();
		return n;
	}

	void SetRealTime(bool a_real)
	{
		Settings::Get().realTime = a_real;
		for (auto& m : g_me->marks)  // each keeps the look it has now
			if (const float speed = SpeedOf(m); speed > 0.0f)
				Rules::SetBorn(m, Today(), speed, a_real);
		Rebuild();
	}

	void NextAge()
	{
		if (g_me->marks.empty())
			return Tell("No scar yet", "Aucune cicatrice");
		const float           now = g_me->marks.back().age >= 2.5f ? 0.0f : std::floor(g_me->marks.back().age + 1.5f);
		constexpr const char* en[]{ "Scars: fresh", "Scars: scab", "Scars: pink", "Scars: healed" };
		constexpr const char* fr[]{ "Cicatrices : fraîches", "Cicatrices : croûte", "Cicatrices : roses", "Cicatrices : guéries" };
		const int             i = std::clamp(static_cast<int>(now), 0, 3);
		SetAge(0, now);
		Tell(en[i], fr[i]);
	}

	void MeltNow()
	{
		const auto& set = Settings::Get();
		int         freed = 0, patches = 0;
		while (const int n = Melt::Once(g_me->marks, Today(), Speed(), set.realTime)) {
			freed += n;
			++patches;
		}
		logger::info("melted by hand: {} time(s), {} place(s) free, {} scar(s) now", patches, freed, g_me->marks.size());
		if (!freed)
			return Tell("No old marks near enough to melt", "Pas de vieilles marques assez proches à fondre");
		Rebuild();
		Tell("Old marks melted", "Vieilles marques fondues");
	}

	void Remove(std::uint32_t a_id)
	{
		const auto n = std::erase_if(g_me->marks, [&](const Skin::Mark& m) { return !a_id || m.id == a_id; });
		logger::info("removed by hand: {} scar(s), {} left", n, g_me->marks.size());
		if (g_me->marks.empty())
			Clear();
		else
			Rebuild();
		if (!a_id)
			Tell("Scars removed", "Cicatrices effacées");
	}

	void Clear()
	{
		g_me->marks.clear();
		g_me->kept.clear();
		g_me->gone.clear();
		g_me->drawn.reset();
		Publish();
		ShowView();
	}

	void Rebuild()
	{
		if (!g_me->id)
			Remember();
		if (g_me->marks.empty()) {
			if (g_me->drawn) {
				g_me->drawn.reset();
				Publish();
			}
			return;
		}
		if (g_me->id && !g_me->mayMerge) {  // ENB edition 0.2.0: beyond the video memory given (Tick): nothing would show the painting
			if (g_me->drawn) {
				g_me->drawn.reset();
				Publish();
			}
			return;
		}
		const auto start = std::chrono::steady_clock::now();
		Heal();
		if (!g_beast)  // 0.2.4: a mark made by an older version on one of the game's own bodies, told from the neck, or on a head
			for (auto& m : g_me->marks)
				if (m.at.z < (m.head ? Skin::kHeadBelow : Skin::kBelow))
					m.at = m.at + Skin::kFromNeck;
		auto       snap = std::make_shared<Render::Snapshot>();
		for (auto& [g, k] : g_me->kept)
			k.seen = false;
		int        placedAgain = 0, changed = 0;
		// 0.9.45: one skin at least, then no more than a few ms a frame: the others wait for the next, as they are
		constexpr double kMost = 4.0;
		bool             worked = false, left = false;
		const auto       enough = [&] { return worked && std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() > kMost; };
		std::unordered_map<std::uint64_t, const RE::BSGeometry*> owner;   // a kind of skin -> the one its marks follow
		std::unordered_map<std::uint64_t, std::shared_ptr<const Bake::Target>> painted;  // a kind of skin -> its textures, for the tattoos over it
		std::unordered_map<std::uint64_t, const Kept*>                         hosts;    // ENB edition: and what it was painted on
		// ENB edition: the scars into copies of a skin's own textures (or a fur shell's, a tattoo's over it, laid out as it), when the
		// painting or those textures change. Another's are smaller, and only within the video memory given (Tick)
		const auto merge = [&](Kept& k, RE::BSGeometry* a_geom, const Kept& a_host, Merge::Kind a_kind, bool a_head) {
			if (g_me->id && !g_me->mayMerge) {
				k.merged.reset();
				return;
			}
			Merge::Sources src;
			if (!a_host.skin || !a_host.loaded || !OwnTextures(a_geom, src))
				return;
			src.kind = a_kind;
			if (a_head || !Settings::Get().enbSpecular)
				src.specular = nullptr;  // a head's t2 is not a specular map
			src.most = g_me->id ? static_cast<UINT>(Settings::Get().enbOthersSide) : 8192u;
			if (k.merged && k.mergedAt == a_host.painted && k.mergedFrom[0] == src.colour && k.mergedFrom[1] == src.normal && k.mergedFrom[2] == src.specular && k.mergedMost == src.most)
				return;
			if (!Render::Merge(a_host.loaded, a_host.skin, src, k.merged))
				return;
			k.mergedAt = a_host.painted;
			k.mergedFrom[0] = src.colour;
			k.mergedFrom[1] = src.normal;
			k.mergedFrom[2] = src.specular;
			k.mergedMost = src.most;
			if (Settings::Get().debugLog) {
				const auto& m = *k.merged;
				logger::info("enb: {}'s '{}' merged into its own textures ({}x{}, normal {}x{}{}, {}{}, {:.0f} MB)", g_me->id ? std::format("{:08X}", g_me->id) : std::string("player"), a_geom->name.c_str(),
					m.colour.width, m.colour.height, m.normal.width, m.normal.height, m.specular.texture ? std::format(", specular {}x{}", m.specular.width, m.specular.height) : std::string(),
					src.modelSpace ? "model space" : "tangent space", a_kind == Merge::Kind::kFur ? ", a fur shell" : a_kind == Merge::Kind::kOverlay ? ", a tattoo" : "", m.Bytes() / 1048576.0);
			}
		};
		int                                                      paintedNow = 0;
		float                                                    share = 0;
		std::unordered_map<std::uint64_t, const Kept*>           twins;   // the same vertices: worked out once
		const auto skins = Skins();
		std::string slow;  // 0.9.18: for a slow pass, which skins and why
		for (auto& s : skins) {
			auto& k = g_me->kept[s.geom.get()];
			k.seen = true;
			if (s.head && std::ranges::none_of(g_me->marks, [](const Skin::Mark& m) { return m.head != 0; })) {
				k.placed.clear();
				k.mesh.reset();
				continue;
			}
			const bool  moves = netimmerse_cast<RE::BSDynamicTriShape*>(s.geom.get()) != nullptr;  // followed every second, without a word
			const void* parts = PartsOf(s.geom.get());
			const auto  print = Print(s.geom.get());
			const auto  goneKey = print ^ (s.head ? 0x9E3779B97F4A7C15ull : 0ull);
			// 0.9.18: the same skin as one that went a moment ago (the same vertices): all it had, nothing worked out again
			if (!k.mesh && !moves && print)
				if (const auto it = g_me->gone.find(goneKey); it != g_me->gone.end()) {
					k = std::move(it->second.first);
					k.seen = true;
					k.parts = parts;
					g_me->gone.erase(it);
					if (Settings::Get().debugLog)
						slow += std::format(" '{}' came back;", s.geom->name.c_str());
				}
			// 0.9.20: a new geometry while the old one is still there, or one of the same name and vertex count (a log:
			// Procedural Armor Destruction makes its "PAD own body" again at each blow, 30 ms each to place and paint 96 marks anew):
			// its painting is the same, for the same texture space
			const std::uint32_t verts = parts ? static_cast<const RE::NiSkinPartition*>(parts)->vertexCount : 0u;
			if (!k.mesh && !moves && print) {
				const Kept* like = nullptr;
				const char* how = "";
				const auto  same = [&](const Kept& o, bool a_byName) {
					return o.mesh && o.skin && !o.moves && o.head == s.head && (a_byName ? (verts && o.verts == verts && o.name == s.geom->name.c_str()) : o.print == print);
				};
				for (int pass = 0; pass < 2 && !like; ++pass) {
					for (auto& [g2, k2] : g_me->kept)
						if (g2 != s.geom.get() && &k2 != &k && same(k2, pass == 1)) {
							like = &k2;
							how = pass ? "as its namesake" : "as one still there";
							break;
						}
					if (!like && pass == 1)
						for (auto& [key, was] : g_me->gone)
							if (same(was.first, true)) {
								like = &was.first;
								how = "as its namesake gone";
								break;
							}
				}
				if (like) {
					k = *like;
					k.seen = true;
					k.parts = parts;
					k.print = print;
					if (Settings::Get().debugLog)
						slow += std::format(" '{}' painted {};", s.geom->name.c_str(), how);
				}
			}
			k.name = s.geom->name.c_str();
			k.verts = verts;
			// 0.9.18: a new partition of the same vertices: the same skin
			if (k.mesh && !moves && print && k.print == print && k.parts != parts)
				k.parts = parts;
			k.head = s.head;
			k.moves = moves;
			const bool  first = !k.mesh;
			const auto  clock = std::chrono::steady_clock::now();
			const bool  reread = moves && (first || k.marks != MarksPrint(s.head) || clock - k.read > std::chrono::seconds(30));
			const bool  fresh = first || k.parts != parts || k.print != print || reread;
			if (fresh && enough()) {
				left = true;
				if (k.skin && k.mesh && !k.placed.empty()) {
					const auto kind = k.mesh->Kind() ^ (s.head ? 1ull << 63 : 0ull);
					painted.try_emplace(kind, k.skin);  // for the tattoos over it
					hosts.try_emplace(kind, &k);
				}
				if (k.merged) {  // ENB edition: as it was; a tattoo, a fur shell too
					snap->map[s.geom.get()] = { k.skin, s.part == Part::kOverlay, k.merged };
					snap->keep.push_back(s.geom);
				}
				continue;
			}
			worked = worked || fresh;
			if (fresh)
				k.read = clock;
			if (fresh && !moves && Settings::Get().debugLog)
				slow += std::format(" '{}' {};", s.geom->name.c_str(), first ? "new" : k.print != print ? "changed shape" : "new parts");
			const auto  twinKey = print ^ (s.head ? 0x9E3779B97F4A7C15ull : 0ull);
			const auto  twin = moves || !print ? twins.end() : twins.find(twinKey);
			if (fresh && twin != twins.end()) {
				k.mesh = twin->second->mesh;
				k.parts = parts;
				k.print = print;
				k.known.clear();
				k.loaded.reset();
			} else if (fresh) {
				k.known.clear();
				if (!moves || k.parts != parts)
					k.loaded.reset();  // a face that only speaks keeps its paint
				auto m = std::make_shared<Skin::Mesh>();
				if (auto* why = Read(s.geom.get(), *m)) {
					static std::set<std::string> told;
					if (told.insert(s.geom->name.c_str()).second)
						logger::info("skin '{}' left alone: {}", s.geom->name.c_str(), why);
					m->pos.clear();
					m->tris.clear();
				}
				changed += k.mesh && k.print != print;
				k.mesh = std::move(m);
				k.parts = parts;
				k.print = print;
			}
			const auto kind = k.mesh->Kind() ^ (s.head ? 1ull << 63 : 0ull);
			if (s.part == Part::kOverlay || s.part == Part::kFur) {  // the same texture space as the skin under it: what that one has, nothing to work out
				if (const auto it = painted.find(s.part == Part::kFur ? s.host : kind); it != painted.end() && (s.part == Part::kFur || Settings::Get().overlays)) {
					if (const auto h = hosts.find(it->first); h != hosts.end())
						merge(k, s.geom.get(), *h->second, s.part == Part::kFur ? Merge::Kind::kFur : Merge::Kind::kOverlay, s.head);
					snap->map[s.geom.get()] = { it->second, s.part == Part::kOverlay, k.merged };
					snap->keep.push_back(s.geom);
				}
				if (!moves && print)
					twins.try_emplace(twinKey, &k);
				continue;
			}
			// its marks follow the first skin of that kind, as the body is shaped; a tattoo, the first person's arms, only show them
			bool follow = false;
			if (s.part == Part::kSkin && !s.first && !k.mesh->pos.empty())
				follow = owner.try_emplace(k.mesh->Kind() ^ (s.head ? 1ull << 63 : 0ull), s.geom.get()).first->second == s.geom.get();
			if (!follow && twin != twins.end() && twin->second->mesh == k.mesh && (fresh || k.marks != MarksPrint(s.head))) {
				k.placed = twin->second->placed;
				k.known = twin->second->known;
				k.marks = MarksPrint(s.head);
				++placedAgain;
			} else if (fresh || k.marks != MarksPrint(s.head)) {
				const auto was = std::move(k.placed);
				const auto knew = std::move(k.known);
				k.placed.clear();
				k.known.clear();
				for (auto& m : g_me->marks) {
					Skin::Placed to;
					if (k.mesh->pos.empty() || s.head != (m.head != 0))
						continue;
					if (const auto it = knew.find(m.id); it != knew.end() && it->second == PrintOf(m)) {  // it did not move
						if (const auto p = std::ranges::find(was, m.id, &std::pair<std::uint32_t, Skin::Placed>::first); p != was.end())
							k.placed.push_back(*p);
						k.known.emplace(m.id, it->second);
						continue;
					}
					if (Skin::Place(*k.mesh, m, to, follow))
						k.placed.emplace_back(m.id, to);
					else if (Magic::IsZone(m.chop) && m.half > 5.0f)  // a large one is on every skin around
						k.placed.emplace_back(m.id, Skin::Placed{ m.at, m.way, m.face, m.half, m.wide });
					k.known.emplace(m.id, PrintOf(m));
				}
				k.marks = MarksPrint(s.head);  // after: a mark on its own skin may just have moved
				if (!moves || first)
					++placedAgain;
			}
			if (!moves && print)
				twins.try_emplace(twinKey, &k);
			if (k.placed.empty() || k.mesh->uv.empty()) {
				k.skin.reset();
				k.merged.reset();
				k.painted = 0;
				continue;
			}
			// a skin shows so many at most: the ones that matter
			if (k.placed.size() > Render::kMaxMarks) {
				const int  keep = Settings::Get().permanent;
				const auto worth = [&](const std::pair<std::uint32_t, Skin::Placed>& a) {
					const auto it = std::ranges::find(g_me->marks, a.first, &Skin::Mark::id);
					return it == g_me->marks.end() ? -1e9f : Rules::Worth(*it, keep);
				};
				std::ranges::sort(k.placed, std::greater<>{}, worth);
			}
			Bake::Data    d{};
			std::uint32_t n = 0;
			std::uint64_t now = 1469598103934665603ull;
			// 0.3.2: healing alone waits until the card is free, and its turn (HealRules.h): meanwhile a wound is told as it was painted
			const bool    mayHeal = g_me->atOnce || !k.skin || (start >= k.healsAt && Render::WaitingMs() < Healing::kWaiting);
			bool          healed = false;
			const double  asked = Render::AskedMs();
			std::unordered_map<std::uint32_t, std::pair<std::uint64_t, std::size_t>> ones;  // each mark: what it is, where it is in d
			const auto    count = [&](float a_v, float a_step) { now = (now ^ static_cast<std::uint64_t>(std::llround(a_v / a_step))) * 1099511628211ull; };
			for (auto [id, to] : k.placed) {
				const auto it = std::ranges::find(g_me->marks, id, &Skin::Mark::id);
				if (it == g_me->marks.end() || n >= Render::kMaxMarks)
					continue;
				const std::size_t o = 4 * (1 + 4 * static_cast<std::size_t>(n++));
				const bool        zone = Magic::IsZone(it->chop);
				if (zone) {  // its strength does not stretch; a side's way is where it came from
					to.wide = it->wide;
					if ((static_cast<std::uint32_t>(it->deep) & 7u) == Magic::kSide)
						to.way = it->from;
				}
				// healing goes by small steps: painted again only when it would show
				const float age = std::round(it->age * 25.0f) / 25.0f, strength = std::round(it->strength * 25.0f) / 25.0f;
				// bandaged: told by the seed's sign, -(seed + 1 + 100 x its look). 0.9.40: the look is the dressing it gets (Field.hlsli PCS_Wrap):
				// 1 + how bad it was before the bandage (0 light .. 2 lasting), + 3 a honey one (power 2 or more); 0: not told (seeds stay under 97)
				// 0.9.41: + 7 x how dirty it is (0 to 3, a step a day: Rules::Soiled)
				const float look = 1.0f + static_cast<float>((std::min)(it->level + it->eased, 2u)) + (it->rate > 2.9f ? 3.0f : 0.0f) + 7.0f * std::clamp(it->soiled, 0.0f, 3.0f);
				float v[16]{ to.at.x, to.at.y, to.at.z, static_cast<float>(it->chop), to.way.x, to.way.y, to.way.z, to.half, to.face.x, to.face.y, to.face.z,
					to.wide, age, it->rate > 1.01f && it->age < 1.95f ? -(it->seed + 1.0f + 100.0f * look) : it->seed + ((it->cause & Skin::Mark::kWashed) && it->age < 1.0f ? 100.0f : 0.0f), strength, it->deep };  // 0.9.41: + 100, its blood washed off
				if (const auto old = k.shown.find(id); old != k.shown.end() && Healing::Only(old->second.v.data(), v, moves)) {
					if (mayHeal)
						healed = true;
					else
						for (int q = moves ? 11 : 0; q < 16; ++q)
							v[q] = old->second.v[q];
				}
				std::memcpy(d.data() + o, v, sizeof(v));
				const auto before = std::exchange(now, 1469598103934665603ull ^ id);
				for (int q = moves ? 11 : 0; q < 16; ++q)  // a face moves all the time: its scars are not painted again for that
					count(v[q], q < 3 ? 0.05f : 0.01f);
				count(v[3], 1.0f);
				count(to.half, moves ? 0.5f : 0.05f);
				ones.emplace(id, std::pair{ now, o });
				now = (before ^ now) * 1099511628211ull;
			}
			d[0] = 1.0f;
			d[1] = g_beast ? 1.0f : 0.0f;  // 0.9.12: a beast's coat (Field.hlsli: blood in the fur, fur parted)
			d[2] = static_cast<float>(n);
			d[3] = Settings::Get().relief;
			const auto marks = std::exchange(now, 1469598103934665603ull);
			count(d[3], 0.01f);
			count(static_cast<float>(Settings::Get().detail), 1.0f);
			if (!moves)
				now = (now ^ k.print) * 1099511628211ull;
			const auto under = now;
			now = (marks ^ under) * 1099511628211ull;
			if ((!k.skin || k.painted != now) && enough()) {
				left = true;
				if (!k.skin)
					continue;
			} else if (!k.skin || k.painted != now) {
				worked = true;
				const int  detail = Settings::Get().detail;
				const bool mine = !g_me->id;
				const bool newFace = moves && k.loadedOf != k.mesh.get();
				if (newFace && !Render::Reshape(*k.mesh, k.loaded))
					k.loaded.reset();  // as the face is now: the marks are told on it
				// only what changed is painted again: a new wound, one that closes, one that is gone
				Bake::Area where{ false, {} };
				float      part = 1;
				if (!k.skin || k.under != under || newFace)
					where.all = true;
				else {
					for (auto& [id, one] : ones)
						if (const auto it = k.shown.find(id); it == k.shown.end() || it->second.what != one.first) {
							where.Add(Bake::Around(d.data() + one.second));
							if (it != k.shown.end())
								where.Add(it->second.where);
						}
					for (auto& [id, was] : k.shown)
						if (!ones.contains(id))
							where.Add(was.where);
					if (where.at.empty())
						where.all = true;
				}
				if (Render::Paint(k.mesh, k.loaded, d, mine ? 512 << detail : 1024, mine ? (detail == 3 ? 34.0f : detail == 2 ? 17.0f : 9.0f) : 9.0f, k.skin, where, &part)) {
					k.painted = now;
					k.under = under;
					k.loadedOf = k.mesh.get();
					std::unordered_map<std::uint32_t, Kept::Was> shown;
					for (auto& [id, one] : ones) {
						const auto it = k.shown.find(id);
						shown[id] = it != k.shown.end() && it->second.what == one.first && !moves ? it->second : Kept::Was{ one.first, Bake::Around(d.data() + one.second) };
						std::memcpy(shown[id].v.data(), d.data() + one.second, sizeof(float) * 16);
					}
					k.shown = std::move(shown);
					share += part;
					++paintedNow;
				} else if (!k.skin)
					continue;
			}
			merge(k, s.geom.get(), k, Merge::Kind::kSkin, s.head);
			if (healed && k.painted == now)
				k.healsAt = start + std::chrono::milliseconds(static_cast<int>(1000.0 * Healing::Wait(Render::AskedMs() - asked, SkinsShown())));
			painted.try_emplace(kind, k.skin);
			hosts.try_emplace(kind, &k);
			snap->map[s.geom.get()] = { k.skin, false, k.merged };
			snap->keep.push_back(s.geom);
		}
		// 0.9.39: what is seen of the marks: those laid on a skin the game draws now, as it is worn (tried in game: in rags, nobody remarked
		// on anything; the remarks took any body armour for a cover)
		if (!left)
			g_me->onShow.clear();
		for (auto& s : skins)
			if (s.part == Part::kSkin && !s.first)
				if (const auto it = g_me->kept.find(s.geom.get()); it != g_me->kept.end())
					for (auto& pl : it->second.placed)
						g_me->onShow.insert(pl.first);
		{
			const auto t = std::chrono::steady_clock::now();
			std::erase_if(g_me->gone, [&](const auto& p) { return t - p.second.second > std::chrono::seconds(120); });
			for (auto it = g_me->kept.begin(); it != g_me->kept.end();) {
				if (it->second.seen) {
					++it;
					continue;
				}
				// kept a while: a skin that is put on again, or rebuilt by another mod, comes back with its paint
				auto& k = it->second;
				k.merged.reset();  // ENB edition: made again if it comes back (a moment's work), its video memory free meanwhile
				if (k.mesh && k.print && k.skin && g_me->gone.size() < 12 && !k.moves)
					g_me->gone.insert_or_assign(k.print ^ (k.head ? 0x9E3779B97F4A7C15ull : 0ull), std::pair{ std::move(k), t });
				it = g_me->kept.erase(it);
			}
		}
		g_me->waiting = left;
		if (!left)
			g_me->atOnce = false;
		if (placedAgain && !left)
			Retie(skins);
		if (left)
			Later(g_me->id);
		g_me->drawn = std::move(snap);
		Publish();
		ShowView();
		if ((placedAgain || paintedNow) && Settings::Get().debugLog) {
			const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
			logger::info("{} scar(s) placed again on {} of {} skin(s), {} changed shape, {} painted ({:.0f}%), in {:.1f} ms{}{}{}", g_me->marks.size(), placedAgain, skins.size(), changed, paintedNow, 100.0f * share / static_cast<float>((std::max)(paintedNow, 1)), ms, left ? ", the rest in the next frame" : "",
				ms > 20.0 ? ":" : "", ms > 20.0 ? slow : "");
		}
	}

	bool BeastWithSkin(RE::Actor* a_actor)
	{
		if (!a_actor || !Settings::Get().For(3).on || !IsBeast(a_actor))
			return false;
		if (a_actor->HasKeywordString("ActorTypeNPC"))
			return true;  // a race no one plays, made as a person
		for (auto k : { "ActorTypeDwarven", "ActorTypeGhost", "ActorTypeDragon" })  // 0.9.12: no dragon: its body burns when its soul is taken
			if (a_actor->HasKeywordString(k))
				return false;
		if (!a_actor->HasKeywordString("ActorTypeAnimal") && !a_actor->HasKeywordString("ActorTypeCreature") && !a_actor->HasKeywordString("ActorTypeDragon") &&
			!a_actor->HasKeywordString("ActorTypeUndead") && !a_actor->HasKeywordString("ActorTypeDaedra") && !a_actor->HasKeywordString("ActorTypeGiant"))
			return false;
		const auto* race = a_actor->GetRace();
		const auto  id = Lower(race && race->GetFormEditorID() ? race->GetFormEditorID() : "");
		for (auto k : { "atronach"sv, "wisp"sv, "witchlight"sv, "dwarven"sv, "spectral"sv, "ghost"sv, "skeleton"sv, "ashspawn"sv, "ashguardian"sv, "seeker"sv })
			if (id.find(k) != std::string::npos)
				return false;
		return true;
	}

	void Forget()
	{
		Malus::Reset();
		Foes::Reset();  // 0.9.45
		Dirt::Forget();
		Remarks::Forget();
		Oar::Forget();
		Gear::DropAll();  // 0.9.41
		g_others.clear();
		g_player.bare.reset();  // perhaps someone else
		g_later.clear();
		g_strikes.clear();
		g_stand.reset();
		Clear();
	}

	void ForgetOthers()
	{
		logger::info("removed by hand: the scars of {} other(s)", g_others.size());
		g_others.clear();
		Publish();
	}

	// about once a second: the player, then a few of the others, in turn
	void Tick()
	{
		const Timer timer;
		g_steps = 0;
		if (g_stand && std::chrono::steady_clock::now() - g_stand->at > std::chrono::seconds(1))
			g_stand.reset();
		if (!g_strikes.empty())
			Render::WantStep();
		// ENB edition 0.2.0: what was drawn, each minute (are our textures where the skin's were)
		if (static auto stats = std::chrono::steady_clock::now(); Settings::Get().debugLog && std::chrono::steady_clock::now() - stats > std::chrono::seconds(60)) {
			stats = std::chrono::steady_clock::now();
			Render::LogStats();
		}
		Render::Warm();
		Dirt::Tick(g_player.marks);  // 0.9.28
		Wash(RE::PlayerCharacter::GetSingleton(), g_player.marks);  // 0.9.41
		Rebuild();
		Malus::Update(g_player.marks);
		Sprint::Update(g_player.marks);
		PublishStatus();
		Oar::Tick();
		Remarks::Tick(g_player.marks);
		Remarks::Greet(g_player.marks);
		Care::Others();
		Healer::Tick();  // 0.9.41
		Veterans();      // 0.9.41
		if (auto* me = RE::PlayerCharacter::GetSingleton())
			Gear::Update(me, g_player.marks);  // 0.9.41
		if (g_others.empty()) {
			Foes::Tick({});
			std::scoped_lock l(g_viewLock);
			g_team.clear();
			return;
		}
		auto*       player = RE::PlayerCharacter::GetSingleton();
		static int  turn = 0;
		int         i = 0, done = 0;
		bool        changed = false;
		const int   size = static_cast<int>(g_others.size());
		std::vector<RE::FormID> due;
		++turn;
		for (auto it = g_others.begin(); it != g_others.end();) {
			auto&      b = it->second;
			auto*      actor = RE::TESForm::LookupByID<RE::Actor>(it->first);
			const bool there = actor && actor->Is3DLoaded();
			if (b.marks.empty() || !Settings::Get().For(actor && actor->IsPlayerTeammate() ? 1 : actor && IsBeast(actor) ? 3 : 2).on || (!there && (!actor || actor->IsDead() || it->first >= 0xFF000000))) {
				changed = changed || b.drawn;
				Gear::Drop(it->first);
				it = g_others.erase(it);
				continue;
			}
			if (there && !IsBeast(actor))
				Gear::Update(actor, b.marks);  // 0.9.41
			const bool washed = there && Wash(actor, b.marks);  // painted again now
			if (!there || !player || actor->GetPosition().GetDistance(player->GetPosition()) > 3000.0f) {  // too far to see a scar
				changed = changed || b.drawn;
				b.drawn.reset();
				if (!there) {
					b.kept.clear();
					b.gone.clear();
				}
			} else if (!b.drawn || washed || (i + turn) % (std::max)(1, size / 2) == 0)
				due.push_back(it->first);
			++i;
			++it;
		}
		// ENB edition 0.2.0: the copies of others' skins (followers first, then the nearest) within the video memory given; those beyond
		// are not painted at all (nothing would show them), and give theirs back
		{
			struct One
			{
				Body*       b;
				bool        follower;
				float       away;
				std::size_t bytes;
			};
			std::vector<One> close;
			const auto       side = static_cast<std::size_t>(Settings::Get().enbOthersSide);
			for (auto& [id, b] : g_others) {
				auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
				if (!actor || !actor->Is3DLoaded() || !player || b.marks.empty())
					continue;
				const float away = actor->GetPosition().GetDistance(player->GetPosition());
				if (away > 3000.0f)
					continue;
				std::size_t bytes = 0;
				for (auto& [g, k] : b.kept)
					bytes += k.merged ? k.merged->Bytes() : 0;
				if (!bytes)
					bytes = side * side * 4 * 4 / 3 * 5 / 2;  // not yet made: a body's colour, normal and specular, its hands, feet and head
				close.push_back({ &b, actor->IsPlayerTeammate(), away, bytes });
			}
			std::ranges::sort(close, [](const One& a, const One& b) { return a.follower != b.follower ? a.follower : a.away < b.away; });
			const std::size_t budget = static_cast<std::size_t>(Settings::Get().enbOthersMB) << 20;
			std::size_t       used = 0, shown = 0, left = 0;
			std::unordered_set<const Body*> may;
			for (auto& o : close) {
				if (used + o.bytes > budget)
					continue;
				used += o.bytes;
				may.insert(o.b);
			}
			for (auto& [id, b] : g_others) {
				const bool now = may.contains(&b);
				if (b.mayMerge && !now) {
					changed = changed || b.drawn;
					b.drawn.reset();
					b.kept.clear();
					b.gone.clear();
					++left;
				} else if (!b.mayMerge && now)
					due.insert(due.begin(), id);
				b.mayMerge = now;
				shown += now;
			}
			static std::size_t lastShown = SIZE_MAX, lastNear = SIZE_MAX;
			if (Settings::Get().debugLog && (shown != lastShown || close.size() != lastNear || left)) {
				lastShown = shown;
				lastNear = close.size();
				logger::info("enb: the scars of {} of {} other(s) near shown, about {:.0f} of {} MB{}", shown, close.size(), used / 1048576.0, Settings::Get().enbOthersMB,
					left ? std::format(" ({} beyond: their copies freed)", left) : std::string());
			}
		}
		std::erase_if(due, [](RE::FormID a_id) { const auto it = g_others.find(a_id); return it == g_others.end() || !it->second.mayMerge; });
		if (changed)
			Publish();
		{  // 0.9.45: the wounds weigh on them
			std::vector<Foes::One> there;
			for (auto& [id, b] : g_others)
				if (auto* a = RE::TESForm::LookupByID<RE::Actor>(id); a && a->Is3DLoaded() && !b.marks.empty())
					there.push_back({ a, &b.marks });
			Foes::Tick(there);
		}
		// 0.9.41: the followers near and their wounds, for the menu (the player can treat them)
		{
			std::vector<Team> team;
			for (auto& [id, b] : g_others) {
				auto* a = RE::TESForm::LookupByID<RE::Actor>(id);
				if (b.marks.empty() || !a || !a->Is3DLoaded() || a->IsDead() || !a->IsPlayerTeammate() || IsBeast(a) || (player && a->GetPosition().GetDistance(player->GetPosition()) > 1500.0f))
					continue;
				const Scope scope(id);
				Team        t;
				t.id = id;
				t.name = a->GetDisplayFullName() ? a->GetDisplayFullName() : "?";
				t.wounds = ViewsOf();
				team.push_back(std::move(t));
			}
			std::scoped_lock l(g_viewLock);
			g_team = std::move(team);
		}
		for (const auto id : due) {  // 0.9.45: one a frame, no longer three at once
			if (++done > 3)
				break;
			Later(id);
		}
	}

	void Step()
	{
		const Timer timer;
		if (!g_strikes.empty()) {  // first: both wounds of a blow are then placed and painted together
			const auto s = g_strikes.front();
			g_strikes.pop_front();
			Take(s);
			if (!g_strikes.empty() || !g_later.empty())
				Render::WantStep();
			return;
		}
		if (g_later.empty() || ++g_steps > 60)  // the painter is not ready: Tick asks again
			return;
		const auto id = g_later.front();
		g_later.pop_front();
		auto* actor = id ? RE::TESForm::LookupByID<RE::Actor>(id) : nullptr;
		if (!id || (g_others.contains(id) && actor && actor->Is3DLoaded())) {
			const Scope scope(id);
			Rebuild();
		}
		if (!g_later.empty())
			Render::WantStep();
	}

	void Save(SKSE::SerializationInterface* a_intfc)
	{
		Malus::Save(a_intfc);
		Foes::Save(a_intfc);
		Dirt::Save(a_intfc);
		const auto data = SaveFormat::Write(g_player.marks);
		if (!a_intfc->OpenRecord('PCSM', SaveFormat::kVersion) || !a_intfc->WriteRecordData(data.data(), static_cast<std::uint32_t>(data.size())))
			logger::error("save: could not write the scars");
		else
			logger::info("save: {} scar(s)", g_player.marks.size());
		// the others: those who live, and are in the world for good (a bandit made for a while is not there after a load)
		std::vector<std::uint8_t> out;
		std::uint32_t             n = 0;
		const auto                put = [&](std::uint32_t x) { out.insert(out.end(), reinterpret_cast<const std::uint8_t*>(&x), reinterpret_cast<const std::uint8_t*>(&x) + 4); };
		put(0);
		for (auto& [id, b] : g_others) {
			const auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
			if (b.marks.empty() || id >= 0xFF000000 || !actor || actor->IsDead())
				continue;
			const auto one = SaveFormat::Write(b.marks);
			put(id);
			put(static_cast<std::uint32_t>(one.size()));
			out.insert(out.end(), one.begin(), one.end());
			++n;
		}
		std::memcpy(out.data(), &n, 4);
		if (n && (!a_intfc->OpenRecord('PCSN', 1) || !a_intfc->WriteRecordData(out.data(), static_cast<std::uint32_t>(out.size()))))
			logger::error("save: could not write the others' scars");
		else if (n)
			logger::info("save: {} other(s) with scars", n);
		// 0.9.39: what each was and the pace their marks' days are told by, after the marks: read back in that order
		std::vector<std::uint32_t> paces;
		const auto                 told = [&](RE::FormID a_id, const Body& b) {
			if (b.pace >= 0.0f)
				paces.insert(paces.end(), { a_id, b.kin, std::bit_cast<std::uint32_t>(b.pace), std::bit_cast<std::uint32_t>(b.keeps) });
		};
		told(0x14, g_player);
		for (auto& [id, b] : g_others)
			if (!b.marks.empty() && id < 0xFF000000)
				told(id, b);
		if (!paces.empty() && (!a_intfc->OpenRecord('PCSH', 1) || !a_intfc->WriteRecordData(paces.data(), static_cast<std::uint32_t>(paces.size() * 4))))
			logger::error("save: could not write the pace of healing");
	}

	void Load(SKSE::SerializationInterface* a_intfc)
	{
		Forget();
		g_player.kin = 0;
		g_player.pace = Settings::Get().healing;  // a save of before 0.9.39 tells nothing: its marks healed as a human's
		g_player.keeps = 1.0f;
		std::uint32_t type = 0, version = 0, length = 0;
		while (a_intfc->GetNextRecordInfo(type, version, length)) {
			if (type == 'PCSA') {
				Malus::Load(a_intfc, version, length);
				continue;
			}
			if (type == 'PCSD') {  // 0.9.52
				Dirt::Load(a_intfc, version, length);
				continue;
			}
			if (type == 'PCSB') {  // 0.9.45
				Foes::Load(a_intfc, version, length);
				continue;
			}
			if (type == 'PCSN' && version == 1 && length >= 4 && length <= (16u << 20)) {
				std::vector<std::uint8_t> data(length);
				data.resize(a_intfc->ReadRecordData(data.data(), length));
				std::size_t at = 0;
				const auto  take = [&](std::uint32_t& x) {
					if (data.size() - at < 4)
						return false;
					std::memcpy(&x, data.data() + at, 4);
					at += 4;
					return true;
				};
				std::uint32_t n = 0, id = 0, size = 0;
				if (!take(n))
					continue;
				for (; n && take(id) && take(size) && data.size() - at >= size; --n) {
					const std::vector<std::uint8_t> one(data.begin() + static_cast<std::ptrdiff_t>(at), data.begin() + static_cast<std::ptrdiff_t>(at + size));
					at += size;
					RE::FormID now = 0;
					int        bad = 0;
					auto       marks = SaveFormat::Read(one, bad);
					if (marks.empty() || !a_intfc->ResolveFormID(id, now) || now == 0x14)
						continue;
					for (auto& m : marks)
						g_next = (std::max)(g_next, m.id + 1);
					auto& b = g_others[now];
					b.id = now;
					b.marks = std::move(marks);
					b.pace = Settings::Get().healing;
				}
				logger::info("load: {} other(s) with scars", g_others.size());
				continue;
			}
			if (type == 'PCSH' && version == 1 && length % 16 == 0 && length <= (1u << 20)) {
				std::vector<std::uint32_t> paces(length / 4);
				paces.resize(a_intfc->ReadRecordData(paces.data(), length) / 16 * 4);
				for (std::size_t i = 0; i + 3 < paces.size(); i += 4) {
					RE::FormID  now = 0;
					const float pace = std::bit_cast<float>(paces[i + 2]), keeps = std::bit_cast<float>(paces[i + 3]);
					if (!std::isfinite(pace) || pace < 0.0f || pace > 1000.0f || !std::isfinite(keeps) || (paces[i] != 0x14 && !a_intfc->ResolveFormID(paces[i], now)))
						continue;
					const auto b = g_others.find(now);
					if (paces[i] != 0x14 && b == g_others.end())
						continue;
					auto& to = paces[i] == 0x14 ? g_player : b->second;
					to.kin = paces[i + 1] & 3u;
					to.pace = pace;
					to.keeps = std::clamp(keeps, 0.0f, 1.0f);
				}
				continue;
			}
			if (type != 'PCSM')
				continue;
			if (version == 0 || version > SaveFormat::kVersion || length > (4u << 20)) {
				logger::warn("load: a record of version {} ({} bytes) left out", version, length);
				continue;
			}
			std::vector<std::uint8_t> data(length);
			if (length)
				data.resize(a_intfc->ReadRecordData(data.data(), length));
			int bad = 0;
			g_me->marks = SaveFormat::Read(data, bad);
			if (g_me->marks.size() > MostPlayer())
				g_me->marks.erase(g_me->marks.begin(), g_me->marks.end() - static_cast<std::ptrdiff_t>(MostPlayer()));
			for (auto& m : g_me->marks)
				g_next = (std::max)(g_next, m.id + 1);
			logger::info("load: {} scar(s){}", g_me->marks.size(), bad ? std::format(", {} left out (not readable)", bad) : "");
		}
		ShowView();
	}
}
