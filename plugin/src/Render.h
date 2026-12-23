// Procedural Combat Scars - the painted scars, given to the Lighting shader draw by draw (texture slots t122 to t124)
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "BakeCore.h"
#include "MergeCore.h"

namespace PCS::Render
{
	inline constexpr std::uint32_t kSlot = 122;
	inline constexpr std::uint32_t kMaxMarks = Bake::kMost;

	struct Shown
	{
		std::shared_ptr<const Bake::Target> skin;
		bool                                overlay = false;  // a tattoo over it: only where the wounds are
		std::shared_ptr<const Merge::Merged> merged;          // ENB edition: the skin's own textures with the scars, drawn in their place
	};
	// what the render thread reads: geometry -> its textures. Built on the main thread, swapped whole.
	struct Snapshot
	{
		std::unordered_map<const RE::BSGeometry*, Shown> map;
		std::vector<RE::NiPointer<RE::BSGeometry>>       keep;  // a listed geometry is never freed and its address reused
	};

	void Publish(std::shared_ptr<const Snapshot> a_snapshot);
	void InstallHooks();
	void LogStats();

	// main thread. Paints the scars of a skin, into io_to when it has the right size. False: not ready yet (the game starts), ask again
	bool Paint(const std::shared_ptr<const Skin::Mesh>& a_mesh, std::shared_ptr<Bake::Geometry>& io_loaded, const Bake::Data& a_data, int a_most, float a_fine, std::shared_ptr<Bake::Target>& io_to, Bake::Area a_where = {}, float* o_share = nullptr);

	// ENB edition 0.2.4, main thread: the shaders made ready before the first wound (a hitch at the main menu, not in a fight)
	void Warm();
	// ENB edition 0.2.4, main thread, before Paint: the same skin, its vertices moved (a face that speaks): told to the buffers it has, on the
	// render thread. False: not the same vertices and triangles, load it again
	bool Reshape(const Skin::Mesh& a_mesh, const std::shared_ptr<Bake::Geometry>& a_loaded);

	// ENB edition, main thread, after Paint: the skin's colour and normal (as the game holds them; its specular map) with the scars of
	// a_scars, into io (a new one when their sizes change: the one drawn now is left as it is). False: not ready, or not done
	bool Merge(const std::shared_ptr<Bake::Geometry>& a_g, const std::shared_ptr<Bake::Target>& a_scars, const Merge::Sources& a_s, std::shared_ptr<Merge::Merged>& io);

	// 0.9.45: the main thread asks for its next step, one a frame (Scars::Step); and tells the time it took, for the log's hitches
	void SetStepTask(void (*a_task)());
	void WantStep();
	void Spent(double a_ms);

	// 0.3.2, main thread: the graphics card's time, ms, as it was measured: of what is asked and not done yet; of all that was asked since the start
	double WaitingMs();
	double AskedMs();

	// about once a second the render thread queues this on the main thread (snapshot rebuilt: 3D reloads, unloads)
	void SetRefreshTask(void (*a_task)());
}
