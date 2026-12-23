// Procedural Combat Scars - paints the scars of a skin into its three textures (shaders\PCS\Bake.hlsl). Direct3D only, no game code:
// tools\skin_test draws with this very file.
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "FormsData.h"
#include "Skin.h"

#include <d3d11.h>
#include <wrl/client.h>

#include <atomic>
#include <cstring>
#include <map>
#include <vector>
#include <memory>

namespace PCS::Bake
{
	using Microsoft::WRL::ComPtr;
	inline constexpr std::uint32_t kMost = 256, kFloat4s = 1 + 4 * kMost;  // layout: Field.hlsli
	using Data = std::array<float, 4 * kFloat4s>;
	inline constexpr int kTextures = 3;

	struct Target
	{
		int                              side = 0;
		ComPtr<ID3D11RenderTargetView>   to[kTextures];
		ComPtr<ID3D11ShaderResourceView> from[kTextures];
	};
	struct Geometry
	{
		ComPtr<ID3D11Buffer> vertices, indices;
		UINT                 count = 0, corners = 0;  // indices, vertices
		double               perUnit = 0;    // 0.9.45: texture space for a unit of skin, once: it was worked out at each painting
		float                edge = 0;       // the longest side of a triangle
	};

	inline double PerUnit(const Skin::Mesh& m)
	{
		double skin = 0, flat = 0;
		for (auto& t : m.tris) {
			skin += 0.5 * Skin::Len(Skin::TriNormal(m, t));
			const float *a = &m.uv[2 * t[0]], *b = &m.uv[2 * t[1]], *c = &m.uv[2 * t[2]];
			flat += 0.5 * std::fabs((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]));
		}
		return flat > 1e-9 ? std::sqrt(flat / (std::max)(skin, 1e-9)) : 0.0;
	}
	// the side a skin's textures need for a_fine texels a unit of skin: a fine cut is a third of a unit wide
	inline int SideFor(double a_perUnit, float a_fine, int a_most)
	{
		const double needs = a_perUnit > 0.0 ? a_fine / a_perUnit : 1024.0;
		int          side = 256;
		while (side < a_most && side * 1.25 < needs)
			side *= 2;
		return side;
	}
	inline int SideFor(const Skin::Mesh& m, float a_fine, int a_most) { return SideFor(PerUnit(m), a_fine, a_most); }

	// what is to be painted again: the skin around some places (model units), or all of it
	struct Area
	{
		bool                                        all = true;
		std::vector<std::pair<Skin::V3, float>>     at;  // a place, how far
		void Add(const Area& a)
		{
			all = all || a.all;
			at.insert(at.end(), a.at.begin(), a.at.end());
		}
	};
	// where a mark may show. d: its four float4
	inline Area Around(const float* d)
	{
		const float kind = d[3], half = d[7], deep = d[15];
		const bool  wrapped = d[13] < 0.0f;  // bandaged (Field.hlsli)
		const bool  zone = kind > 4.5f && kind < 20.5f;
		if (zone && half > 12.0f)
			return {};
		if (kind > 28.5f && kind < 30.5f)  // 0.9.14: skin torn off wide, a face torn: its tags hang below it (Ripped.hlsli)
			return { false, { { Skin::V3{ d[0], d[1], d[2] }, half * 1.7f + d[11] * 2.6f + 6.0f } } };
		const float reach = zone ? half * 2.6f + 3.0f : (std::max)(half * 1.7f, kind > 3.5f && kind < 4.5f ? deep * 1.5f : 0.0f) + (std::min)(half, 5.0f) * 2.2f + 4.0f;  // the blood runs down
		// a bandage goes around the limb
		return { false, { { Skin::V3{ d[0], d[1], d[2] }, wrapped ? (std::max)(reach, 18.0f) : reach } } };
	}

	// 0.9.45: one painting, ready to be drawn: whole (Painter::Paint), or in parts over several frames, in this order: Main over all its
	// triangles, Sides, End. The same picture
	struct Job
	{
		ComPtr<ID3D11Buffer>             vertices, indices, slopeIndices;
		UINT                             count = 0, countSlope = 0;
		ComPtr<ID3D11ShaderResourceView> marks;
		int                              nMarks = 0;  // those that reach what is painted
		bool                             all = true;
		float                            share = 1.0f;
	};

	class Painter
	{
	public:
		bool plain = false;  // the test's: as 0.9.44 did (every mark for every texel, the sides worked out in full)
		bool Start(ID3D11Device* a_device, const void* a_vs, std::size_t a_vsSize, const void* a_ps, std::size_t a_psSize, const void* a_slope, std::size_t a_slopeSize,
			const void* a_aside, std::size_t a_asideSize, const std::array<ID3D11ShaderResourceView*, 3>& a_drawn)
		{
			_device = a_device;
			for (int i = 0; i < 3; ++i)
				_drawn[i] = a_drawn[i];
			// 0.9.9: the 120 shapes of Plaies120 (FormsData.h, Forms.hlsli): one float4 a model (first capsule, count, matter, threads),
			// then two a capsule (x0 y0 r0 -, x1 y1 r1 -)
			{
				std::vector<float> f(4 * (Forms::kModels + 2 * Forms::kCapsules), 0.0f);
				for (std::uint32_t m = 0; m < Forms::kModels; ++m) {
					const auto& o = Forms::kAll[m];
					const float v[4]{ static_cast<float>(o.first), static_cast<float>(o.count), static_cast<float>(o.matter), static_cast<float>(o.threadCount) };
					std::memcpy(&f[4 * m], v, sizeof(v));
				}
				for (std::uint32_t c = 0; c < Forms::kCapsules; ++c) {
					const auto& k = Forms::kCapsule[c];
					const float v[8]{ k[0], k[1], k[2], 0, k[3], k[4], k[5], 0 };
					std::memcpy(&f[4 * (Forms::kModels + 2 * c)], v, sizeof(v));
				}
				const D3D11_BUFFER_DESC      bd{ static_cast<UINT>(f.size() * 4), D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0, 0 };
				const D3D11_SUBRESOURCE_DATA sd{ f.data(), 0, 0 };
				ComPtr<ID3D11Buffer>         b;
				D3D11_SHADER_RESOURCE_VIEW_DESC vd{};
				vd.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
				vd.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
				vd.Buffer.NumElements = static_cast<UINT>(f.size() / 4);
				if (FAILED(a_device->CreateBuffer(&bd, &sd, &b)) || FAILED(a_device->CreateShaderResourceView(b.Get(), &vd, &_forms)))
					return _ok = false;
			}
			const D3D11_INPUT_ELEMENT_DESC e[]{ { "P", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 }, { "T", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
				{ "N", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 20, D3D11_INPUT_PER_VERTEX_DATA, 0 } };
			D3D11_SAMPLER_DESC s{};
			s.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
			s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
			s.MaxLOD = D3D11_FLOAT32_MAX;
			D3D11_RASTERIZER_DESC r{};
			r.FillMode = D3D11_FILL_SOLID;
			r.CullMode = D3D11_CULL_NONE;
			// what is painted once is not painted again: the passes a little aside only fill the skin's edges
			D3D11_DEPTH_STENCIL_DESC d{};
			d.StencilEnable = TRUE;
			d.StencilReadMask = d.StencilWriteMask = 0xFF;
			d.FrontFace = { D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_INCR_SAT, D3D11_COMPARISON_EQUAL };
			d.BackFace = d.FrontFace;
			// 0.9.12: in place, two triangles on the same texels (a beast's two flanks share them: mirrored) keep the one with the most of a
			// wound (Bake.hlsl's depth): the first drawn won, and a wound came out in shards
			D3D11_DEPTH_STENCIL_DESC m = d;
			m.DepthEnable = TRUE;
			m.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
			m.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
			m.FrontFace.StencilFunc = m.BackFace.StencilFunc = D3D11_COMPARISON_ALWAYS;
			D3D11_BLEND_DESC         b{};
			for (auto& t : b.RenderTarget)
				t.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
			D3D11_BLEND_DESC         rg{};  // the second pass writes the slope alone
			rg.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN;
			D3D11_BUFFER_DESC c{ 16, D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0 };
			_ok = SUCCEEDED(a_device->CreateVertexShader(a_vs, a_vsSize, nullptr, &_vs)) && SUCCEEDED(a_device->CreatePixelShader(a_ps, a_psSize, nullptr, &_ps)) &&
			      SUCCEEDED(a_device->CreateInputLayout(e, 3, a_vs, a_vsSize, &_layout)) && SUCCEEDED(a_device->CreateSamplerState(&s, &_sampler)) && SUCCEEDED(a_device->CreateRasterizerState(&r, &_raster)) &&
			      SUCCEEDED(a_device->CreateDepthStencilState(&d, &_depth)) && SUCCEEDED(a_device->CreateBlendState(&b, &_blend)) && SUCCEEDED(a_device->CreateBuffer(&c, nullptr, &_moved)) &&
			      SUCCEEDED(a_device->CreatePixelShader(a_slope, a_slopeSize, nullptr, &_slope)) && SUCCEEDED(a_device->CreatePixelShader(a_aside, a_asideSize, nullptr, &_side)) && SUCCEEDED(a_device->CreateBlendState(&rg, &_rg)) &&
			      SUCCEEDED(a_device->CreateDepthStencilState(&m, &_depthMain));
			return _ok;
		}
		bool Ok() const { return _ok; }

		std::shared_ptr<Target> Make(int a_side)
		{
			auto                 t = std::make_shared<Target>();
			D3D11_TEXTURE2D_DESC d{};
			auto&                done = _done[a_side];  // one for each size, shared: the stencil, and the heights
			if (!done) {
				ComPtr<ID3D11Texture2D>    x, y;
				const D3D11_TEXTURE2D_DESC z{ static_cast<UINT>(a_side), static_cast<UINT>(a_side), 1, 1, DXGI_FORMAT_D24_UNORM_S8_UINT, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_DEPTH_STENCIL, 0, 0 };
				const D3D11_TEXTURE2D_DESC hd{ static_cast<UINT>(a_side), static_cast<UINT>(a_side), 1, 1, DXGI_FORMAT_R16_FLOAT, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE, 0, 0 };
				auto&                      h = _height[a_side];
				if (FAILED(_device->CreateTexture2D(&z, nullptr, &x)) || FAILED(_device->CreateDepthStencilView(x.Get(), nullptr, &done)) || FAILED(_device->CreateTexture2D(&hd, nullptr, &y)) ||
					FAILED(_device->CreateRenderTargetView(y.Get(), nullptr, &h.first)) || FAILED(_device->CreateShaderResourceView(y.Get(), nullptr, &h.second))) {
					done.Reset();
					return nullptr;
				}
			}
			d.Width = d.Height = a_side;
			d.MipLevels = 0;
			d.ArraySize = 1;
			d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
			d.SampleDesc.Count = 1;
			d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
			d.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
			t->side = a_side;
			for (int i = 0; i < kTextures; ++i) {
				ComPtr<ID3D11Texture2D>       x;
				D3D11_RENDER_TARGET_VIEW_DESC v{};
				v.Format = d.Format;
				v.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
				if (FAILED(_device->CreateTexture2D(&d, nullptr, &x)) || FAILED(_device->CreateRenderTargetView(x.Get(), &v, &t->to[i])) || FAILED(_device->CreateShaderResourceView(x.Get(), nullptr, &t->from[i])))
					return nullptr;
			}
			return t;
		}

		// what the vertex buffer holds: place, texture place, normal
		static std::vector<float> Corners(const Skin::Mesh& m)
		{
			std::vector<Skin::V3> n(m.pos.size());
			for (auto& t : m.tris)
				for (auto v : t)
					n[v] = n[v] + Skin::TriNormal(m, t);
			std::vector<float> v;
			v.reserve(m.pos.size() * 8);
			for (std::size_t i = 0; i < m.pos.size(); ++i) {
				const auto u = Skin::Unit(n[i]);
				v.insert(v.end(), { m.pos[i].x, m.pos[i].y, m.pos[i].z, m.uv[2 * i], m.uv[2 * i + 1], u.x, u.y, u.z });
			}
			return v;
		}

		std::shared_ptr<Geometry> Load(const Skin::Mesh& m) const
		{
			if (m.pos.empty() || m.tris.empty() || m.uv.size() != m.pos.size() * 2)
				return nullptr;
			const auto v = Corners(m);
			auto       g = std::make_shared<Geometry>();
			g->count = static_cast<UINT>(m.tris.size() * 3);
			g->corners = static_cast<UINT>(m.pos.size());
			g->perUnit = PerUnit(m);
			for (auto& t : m.tris)
				for (int i = 0; i < 3; ++i)
					g->edge = (std::max)(g->edge, Skin::Len(m.pos[t[i]] - m.pos[t[(i + 1) % 3]]));
			g->vertices = Fixed(v.data(), v.size() * 4, D3D11_BIND_VERTEX_BUFFER, D3D11_USAGE_DEFAULT);
			g->indices = Fixed(m.tris.data(), m.tris.size() * 6, D3D11_BIND_INDEX_BUFFER);
			return g->vertices && g->indices ? g : nullptr;
		}

		// what is to be painted: which triangles, which marks. false: it cannot be. Nothing there: a job of no triangle
		bool Begin(const Geometry& a_g, const Data& a_data, const Area& a_where, const Skin::Mesh* a_mesh, Job& o) const
		{
			if (!_ok)
				return false;
			o = {};
			o.vertices = a_g.vertices;
			o.indices = o.slopeIndices = a_g.indices;
			o.count = o.countSlope = a_g.count;
			o.nMarks = static_cast<int>(a_data[2]);
			const Data* data = &a_data;
			Data        fewer;
			if (!a_where.all && a_mesh) {  // only the triangles around: the heights a little further than the slopes
				o.all = false;
				std::vector<std::uint8_t> in(a_mesh->pos.size(), 0);  // 1: near enough for the heights, 2: for the slopes too
				for (std::size_t v = 0; v < in.size(); ++v)
					for (auto& [at, far_] : a_where.at) {
						const auto  e = a_mesh->pos[v] - at;
						const float d = Skin::Dot(e, e);
						if (d < far_ * far_) {
							in[v] = 2;
							break;
						}
						if (d < (far_ + 2.0f) * (far_ + 2.0f))
							in[v] = 1;
					}
				std::vector<std::array<std::uint16_t, 3>> tris, slopes;
				for (auto& t : a_mesh->tris) {
					const auto most = (std::max)({ in[t[0]], in[t[1]], in[t[2]] });
					if (most)
						tris.push_back(t);
					if (most == 2)
						slopes.push_back(t);
				}
				o.count = static_cast<UINT>(tris.size() * 3);
				o.countSlope = static_cast<UINT>(slopes.size() * 3);
				o.share = static_cast<float>(tris.size()) / static_cast<float>((std::max)(a_mesh->tris.size(), std::size_t{ 1 }));
				if (tris.empty())
					return true;
				o.indices = Fixed(tris.data(), tris.size() * 6, D3D11_BIND_INDEX_BUFFER);
				o.slopeIndices = slopes.empty() ? nullptr : Fixed(slopes.data(), slopes.size() * 6, D3D11_BIND_INDEX_BUFFER);
				if (!o.indices || (o.countSlope && !o.slopeIndices))
					return false;
				// 0.9.45: and only the marks that reach them, with room to spare: every texel asked all of them
				if (!plain) {
					for (auto& t : tris)
						for (auto v : t)
							in[v] |= 4;
					fewer[0] = a_data[0];
					fewer[1] = a_data[1];
					fewer[3] = a_data[3];
					int n = 0;
					for (int i = 0; i < o.nMarks; ++i) {
						const float* d = a_data.data() + 4 * (1 + 4 * i);
						const auto   reach = Around(d);
						bool         there = reach.all;
						for (std::size_t k = 0; k < reach.at.size() && !there; ++k) {
							const auto& [at, far_] = reach.at[k];
							const float r = far_ * 1.25f + 4.0f + a_g.edge;
							for (std::size_t v = 0; v < in.size() && !there; ++v)
								if (in[v] & 4) {
									const auto e = a_mesh->pos[v] - at;
									there = Skin::Dot(e, e) < r * r;
								}
						}
						if (there)
							std::memcpy(fewer.data() + 4 * (1 + 4 * n++), d, 16 * sizeof(float));
					}
					fewer[2] = static_cast<float>(n);
					o.nMarks = n;
					data = &fewer;
				}
			}
			const auto                      b = Fixed(data->data(), sizeof(Data), D3D11_BIND_SHADER_RESOURCE);
			D3D11_SHADER_RESOURCE_VIEW_DESC d{};
			d.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
			d.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
			d.Buffer.NumElements = kFloat4s;
			return b && SUCCEEDED(_device->CreateShaderResourceView(b.Get(), &d, &o.marks));
		}

		// its triangles from a_from on, in place. The first of a job clears what is needed
		bool Main(ID3D11DeviceContext* a_ctx, const Job& a_job, const Target& a_to, UINT a_from, UINT a_n) const
		{
			const auto& height = _height.at(a_to.side);
			const auto& done = _done.at(a_to.side);
			if (!a_from) {
				// nothing: the skin as it is
				constexpr float         none[kTextures + 1][4]{ { 0.5f, 0.5f, 0.5f, 0 }, { 0, 0, 0, 0 }, { 0.5f, 0.5f, 0.6f / 0.9f, 0 }, { 0, 0, 0, 0 } };
				ID3D11RenderTargetView* to[kTextures + 1]{ a_to.to[0].Get(), a_to.to[1].Get(), a_to.to[2].Get(), height.first.Get() };
				if (a_job.all)
					for (int i = 0; i < kTextures + 1; ++i)
						a_ctx->ClearRenderTargetView(to[i], none[i]);
				a_ctx->ClearDepthStencilView(done.Get(), D3D11_CLEAR_STENCIL | D3D11_CLEAR_DEPTH, 1.0f, 0);
			}
			Set(a_ctx, a_job, a_to);
			a_ctx->PSSetShader(_ps.Get(), nullptr, 0);
			a_ctx->OMSetDepthStencilState(_depthMain.Get(), 0);
			const bool ok = Move(a_ctx, a_to, 0);
			if (ok)
				a_ctx->DrawIndexed(a_n, a_from, 0);
			Unset(a_ctx);
			return ok;
		}
		// then a little aside, four ways, where nothing is yet: the skin's edges are painted past, or its seams would show
		bool Sides(ID3D11DeviceContext* a_ctx, const Job& a_job, const Target& a_to) const
		{
			Set(a_ctx, a_job, a_to);
			a_ctx->PSSetShader(plain ? _ps.Get() : _side.Get(), nullptr, 0);
			a_ctx->OMSetDepthStencilState(_depth.Get(), 0);
			for (int i = 1; i < 5; ++i) {
				if (!Move(a_ctx, a_to, i))
					return false;
				a_ctx->DrawIndexed(a_job.count, 0, 0);
			}
			Unset(a_ctx);
			return true;
		}
		// the slopes, from the heights: the form's x and y only; then the smaller sizes
		bool End(ID3D11DeviceContext* a_ctx, const Job& a_job, const Target& a_to) const
		{
			if (a_job.countSlope) {
				const auto& done = _done.at(a_to.side);
				a_ctx->ClearDepthStencilView(done.Get(), D3D11_CLEAR_STENCIL, 0, 0);
				Set(a_ctx, a_job, a_to);
				ID3D11ShaderResourceView* off[5]{};
				a_ctx->PSSetShaderResources(122, 5, off);
				a_ctx->OMSetRenderTargets(1, a_to.to[2].GetAddressOf(), done.Get());
				a_ctx->OMSetBlendState(_rg.Get(), nullptr, 0xFFFFFFFF);
				a_ctx->OMSetDepthStencilState(_depth.Get(), 0);
				a_ctx->IASetIndexBuffer(a_job.slopeIndices.Get(), DXGI_FORMAT_R16_UINT, 0);
				a_ctx->PSSetShader(_slope.Get(), nullptr, 0);
				a_ctx->PSSetShaderResources(0, 1, _height.at(a_to.side).second.GetAddressOf());
				for (int i = 0; i < 5; ++i) {
					if (!Move(a_ctx, a_to, i))
						return false;
					a_ctx->DrawIndexed(a_job.countSlope, 0, 0);
				}
				Unset(a_ctx);
				a_ctx->PSSetShaderResources(0, 1, off);
			}
			for (auto& v : a_to.from)
				a_ctx->GenerateMips(v.Get());
			return true;
		}

		// all of it at once, on any context: the plugin's is a deferred one, run by the game's render thread with its own state put back after
		bool Paint(ID3D11DeviceContext* a_ctx, const Geometry& a_g, const Data& a_data, const Target& a_to, const Area& a_where = {}, const Skin::Mesh* a_mesh = nullptr, float* o_share = nullptr) const
		{
			Job        job;
			const bool ok = Begin(a_g, a_data, a_where, a_mesh, job);
			if (o_share)
				*o_share = job.share;
			return ok && (!job.count || (Main(a_ctx, job, a_to, 0, job.count) && Sides(a_ctx, job, a_to) && End(a_ctx, job, a_to)));
		}

	private:
		void Set(ID3D11DeviceContext* a_ctx, const Job& a_job, const Target& a_to) const
		{
			ID3D11RenderTargetView* to[kTextures + 1]{ a_to.to[0].Get(), a_to.to[1].Get(), a_to.to[2].Get(), _height.at(a_to.side).first.Get() };
			a_ctx->OMSetRenderTargets(kTextures + 1, to, _done.at(a_to.side).Get());
			a_ctx->OMSetBlendState(_blend.Get(), nullptr, 0xFFFFFFFF);
			const D3D11_VIEWPORT view{ 0, 0, static_cast<float>(a_to.side), static_cast<float>(a_to.side), 0, 1 };
			a_ctx->RSSetViewports(1, &view);
			a_ctx->RSSetState(_raster.Get());
			const UINT stride = 32, off = 0;
			a_ctx->IASetInputLayout(_layout.Get());
			a_ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
			a_ctx->IASetVertexBuffers(0, 1, a_job.vertices.GetAddressOf(), &stride, &off);
			a_ctx->IASetIndexBuffer(a_job.indices.Get(), DXGI_FORMAT_R16_UINT, 0);
			a_ctx->VSSetShader(_vs.Get(), nullptr, 0);
			a_ctx->GSSetShader(nullptr, nullptr, 0);
			a_ctx->HSSetShader(nullptr, nullptr, 0);
			a_ctx->DSSetShader(nullptr, nullptr, 0);
			a_ctx->VSSetConstantBuffers(0, 1, _moved.GetAddressOf());
			a_ctx->PSSetConstantBuffers(0, 1, _moved.GetAddressOf());
			a_ctx->PSSetSamplers(0, 1, _sampler.GetAddressOf());
			ID3D11ShaderResourceView* from[5]{ a_job.marks.Get(), _drawn[0].Get(), _drawn[1].Get(), _drawn[2].Get(), _forms.Get() };
			a_ctx->PSSetShaderResources(122, 5, from);
		}
		static void Unset(ID3D11DeviceContext* a_ctx)
		{
			ID3D11RenderTargetView*   no[kTextures + 1]{};
			ID3D11ShaderResourceView* off[5]{};
			a_ctx->OMSetRenderTargets(kTextures + 1, no, nullptr);
			a_ctx->PSSetShaderResources(122, 5, off);
		}
		// in place (0), or a little aside
		bool Move(ID3D11DeviceContext* a_ctx, const Target& a_to, int a_which) const
		{
			constexpr float          aside[5][2]{ { 0, 0 }, { -1.5f, -1.5f }, { 1.5f, -1.5f }, { -1.5f, 1.5f }, { 1.5f, 1.5f } };
			D3D11_MAPPED_SUBRESOURCE ms{};
			if (FAILED(a_ctx->Map(_moved.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &ms)))
				return false;
			const float c[4]{ aside[a_which][0] * 2 / a_to.side, aside[a_which][1] * 2 / a_to.side, static_cast<float>(a_to.side), 0 };
			std::memcpy(ms.pData, c, sizeof(c));
			a_ctx->Unmap(_moved.Get(), 0);
			return true;
		}
		ComPtr<ID3D11Buffer> Fixed(const void* a_data, std::size_t a_n, UINT a_bind, D3D11_USAGE a_usage = D3D11_USAGE_IMMUTABLE) const
		{
			const D3D11_BUFFER_DESC      d{ static_cast<UINT>(a_n), a_usage, a_bind, 0, 0, 0 };
			const D3D11_SUBRESOURCE_DATA s{ a_data, 0, 0 };
			ComPtr<ID3D11Buffer>         b;
			_device->CreateBuffer(&d, &s, &b);
			return b;
		}

		ComPtr<ID3D11Device>             _device;
		ComPtr<ID3D11ShaderResourceView> _drawn[3], _forms;
		ComPtr<ID3D11VertexShader>       _vs;
		ComPtr<ID3D11PixelShader>        _ps, _slope, _side;
		ComPtr<ID3D11InputLayout>        _layout;
		ComPtr<ID3D11SamplerState>       _sampler;
		ComPtr<ID3D11RasterizerState>    _raster;
		ComPtr<ID3D11DepthStencilState>  _depth, _depthMain;
		ComPtr<ID3D11BlendState>         _blend, _rg;
		ComPtr<ID3D11Buffer>             _moved;
		std::map<int, ComPtr<ID3D11DepthStencilView>> _done;
		std::map<int, std::pair<ComPtr<ID3D11RenderTargetView>, ComPtr<ID3D11ShaderResourceView>>> _height;
		bool                             _ok = false;
	};
}
