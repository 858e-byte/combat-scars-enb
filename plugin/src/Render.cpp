// Procedural Combat Scars - per-draw scars for the Lighting shader (texture slot t122)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The scars are painted on the main thread's side into a deferred context (BakeCore.h); the render thread runs that list once, with its
// own state put back after. Then, after BSLightingShader::SetupGeometry has set a draw up, a skin with scars gets its three textures in
// t122 to t124; every other draw gets the slots emptied, so the shader reads 0 there and does nothing. t121 is Procedural Armor Destruction's.
#include "Render.h"

#include "FernCore.h"
#include "NoiseCore.h"

#include <fstream>
#include <future>
#include <mutex>

namespace PCS::Render
{
	namespace
	{
		std::atomic<std::shared_ptr<const Snapshot>> g_snapshot;

		using Bake::ComPtr;
		Bake::Painter                          g_painter;
		Merge::Merger                          g_merger;   // ENB edition
		ComPtr<ID3D11DeviceContext>            g_aside;  // deferred: what is to be painted
		std::mutex                             g_lock;
		std::vector<ComPtr<ID3D11CommandList>> g_due;
		std::atomic<bool>                      g_some{ false };
		std::atomic<int>                       g_painted{ 0 };
		bool                                   g_d3dFailed = false;
		struct Swap  // render thread only: what is in the renderer's record in place of the skin's own
		{
			ID3D11ShaderResourceView* ours = nullptr;
			ID3D11ShaderResourceView* own = nullptr;
		};
		Swap g_swap[3];  // t0 the colour, t1 the normal, t2 a model-space body's specular map

		std::atomic<std::uint64_t> g_markedDraws{ 0 }, g_allDraws{ 0 };
		std::atomic<std::uint64_t> g_slotSeen[3]{}, g_slotOwn[3]{};  // 0.2.0: a slot swapped, and the game had the skin's own texture there
		void (*g_refreshTask)() = nullptr;
		std::chrono::steady_clock::time_point g_lastRefresh{};

		std::future<Noise::Textures> g_noise;  // worked out aside while the game starts
		std::future<Fern::Texture>   g_fern;
		ID3D11ShaderResourceView*    g_noiseViews[3]{};

		bool MakeFern(ID3D11Device* a_device, const Fern::Texture& a_t, ID3D11ShaderResourceView** o_view)
		{
			D3D11_TEXTURE2D_DESC d{};
			d.Width = d.Height = Fern::kSide;
			d.MipLevels = Fern::kMips;
			d.ArraySize = 1;
			d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
			d.SampleDesc.Count = 1;
			d.Usage = D3D11_USAGE_IMMUTABLE;
			d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
			D3D11_SUBRESOURCE_DATA s[Fern::kMips]{};
			for (int m = 0; m < Fern::kMips; ++m)
				s[m] = { a_t.level[m].data(), static_cast<UINT>(Fern::kSide >> m) * 4, 0 };
			ID3D11Texture2D* t = nullptr;
			if (FAILED(a_device->CreateTexture2D(&d, s, &t)))
				return false;
			const bool ok = SUCCEEDED(a_device->CreateShaderResourceView(t, nullptr, o_view));
			t->Release();
			return ok;
		}

		bool MakeTexture(ID3D11Device* a_device, const std::vector<std::uint16_t>& a_data, UINT a_ways, DXGI_FORMAT a_format, ID3D11ShaderResourceView** o_view)
		{
			D3D11_TEXTURE3D_DESC d{};
			d.Width = d.Height = d.Depth = Noise::kTexels;
			d.MipLevels = 1;
			d.Format = a_format;
			d.Usage = D3D11_USAGE_IMMUTABLE;
			d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
			const UINT             row = Noise::kTexels * a_ways * 2;
			D3D11_SUBRESOURCE_DATA s{ a_data.data(), row, row * Noise::kTexels };
			ID3D11Texture3D*       t = nullptr;
			if (FAILED(a_device->CreateTexture3D(&d, &s, &t)))
				return false;
			const bool ok = SUCCEEDED(a_device->CreateShaderResourceView(t, nullptr, o_view));
			t->Release();
			return ok;
		}

		std::vector<char> File(const char* a_name)
		{
			std::ifstream in(std::string("Data\\Shaders\\PCS\\") + a_name, std::ios::binary);
			return std::vector<char>(std::istreambuf_iterator<char>(in), {});
		}

		// 0.2.1: ENBSeries, if it is there: its d3d11.dll exports these (its SDK, enbseries.h). It wraps the game's Direct3D: the device
		// and contexts we get go through it
		void TellEnb()
		{
			auto* d3d = GetModuleHandleW(L"d3d11.dll");
			using Get = long (*)();
			const auto version = d3d ? reinterpret_cast<Get>(GetProcAddress(d3d, "ENBGetVersion")) : nullptr;
			const auto sdk = d3d ? reinterpret_cast<Get>(GetProcAddress(d3d, "ENBGetSDKVersion")) : nullptr;
			if (version) {
				const long v = version(), k = sdk ? sdk() : 0;
				logger::info("enb: ENBSeries {}.{:03} found (SDK {}.{:02}): the game's Direct3D goes through it", v / 1000, v % 1000, k / 1000, k % 1000);
			} else
				logger::info("enb: no ENBSeries (the game's own Direct3D): the scars show the same way, through the skin's textures");
		}

		// 0.2.1: a painting or a merging not done: said (the first ones, then one in a hundred), and what was recorded thrown away, or the
		// next list would carry it
		void Failed(const char* a_what, HRESULT a_hr)
		{
			static std::atomic<int> n{ 0 };
			if (const int i = ++n; i <= 8 || i % 100 == 0)
				logger::warn("render: {} not done ({}{}), {} time(s)", a_what, a_hr == S_OK ? "drawing refused" : "FinishCommandList failed, ",
					a_hr == S_OK ? std::string() : std::format("0x{:08X}", static_cast<std::uint32_t>(a_hr)), i);
			ComPtr<ID3D11CommandList> junk;
			if (g_aside)
				g_aside->FinishCommandList(FALSE, &junk);
		}

		// main thread: all that painting needs. The noise is worked out aside, a second or two after the start
		bool Ready()
		{
			if (g_painter.Ok())
				return true;
			if (g_d3dFailed || !g_noise.valid() || g_noise.wait_for(0s) != std::future_status::ready || !g_fern.valid() || g_fern.wait_for(0s) != std::future_status::ready)
				return false;
			auto device = reinterpret_cast<ID3D11Device*>(RE::BSGraphics::Renderer::GetDevice());
			if (!device)
				return false;
			const auto  t = g_noise.get();
			const auto  vs = File("Bake_vs.cso"), ps = File("Bake_ps.cso"), sl = File("Bake_slope.cso");
			const char* why = "ok";
			if (vs.empty() || ps.empty() || sl.empty())
				why = "FAILED: Data\\Shaders\\PCS\\Bake_*.cso not found";
			else if (!MakeTexture(device, t.noise, 2, DXGI_FORMAT_R16G16_UNORM, &g_noiseViews[0]) || !MakeTexture(device, t.points, 4, DXGI_FORMAT_R16G16B16A16_UNORM, &g_noiseViews[1]) || !MakeFern(device, g_fern.get(), &g_noiseViews[2]))
				why = "FAILED: no noise";
			else if (FAILED(device->CreateDeferredContext(0, &g_aside)))
				why = "FAILED: no deferred context";
			else if (!g_painter.Start(device, vs.data(), vs.size(), ps.data(), ps.size(), sl.data(), sl.size(), { g_noiseViews[0], g_noiseViews[1], g_noiseViews[2] }))
				why = "FAILED: the painting shader";
			else if (!g_merger.Start(device, { File("Merge_vs.cso"), File("Merge_full.cso"), File("Merge_copy.cso"), File("Merge_colour.cso"), File("Merge_msn.cso"), File("Merge_tangent.cso"),
						File("Merge_specular.cso"), File("Merge_fur.cso") }))
				why = "FAILED: the merging shaders (Data\\Shaders\\PCS\\Merge_*.cso)";
			g_d3dFailed = !g_painter.Ok();
			TellEnb();
			logger::info("render: painter {}", why);
			return !g_d3dFailed;
		}

		ID3D11DeviceContext* Context()
		{
			auto rd = RE::BSGraphics::Renderer::GetRendererDataSingleton();
			return rd ? reinterpret_cast<ID3D11DeviceContext*>(rd->context) : nullptr;
		}

		struct SetupGeometryHook
		{
			static void thunk(RE::BSShader* a_this, RE::BSRenderPass* a_pass, std::uint32_t a_flags)
			{
				func(a_this, a_pass, a_flags);

				const auto now = std::chrono::steady_clock::now();
				if (now - g_lastRefresh > 1s) {
					g_lastRefresh = now;
					if (g_refreshTask)
						if (auto tasks = SKSE::GetTaskInterface())
							tasks->AddTask(g_refreshTask);
				}

				auto ctx = Context();
				if (!ctx)
					return;
				if (g_some.load(std::memory_order_acquire)) {  // freshly painted skins: once
					std::vector<ComPtr<ID3D11CommandList>> due;
					{
						std::scoped_lock l(g_lock);
						due.swap(g_due);
						g_some.store(false, std::memory_order_release);
					}
					for (auto& list : due)
						ctx->ExecuteCommandList(list.Get(), TRUE);
				}
				g_allDraws.fetch_add(1, std::memory_order_relaxed);
				// ENB edition: no code of ours in the shader. A skin with scars is drawn with its own textures' copies, the scars in them: they
				// go into the renderer's record of what is bound (t0 the colour, t1 the normal, t2 a model-space body's specular map; a tattoo
				// has its colour only), which binds them before the draw. Any other
				// draw that finds ours there gets the skin's own back: two people of one race share one texture
				auto& state = RE::BSGraphics::RendererShadowState::GetSingleton()->GetRuntimeData();
				const auto slot = [&](int a_s) -> ID3D11ShaderResourceView*& { return reinterpret_cast<ID3D11ShaderResourceView*&>(state.PSTexture[a_s]); };
				const Merge::Merged* merged = nullptr;
				if (a_pass && a_pass->geometry)
					if (auto snap = g_snapshot.load(std::memory_order_acquire); snap && !snap->map.empty())
						if (auto it = snap->map.find(a_pass->geometry); it != snap->map.end() && it->second.merged)
							merged = it->second.merged.get();
				for (int s = 0; s < 3; ++s) {
					auto&      bound = slot(s);
					auto&      sw = g_swap[s];
					const auto ours = merged ? (s == 0 ? merged->colour.from.Get() : s == 1 ? merged->normal.from.Get() : merged->specular.from.Get()) : nullptr;
					if (ours) {
						if (!(sw.ours && bound == sw.ours))
							sw.own = bound;  // the skin's own, as the game set it for this draw
						g_slotSeen[s].fetch_add(1, std::memory_order_relaxed);
						if (sw.own == merged->source[s])
							g_slotOwn[s].fetch_add(1, std::memory_order_relaxed);
						if (bound != ours) {
							bound = ours;
							state.PSResourceModifiedBits |= 1u << s;
						}
						sw.ours = ours;
					} else if (sw.ours) {
						if (bound == sw.ours) {
							bound = sw.own;
							state.PSResourceModifiedBits |= 1u << s;
						}
						sw = {};
					}
				}
				if (merged)
					g_markedDraws.fetch_add(1, std::memory_order_relaxed);
			}
			static inline REL::Relocation<decltype(thunk)> func;
		};
	}

	void Publish(std::shared_ptr<const Snapshot> a_snapshot) { g_snapshot.store(std::move(a_snapshot), std::memory_order_release); }

	bool Paint(const Skin::Mesh& a_mesh, std::shared_ptr<Bake::Geometry>& io_loaded, const Bake::Data& a_data, int a_most, float a_fine, std::shared_ptr<Bake::Target>& io_to, Bake::Area a_where, float* o_share)
	{
		if (!Ready())
			return false;
		if (!io_loaded)
			io_loaded = g_painter.Load(a_mesh);
		if (!io_loaded)
			return false;
		if (const int side = Bake::SideFor(a_mesh, a_fine, a_most); !io_to || io_to->side != side) {
			io_to = g_painter.Make(side);
			a_where = {};
		}
		if (!io_to)
			return false;
		ComPtr<ID3D11CommandList> list;
		if (!g_painter.Paint(g_aside.Get(), *io_loaded, a_data, *io_to, a_where, &a_mesh, o_share)) {
			Failed("a painting", S_OK);
			return false;
		}
		if (const HRESULT hr = g_aside->FinishCommandList(FALSE, &list); FAILED(hr)) {
			Failed("a painting", hr);
			return false;
		}
		std::scoped_lock l(g_lock);
		g_due.push_back(std::move(list));
		g_some.store(true, std::memory_order_release);
		++g_painted;
		return true;
	}

	bool Merge(const std::shared_ptr<Bake::Geometry>& a_g, const std::shared_ptr<Bake::Target>& a_scars, const Merge::Sources& a_s, std::shared_ptr<Merge::Merged>& io)
	{
		if (!Ready() || !g_merger.Ok() || !a_g || !a_scars)
			return false;
		// the one drawn now stays whole until the next snapshot: a new one when any of its copies would be made again (other sizes, a
		// specular map more or less, a skin made a tattoo)
		const auto same = [&](const Merge::Copy& a_c, ID3D11ShaderResourceView* a_v, bool a_one) {
			UINT        w = 0, h = 0;
			DXGI_FORMAT f{};
			float       lod = 0;
			if (!a_v)
				return !a_c.texture;
			return Merge::Plan(a_v, a_s.most, a_one, w, h, f, lod) && a_c.texture && a_c.width == w && a_c.height == h && a_c.format == f;
		};
		const bool tattoo = a_s.kind == Merge::Kind::kOverlay;
		auto       to = io;
		if (!to || !same(to->colour, a_s.colour, false) || !same(to->normal, tattoo ? nullptr : a_s.normal, false) ||
			!same(to->specular, !tattoo && a_s.modelSpace ? a_s.specular : nullptr, true))
			to = std::make_shared<Merge::Merged>();
		ComPtr<ID3D11CommandList> list;
		if (!g_merger.Run(g_aside.Get(), *a_g, *a_scars, a_s, *to)) {
			Failed("a merging", S_OK);
			return false;
		}
		if (const HRESULT hr = g_aside->FinishCommandList(FALSE, &list); FAILED(hr)) {
			Failed("a merging", hr);
			return false;
		}
		to->source[0] = a_s.colour;
		to->source[1] = tattoo ? nullptr : a_s.normal;
		to->source[2] = !tattoo && a_s.modelSpace ? a_s.specular : nullptr;
		{
			std::scoped_lock l(g_lock);
			g_due.push_back(std::move(list));
			g_some.store(true, std::memory_order_release);
		}
		io = std::move(to);
		return true;
	}

	void SetRefreshTask(void (*a_task)()) { g_refreshTask = a_task; }

	void InstallHooks()
	{
		g_noise = std::async(std::launch::async, []() { return Noise::Make(); });
		g_fern = std::async(std::launch::async, []() { return Fern::Make(); });
		REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_BSLightingShader[0] };
		SetupGeometryHook::func = vtbl.write_vfunc(0x6, SetupGeometryHook::thunk);
		logger::info("render: BSLightingShader::SetupGeometry hooked");
	}

	void LogStats()
	{
		logger::info("render: draws with marks {} of {}, skins painted {}", g_markedDraws.exchange(0), g_allDraws.exchange(0), g_painted.exchange(0));
		// ENB edition 0.2.0: where ours went in, the game had put the skin's own texture (colour t0, normal t1, specular t2): if not, the
		// slots are not those, and what is drawn is wrong
		std::uint64_t seen[3], own[3];
		for (int s = 0; s < 3; ++s) {
			seen[s] = g_slotSeen[s].exchange(0);
			own[s] = g_slotOwn[s].exchange(0);
		}
		if (seen[0])
			logger::info("enb: textures swapped: colour {} ({} were the skin's own), normal {} ({}), specular {} ({})", seen[0], own[0], seen[1], own[1], seen[2], own[2]);
	}
}
