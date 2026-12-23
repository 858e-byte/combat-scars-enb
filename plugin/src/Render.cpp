// Procedural Combat Scars - per-draw scars for the Lighting shader (texture slot t122)
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// ENB edition 0.2.2: the main thread makes what is needed (textures, buffers: the device only) and queues the drawing; the render thread
// draws it on the game's own context, in BSLightingShader::SetupGeometry, every state it touches put back after. Up to the 0.2.1 it was
// recorded in a deferred context and played with ExecuteCommandList: under ENB (which wraps the game's Direct3D) the game crashed in its
// d3d11.dll when the first scar was painted (a tester's crash log). Then a skin with scars is drawn with copies of its own
// textures, the scars in them, in place of its own (t0 to t2).
//
// ENB edition 0.3.0 (the main mod's 0.9.45, done this edition's way): what is to be drawn is spread over the frames, about 2.5 ms of the card
// each. A skin is painted in place, part by part: what is shown is the copy with the scars merged in, made once the painting is whole. A copy
// just made is shown only when it is done; until then the one it replaces, or the skin's own textures.
#include "Render.h"

#include "FernCore.h"
#include "NoiseCore.h"
#include "SavedCore.h"
#include "Settings.h"

#include <deque>
#include <fstream>
#include <functional>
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
		std::mutex                             g_lock;
		struct Due
		{
			float                                     cost = 0;  // a body of 2048 x 2048 texels, for each mark on it: 1
			std::function<bool(ID3D11DeviceContext*)> run;
			std::shared_ptr<Merge::Merged>            done;      // these copies are whole once this one is run
		};
		std::deque<Due>                        g_due;      // what is to be drawn, in order: the paintings, then the mergings made of them
		constexpr float                        kFrameMs = 2.5f, kPart = 10.0f, kPartMs = 10.0f;  // the card's time a frame, about; the cost of one part, its time at most
		constexpr float                        kMergeCost = 3.0f;               // a copy of 2048 x 2048 (skin_test merge paint: 2.4 to 3.4)
		std::atomic<float>                     g_msPerCost{ 0.15f };            // as this card does it: measured
		double                                 g_waits = 0;                     // under g_lock: the cost of what is in g_due
		std::atomic<double>                    g_asked{ 0.0 };                  // ms, since the start
		float Cost(float a_share, int a_side, int a_marks) { return a_share * static_cast<float>(a_side) * static_cast<float>(a_side) / (2048.0f * 2048.0f) * static_cast<float>(a_marks + 6); }

		std::atomic<bool>  g_wantStep{ false };
		void (*g_stepTask)() = nullptr;
		std::atomic<float> g_spent{ 0.0f };  // the main thread's, ms, since the last frame

		// render thread: how long the card took for what was run in a frame, read some frames later
		class Watch
		{
		public:
			bool Begin(ID3D11DeviceContext* a_ctx)
			{
				auto& r = _r[_at];
				if (r.on)
					return false;
				if (!r.span) {
					// the device the game holds (ENB's own when ENB is there), as for all we make: not the context's GetDevice, which may be another
					auto*                    dev = reinterpret_cast<ID3D11Device*>(RE::BSGraphics::Renderer::GetDevice());
					const D3D11_QUERY_DESC   t{ D3D11_QUERY_TIMESTAMP, 0 }, d{ D3D11_QUERY_TIMESTAMP_DISJOINT, 0 };
					if (!dev || FAILED(dev->CreateQuery(&d, &r.span)) || FAILED(dev->CreateQuery(&t, &r.a)) || FAILED(dev->CreateQuery(&t, &r.b))) {
						r = {};
						return false;
					}
				}
				a_ctx->Begin(r.span.Get());
				a_ctx->End(r.a.Get());
				return true;
			}
			void End(ID3D11DeviceContext* a_ctx, float a_cost)
			{
				auto& r = _r[_at];
				a_ctx->End(r.b.Get());
				a_ctx->End(r.span.Get());
				r.on = true;
				r.cost = a_cost;
				_at = (_at + 1) % _r.size();
			}
			// ms, and the cost it was for; false: none told yet
			bool Read(ID3D11DeviceContext* a_ctx, double& o_ms, float& o_cost)
			{
				for (auto& r : _r) {
					D3D11_QUERY_DATA_TIMESTAMP_DISJOINT j{};
					UINT64                              a = 0, b = 0;
					if (!r.on || a_ctx->GetData(r.span.Get(), &j, sizeof(j), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK || a_ctx->GetData(r.a.Get(), &a, 8, D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK ||
						a_ctx->GetData(r.b.Get(), &b, 8, D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK)
						continue;
					r.on = false;
					if (j.Disjoint || !j.Frequency || b < a)
						continue;
					o_ms = 1000.0 * static_cast<double>(b - a) / static_cast<double>(j.Frequency);
					o_cost = r.cost;
					return true;
				}
				return false;
			}

		private:
			struct One
			{
				ComPtr<ID3D11Query> span, a, b;
				float               cost = 0;
				bool                on = false;
			};
			std::array<One, 8> _r;
			std::size_t        _at = 0;
		};
		Watch g_watch;

		// render thread, once a frame: the hitches, and our share in them, for the log
		struct Frames
		{
			std::chrono::steady_clock::time_point last{}, told{}, line{};
			std::uint32_t                         id = 0;
			double                                usual = 16.0;  // ms a frame
			int                                   n = 0, hitches = 0, ours = 0;
			double                                sum = 0, worst = 0, cpu = 0, cpuMost = 0, gpu = 0, gpuMost = 0;
			float                                 run = 0;  // the cost run in the frame that ends now
		} g_frames;
		std::atomic<bool>                      g_some{ false };
		std::mutex                             g_painting;  // the painter's own textures for each size: made on the main thread, used on the render thread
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

		// 0.2.1: a painting or a merging not done: said (the first ones, then one in a hundred)
		void Failed(const char* a_what, const char* a_why)
		{
			static std::atomic<int> n{ 0 };
			if (const int i = ++n; i <= 8 || i % 100 == 0)
				logger::warn("render: {} not done ({}), {} time(s)", a_what, a_why, i);
		}

		void Queue(std::vector<Due> a_due)  // one after the other, nothing between them
		{
			std::scoped_lock l(g_lock);
			for (auto& d : a_due) {
				g_waits += d.cost;
				g_asked = g_asked.load() + d.cost * g_msPerCost.load();
			}
			std::ranges::move(a_due, std::back_inserter(g_due));
			g_some.store(true, std::memory_order_release);
		}
		void Queue(Due a_due)
		{
			std::vector<Due> one;
			one.push_back(std::move(a_due));
			Queue(std::move(one));
		}

		void OnFrame(ID3D11DeviceContext* a_ctx, std::chrono::steady_clock::time_point a_now)
		{
			auto&        f = g_frames;
			const double ms = std::chrono::duration<double, std::milli>(a_now - f.last).count();
			const double cpu = g_spent.exchange(0.0f);
			const double guess = f.run * g_msPerCost.load();
			const bool   counts = f.last.time_since_epoch().count() && ms < 1500.0;  // else a load, a menu
			f.last = a_now;
			f.run = 0;
			double took = 0;
			float  cost = 0;
			while (g_watch.Read(a_ctx, took, cost)) {
				f.gpu += took;
				f.gpuMost = (std::max)(f.gpuMost, took);
				if (cost > 1.0f)
					g_msPerCost = std::clamp(0.8f * g_msPerCost.load() + 0.2f * static_cast<float>(took) / cost, 0.01f, 20.0f);  // 0.3.2: 3 at most was told too little of a slow card
			}
			f.cpu += cpu;
			f.cpuMost = (std::max)(f.cpuMost, cpu);
			if (counts) {
				++f.n;
				f.sum += ms;
				if (ms > f.usual * 1.8 && ms > f.usual + 12.0) {
					++f.hitches;
					f.worst = (std::max)(f.worst, ms);
					const bool ours = cpu + guess > 0.3 * (ms - f.usual);
					f.ours += ours;
					if (Settings::Get().debugLog && ours && a_now - f.line > 2s) {
						f.line = a_now;
						logger::info("frames: one of {:.0f} ms (usually {:.0f}): ours {:.1f} ms of the processor, about {:.1f} of the graphics card", ms, f.usual, cpu, guess);
					}
				}
				f.usual += (std::min)(ms - f.usual, f.usual) * 0.03;
			}
			if (a_now - f.told > 60s) {
				if (f.n > 100 && Settings::Get().debugLog)
					logger::info("frames: {} in the last minute, {:.1f} ms each; {} hitch(es), the worst {:.0f} ms, {} with a part of ours; ours in all: processor {:.0f} ms (most {:.1f}), graphics card {:.0f} ms (most {:.1f})", f.n, f.sum / f.n,
						f.hitches, f.worst, f.ours, f.cpu, f.cpuMost, f.gpu, f.gpuMost);
				f.told = a_now;
				f.n = f.hitches = f.ours = 0;
				f.sum = f.worst = f.cpu = f.cpuMost = f.gpu = f.gpuMost = 0;
			}
		}

		// render thread, once a frame: what is to be painted and merged, as much as a frame can bear, on the game's context, its state put back
		void RunDue(ID3D11DeviceContext* a_ctx)
		{
			std::vector<Due> now;
			float            cost = 0;
			{
				std::scoped_lock  l(g_lock);
				// many blows: what waits must not grow without end. 0.3.2: a share of the frame, no longer a number of tasks (on a slow card each took
				// longer than the frame, which made more of them wait)
				const float       share = g_due.size() > 60 ? 0.5f : g_due.size() > 12 ? 0.25f : 0.0f;
				const float       most = (std::max)(kFrameMs, share * static_cast<float>((std::min)(g_frames.usual, 200.0))) / g_msPerCost.load();
				while (!g_due.empty() && (now.empty() || cost + g_due.front().cost <= most)) {
					auto d = std::move(g_due.front());
					g_due.pop_front();
					g_waits = g_due.empty() ? 0.0 : (std::max)(0.0, g_waits - d.cost);
					// 0.3.2: the same copies are asked again further on, after other paintings: once is enough (not for ever: shown at the fourth)
					if (d.done && d.done->skipped < 3 && std::ranges::any_of(g_due, [&](const Due& o) { return o.done == d.done; })) {
						++d.done->skipped;
						continue;
					}
					if (d.done)
						d.done->skipped = 0;
					cost += d.cost;
					now.push_back(std::move(d));
				}
				g_some.store(!g_due.empty(), std::memory_order_release);
			}
			std::vector<Merge::Merged*> whole;
			{
				std::scoped_lock  painting(g_painting);
				const Bake::Saved saved(a_ctx);
				const bool        timed = Settings::Get().enbMeasure && g_watch.Begin(a_ctx);
				for (auto& d : now)
					if (d.run(a_ctx) && d.done)
						whole.push_back(d.done.get());
				if (timed)
					g_watch.End(a_ctx, cost);
			}
			g_frames.run += cost;
			std::scoped_lock l(g_lock);
			for (auto* m : whole) {
				m->ready = true;
				m->before.reset();
			}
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
			const auto  vs = File("Bake_vs.cso"), ps = File("Bake_ps.cso"), sl = File("Bake_slope.cso"), as = File("Bake_aside.cso");
			const char* why = "ok";
			if (vs.empty() || ps.empty() || sl.empty() || as.empty())
				why = "FAILED: Data\\Shaders\\PCS\\Bake_*.cso not found";
			else if (!MakeTexture(device, t.noise, 2, DXGI_FORMAT_R16G16_UNORM, &g_noiseViews[0]) || !MakeTexture(device, t.points, 4, DXGI_FORMAT_R16G16B16A16_UNORM, &g_noiseViews[1]) || !MakeFern(device, g_fern.get(), &g_noiseViews[2]))
				why = "FAILED: no noise";
			else if (!g_painter.Start(device, vs.data(), vs.size(), ps.data(), ps.size(), sl.data(), sl.size(), as.data(), as.size(), { g_noiseViews[0], g_noiseViews[1], g_noiseViews[2] }))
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
				auto*      clock = RE::BSGraphics::State::GetSingleton();
				const auto id = clock ? clock->GetFrameCount() : 0u;
				if ((id != g_frames.id && now - g_frames.last > 2ms) || now - g_frames.last > 100ms) {  // a new frame
					g_frames.id = id;
					OnFrame(ctx, now);
					Settings::KeepChanges(now);
					if (g_some.load(std::memory_order_acquire))
						RunDue(ctx);
					if (g_stepTask && g_wantStep.exchange(false))
						if (auto tasks = SKSE::GetTaskInterface())
							tasks->AddTask(g_stepTask);
				}
				g_allDraws.fetch_add(1, std::memory_order_relaxed);
				// ENB edition: no code of ours in the shader. A skin with scars is drawn with its own textures' copies, the scars in them: they
				// go into the renderer's record of what is bound (t0 the colour, t1 the normal, t2 a model-space body's specular map; a tattoo
				// has its colour only), which binds them before the draw. Any other
				// draw that finds ours there gets the skin's own back: two people of one race share one texture
				auto& state = RE::BSGraphics::RendererShadowState::GetSingleton()->GetRuntimeData();
				const auto slot = [&](int a_s) -> ID3D11ShaderResourceView*& { return reinterpret_cast<ID3D11ShaderResourceView*&>(state.PSTexture[a_s]); };
				const Merge::Merged* merged = nullptr;
				const auto           snap = g_snapshot.load(std::memory_order_acquire);  // held to the end: it holds what is drawn
				if (a_pass && a_pass->geometry && snap && !snap->map.empty())
					if (auto it = snap->map.find(a_pass->geometry); it != snap->map.end() && it->second.merged) {
						merged = it->second.merged.get();
						if (!merged->ready)
							merged = merged->before.get();  // the one it replaces, or none: the skin's own
					}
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

	bool Paint(const std::shared_ptr<const Skin::Mesh>& a_mesh, std::shared_ptr<Bake::Geometry>& io_loaded, const Bake::Data& a_data, int a_most, float a_fine, std::shared_ptr<Bake::Target>& io_to,
		Bake::Area a_where, float* o_share)
	{
		if (!Ready() || !a_mesh)
			return false;
		if (!io_loaded)
			io_loaded = g_painter.Load(*a_mesh);
		if (!io_loaded)
			return false;
		if (const int side = Bake::SideFor(io_loaded->perUnit, a_fine, a_most); !io_to || io_to->side != side) {
			std::scoped_lock painting(g_painting);
			io_to = g_painter.Make(side);
			a_where = {};
		}
		if (!io_to)
			return false;
		float share = 1.0f;  // how much of it is painted again (the painter works it out again on the render thread)
		if (!a_where.all && !a_mesh->tris.empty()) {
			std::vector<std::uint8_t> in(a_mesh->pos.size(), 0);
			for (std::size_t v = 0; v < in.size(); ++v)
				in[v] = std::ranges::any_of(a_where.at, [&](const auto& p) { const auto e = a_mesh->pos[v] - p.first; return Skin::Dot(e, e) < (p.second + 2.0f) * (p.second + 2.0f); });
			const auto n = std::ranges::count_if(a_mesh->tris, [&](const auto& t) { return in[t[0]] || in[t[1]] || in[t[2]]; });
			share = static_cast<float>(n) / static_cast<float>(a_mesh->tris.size());
		}
		if (o_share)
			*o_share = share;
		// in parts, over several frames, when it is a lot. All of it on the render thread: buffers made through ENB's device from the main one
		// took tens of ms (a log)
		struct Painting
		{
			std::shared_ptr<Bake::Geometry>   g;
			Bake::Data                        data;
			std::shared_ptr<Bake::Target>     to;
			Bake::Area                        where;
			std::shared_ptr<const Skin::Mesh> mesh;
			Bake::Job                         job;
			bool                              ok = false;
		};
		const float cost = Cost(share, io_to->side, static_cast<int>(a_data[2]));
		const float part = std::clamp(kPartMs / g_msPerCost.load(), 3.0f, kPart);  // 0.3.2: smaller ones on a slow card
		const UINT  parts = static_cast<UINT>(std::clamp(std::ceil(cost / part), 1.0f, 32.0f));
		auto        p = std::make_shared<Painting>(Painting{ io_loaded, a_data, io_to, std::move(a_where), a_mesh, {}, false });
		std::vector<Due> due;
		for (UINT i = 0; i < parts; ++i)
			due.push_back({ cost / static_cast<float>(parts), [p, i, parts](ID3D11DeviceContext* a_ctx) {
							   if (!i)
								   p->ok = g_painter.Begin(*p->g, p->data, p->where, p->mesh.get(), p->job);
							   const UINT count = p->job.count, each = (count / 3 + parts - 1) / parts * 3, at = i * each;
							   if (p->ok && count) {
								   if (at < count)
									   p->ok = g_painter.Main(a_ctx, p->job, *p->to, at, (std::min)(each, count - at));
								   if (i + 1 == parts)
									   p->ok = p->ok && g_painter.Sides(a_ctx, p->job, *p->to) && g_painter.End(a_ctx, p->job, *p->to);
							   }
							   if (!p->ok && i + 1 == parts)
								   Failed("a painting", "drawing refused");
							   return p->ok;
						   },
				nullptr });
		Queue(std::move(due));
		++g_painted;
		return true;
	}

	void Warm() { Ready(); }

	// 0.2.4 (a log: 40 to 77 ms a wound on the face under ENB, 1.4 without): a face is read again for each new wound, and had two
	// new buffers made through ENB's device each time
	bool Reshape(const Skin::Mesh& a_mesh, const std::shared_ptr<Bake::Geometry>& a_loaded)
	{
		if (!a_loaded || a_loaded->corners != a_mesh.pos.size() || a_loaded->count != a_mesh.tris.size() * 3 || a_mesh.uv.size() != a_mesh.pos.size() * 2 || !g_painter.Ok())
			return false;
		Queue({ 0.0f, [g = a_loaded, v = Bake::Painter::Corners(a_mesh)](ID3D11DeviceContext* a_ctx) {
				   a_ctx->UpdateSubresource(g->vertices.Get(), 0, nullptr, v.data(), 0, 0);
				   return true;
			   },
			nullptr });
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
		{
			to = std::make_shared<Merge::Merged>();
			to->ready = false;
			if (io) {
				std::scoped_lock l(g_lock);
				to->before = io->ready ? std::shared_ptr<const Merge::Merged>(io) : io->before;
			}
		}
		if (!g_merger.Prepare(a_s, *to)) {
			Failed("a merging", "its copies not made: video memory?");
			return false;
		}
		to->source[0] = a_s.colour;
		to->source[1] = tattoo ? nullptr : a_s.normal;
		to->source[2] = !tattoo && a_s.modelSpace ? a_s.specular : nullptr;
		// the skin's own textures kept alive until it is drawn
		float cost = 0;
		for (auto* c : { &to->colour, &to->normal, &to->specular })
			cost += kMergeCost * static_cast<float>(c->width) * static_cast<float>(c->height) / (2048.0f * 2048.0f);
		Queue({ cost, [g = a_g, scars = a_scars, src = a_s, m = to, keep = std::array<ComPtr<ID3D11ShaderResourceView>, 3>{ a_s.colour, a_s.normal, a_s.specular }](ID3D11DeviceContext* a_ctx) {
				   const bool ok = g_merger.Draw(a_ctx, *g, *scars, src, *m);
				   if (!ok)
					   Failed("a merging", "drawing refused");
				   return ok;
			   },
			to });
		io = std::move(to);
		return true;
	}

	void SetStepTask(void (*a_task)()) { g_stepTask = a_task; }
	void WantStep() { g_wantStep = true; }
	double WaitingMs()
	{
		std::scoped_lock l(g_lock);
		return g_waits * g_msPerCost.load();
	}
	double AskedMs() { return g_asked.load(); }
	void Spent(double a_ms) { g_spent.fetch_add(static_cast<float>(a_ms)); }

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
