// Procedural Combat Scars - ENB edition: puts a skin's painted scars into copies of its own colour and normal textures (shaders\PCS\
// Merge.hlsl). Direct3D only, no game code: tools\skin_test can run it.
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Community Shaders reads the scars' textures beside the skin's while drawing; ENB has no such door. So the scars go into the skin's own
// textures: a copy of each, as large as the skin's, with its mips, given to the draw in place of the skin's (Render.cpp).
#pragma once

#include "BakeCore.h"

#include <atomic>

namespace PCS::Merge
{
	using Bake::ComPtr;

	struct Copy
	{
		ComPtr<ID3D11Texture2D>          texture;
		ComPtr<ID3D11RenderTargetView>   to;
		ComPtr<ID3D11ShaderResourceView> from;
		UINT                             width = 0, height = 0;
		DXGI_FORMAT                      format = DXGI_FORMAT_UNKNOWN;
		std::size_t Bytes() const { return texture ? static_cast<std::size_t>(width) * height * (format == DXGI_FORMAT_R8_UNORM ? 1 : 4) * 4 / 3 : 0; }  // with its mips
	};
	struct Merged
	{
		Copy colour, normal, specular;  // 0.2.0: specular, a model-space body's (t2); a tattoo has its colour only
		const void* source[3]{};        // what they were made from (Render.cpp checks that the game bound these where ours go)
		// 0.3.0: drawn some frames after they are made: until then the ones they replace are shown, or the skin's own
		std::atomic<bool>             ready{ true };
		std::shared_ptr<const Merged> before;
		int                           skipped = 0;  // 0.3.2: mergings left out in a row, a later one being asked already
		std::size_t Bytes() const { return colour.Bytes() + normal.Bytes() + specular.Bytes(); }
	};

	// 0.2.0: what is merged. A skin; a fur shell over one (laid out as it, its own textures: the coat opens along the wound); a tattoo
	// over one (RaceMenu's overlays: its colour only, the ink taken out of the wound)
	enum class Kind
	{
		kSkin,
		kFur,
		kOverlay
	};
	struct Sources
	{
		ID3D11ShaderResourceView* colour = nullptr;
		ID3D11ShaderResourceView* normal = nullptr;
		ID3D11ShaderResourceView* specular = nullptr;  // a model-space body's specular map, or none
		bool                      modelSpace = false;
		Kind                      kind = Kind::kSkin;
		UINT                      most = 8192;  // the copies' side at most: another's are smaller (video memory), read from a mip of the skin's
	};

	inline bool DescOf(ID3D11ShaderResourceView* a_view, D3D11_TEXTURE2D_DESC& o_d)
	{
		if (!a_view)
			return false;
		ComPtr<ID3D11Resource> r;
		a_view->GetResource(&r);
		ComPtr<ID3D11Texture2D> t;
		if (!r || FAILED(r.As(&t)))
			return false;
		t->GetDesc(&o_d);
		return o_d.Width && o_d.Height && o_d.Width <= 8192 && o_d.Height <= 8192;
	}
	inline bool SizeOf(ID3D11ShaderResourceView* a_view, UINT& o_w, UINT& o_h)
	{
		D3D11_TEXTURE2D_DESC d{};
		if (!DescOf(a_view, d))
			return false;
		o_w = d.Width;
		o_h = d.Height;
		return true;
	}
	// the copy's size and format for a skin's texture, and the mip of the skin's to read for it
	inline bool Plan(ID3D11ShaderResourceView* a_view, UINT a_most, bool a_oneChannel, UINT& o_w, UINT& o_h, DXGI_FORMAT& o_f, float& o_lod)
	{
		D3D11_TEXTURE2D_DESC d{};
		if (!DescOf(a_view, d))
			return false;
		o_w = d.Width;
		o_h = d.Height;
		o_lod = 0;
		while ((std::max)(o_w, o_h) > (std::max)(a_most, 64u)) {
			o_w = (std::max)(o_w / 2, 1u);
			o_h = (std::max)(o_h / 2, 1u);
			o_lod += 1;
		}
		o_lod = (std::min)(o_lod, d.MipLevels > 1 ? static_cast<float>(d.MipLevels - 1) : 0.0f);
		const auto srgb = [](DXGI_FORMAT f) {
			return f == DXGI_FORMAT_BC1_UNORM_SRGB || f == DXGI_FORMAT_BC2_UNORM_SRGB || f == DXGI_FORMAT_BC3_UNORM_SRGB || f == DXGI_FORMAT_BC7_UNORM_SRGB ||
			       f == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || f == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB || f == DXGI_FORMAT_B8G8R8X8_UNORM_SRGB;
		};
		const bool one = d.Format == DXGI_FORMAT_BC4_UNORM || d.Format == DXGI_FORMAT_BC4_TYPELESS || d.Format == DXGI_FORMAT_R8_UNORM;
		o_f = a_oneChannel && one ? DXGI_FORMAT_R8_UNORM : srgb(d.Format) ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM;  // as the game reads it
		return true;
	}

	class Merger
	{
	public:
		struct Code
		{
			std::vector<char> vs, full, copy, colour, msn, tangent, specular, fur;
		};
		bool Start(ID3D11Device* a_device, const Code& a_c)
		{
			_device = a_device;
			const D3D11_INPUT_ELEMENT_DESC e[]{ { "P", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 }, { "T", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
				{ "N", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 20, D3D11_INPUT_PER_VERTEX_DATA, 0 } };
			D3D11_SAMPLER_DESC s{};
			s.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
			s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
			s.MaxLOD = D3D11_FLOAT32_MAX;
			D3D11_RASTERIZER_DESC r{};
			r.FillMode = D3D11_FILL_SOLID;
			r.CullMode = D3D11_CULL_NONE;
			D3D11_DEPTH_STENCIL_DESC d{};  // no depth, no stencil
			D3D11_BLEND_DESC         b{};
			for (auto& t : b.RenderTarget)
				t.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
			const D3D11_BUFFER_DESC c{ 16, D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0 };
			const auto              ps = [&](const std::vector<char>& a_b, ComPtr<ID3D11PixelShader>& o) { return !a_b.empty() && SUCCEEDED(a_device->CreatePixelShader(a_b.data(), a_b.size(), nullptr, &o)); };
			const auto              vs = [&](const std::vector<char>& a_b, ComPtr<ID3D11VertexShader>& o) { return !a_b.empty() && SUCCEEDED(a_device->CreateVertexShader(a_b.data(), a_b.size(), nullptr, &o)); };
			_ok = vs(a_c.vs, _vs) && vs(a_c.full, _full) && ps(a_c.copy, _copy) && ps(a_c.colour, _colour) && ps(a_c.msn, _msn) && ps(a_c.tangent, _tangent) && ps(a_c.specular, _specular) && ps(a_c.fur, _fur) &&
			      SUCCEEDED(a_device->CreateInputLayout(e, 3, a_c.vs.data(), a_c.vs.size(), &_layout)) && SUCCEEDED(a_device->CreateSamplerState(&s, &_sampler)) &&
			      SUCCEEDED(a_device->CreateRasterizerState(&r, &_raster)) && SUCCEEDED(a_device->CreateDepthStencilState(&d, &_depth)) && SUCCEEDED(a_device->CreateBlendState(&b, &_blend)) &&
			      SUCCEEDED(a_device->CreateBuffer(&c, nullptr, &_moved));
			return _ok;
		}
		bool Ok() const { return _ok; }

		// a skin's colour and normal (as the game holds them; and its specular map) with the scars of a_scars, into io (made or remade to
		// their sizes). 0.2.2: in two steps, as the plugin does it: Prepare (the copies made, on any thread: the device only), then Draw
		// (on the context that draws)
		bool Run(ID3D11DeviceContext* a_ctx, const Bake::Geometry& a_g, const Bake::Target& a_scars, const Sources& a_s, Merged& io) const
		{
			return Prepare(a_s, io) && Draw(a_ctx, a_g, a_scars, a_s, io);
		}

		bool Prepare(const Sources& a_s, Merged& io) const
		{
			const bool tattoo = a_s.kind == Kind::kOverlay;
			if (!_ok || !a_s.colour || (!tattoo && !a_s.normal))
				return false;
			if (tattoo)
				io.normal = {};
			if (tattoo || !a_s.modelSpace || !a_s.specular)
				io.specular = {};
			for (auto& o : Plans(a_s, io)) {
				UINT        w = 0, h = 0;
				DXGI_FORMAT f{};
				float       lod = 0;
				if (!Plan(o.source, a_s.most, o.to == &io.specular, w, h, f, lod) || !Fit(const_cast<Copy&>(*o.to), w, h, f))
					return false;
			}
			return true;
		}

		bool Draw(ID3D11DeviceContext* a_ctx, const Bake::Geometry& a_g, const Bake::Target& a_scars, const Sources& a_s, const Merged& io) const
		{
			const bool tattoo = a_s.kind == Kind::kOverlay;
			if (!_ok || !a_s.colour || (!tattoo && !a_s.normal))
				return false;
			auto all = Plans(a_s, io);
			for (auto& o : all) {
				UINT        w = 0, h = 0;
				DXGI_FORMAT f{};
				if (!Plan(o.source, a_s.most, o.to == &io.specular, w, h, f, o.lod) || !o.to->texture || o.to->width != w || o.to->height != h)
					return false;  // its skin changed meanwhile: the next pass makes it again
			}
			a_ctx->OMSetBlendState(_blend.Get(), nullptr, 0xFFFFFFFF);
			a_ctx->OMSetDepthStencilState(_depth.Get(), 0);
			a_ctx->RSSetState(_raster.Get());
			a_ctx->IASetInputLayout(_layout.Get());
			a_ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
			const UINT stride = 32, off = 0;
			a_ctx->IASetVertexBuffers(0, 1, a_g.vertices.GetAddressOf(), &stride, &off);
			a_ctx->IASetIndexBuffer(a_g.indices.Get(), DXGI_FORMAT_R16_UINT, 0);
			a_ctx->GSSetShader(nullptr, nullptr, 0);
			a_ctx->HSSetShader(nullptr, nullptr, 0);
			a_ctx->DSSetShader(nullptr, nullptr, 0);
			a_ctx->VSSetConstantBuffers(0, 1, _moved.GetAddressOf());
			a_ctx->PSSetConstantBuffers(0, 1, _moved.GetAddressOf());
			a_ctx->PSSetSamplers(0, 1, _sampler.GetAddressOf());
			// a tattoo gets the first alone, as in Community Shaders: no form, the ink only taken out of the wound
			ID3D11ShaderResourceView* scars[3]{ a_scars.from[0].Get(), tattoo ? nullptr : a_scars.from[1].Get(), tattoo ? nullptr : a_scars.from[2].Get() };
			ID3D11ShaderResourceView* skin[3]{ a_s.colour, a_s.normal ? a_s.normal : a_s.colour, a_s.specular ? a_s.specular : a_s.colour };
			bool                      done = true;
			for (auto& o : all)
				done = done && Pass(a_ctx, a_g, *o.to, o.source, skin, scars, o.ps, o.lod);
			ID3D11ShaderResourceView* none[3]{};
			a_ctx->PSSetShaderResources(0, 3, none);
			a_ctx->PSSetShaderResources(122, 3, none);
			ID3D11RenderTargetView* no = nullptr;
			a_ctx->OMSetRenderTargets(1, &no, nullptr);
			if (done)
				for (auto& o : all)
					a_ctx->GenerateMips(o.to->from.Get());
			return done;
		}

	private:
		struct One
		{
			const Copy*               to;
			ID3D11ShaderResourceView* source;
			ID3D11PixelShader*        ps;
			float                     lod = 0;
		};
		// what is merged, and with which shader: the colour; a skin's normal; a model-space body's specular map
		std::vector<One> Plans(const Sources& a_s, const Merged& io) const
		{
			const bool       tattoo = a_s.kind == Kind::kOverlay;
			std::vector<One> all{ { &io.colour, a_s.colour, a_s.kind == Kind::kFur ? _fur.Get() : _colour.Get() } };
			if (!tattoo)
				all.push_back({ &io.normal, a_s.normal, a_s.modelSpace ? _msn.Get() : _tangent.Get() });
			if (!tattoo && a_s.modelSpace && a_s.specular)
				all.push_back({ &io.specular, a_s.specular, _specular.Get() });
			return all;
		}

		bool Fit(Copy& io, UINT a_w, UINT a_h, DXGI_FORMAT a_f) const
		{
			if (io.texture && io.width == a_w && io.height == a_h && io.format == a_f)
				return true;
			io = {};
			D3D11_TEXTURE2D_DESC d{};
			d.Width = a_w;
			d.Height = a_h;
			d.MipLevels = 0;
			d.ArraySize = 1;
			d.Format = a_f;
			d.SampleDesc.Count = 1;
			d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
			d.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
			D3D11_RENDER_TARGET_VIEW_DESC v{};
			v.Format = d.Format;
			v.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
			if (FAILED(_device->CreateTexture2D(&d, nullptr, &io.texture)) || FAILED(_device->CreateRenderTargetView(io.texture.Get(), &v, &io.to)) ||
				FAILED(_device->CreateShaderResourceView(io.texture.Get(), nullptr, &io.from))) {
				io = {};
				return false;
			}
			io.width = a_w;
			io.height = a_h;
			io.format = a_f;
			return true;
		}

		bool Move(ID3D11DeviceContext* a_ctx, float a_x, float a_y, float a_lod) const
		{
			D3D11_MAPPED_SUBRESOURCE ms{};
			if (FAILED(a_ctx->Map(_moved.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &ms)))
				return false;
			const float c[4]{ a_x, a_y, a_lod, 0 };
			std::memcpy(ms.pData, c, sizeof(c));
			a_ctx->Unmap(_moved.Get(), 0);
			return true;
		}

		// one texture: all of it as it is, then the skin's triangles with the scars, a little aside first (the edges of the skin are
		// painted past, or a wound across a seam would show a line of bare skin), in place last
		bool Pass(ID3D11DeviceContext* a_ctx, const Bake::Geometry& a_g, const Copy& a_to, ID3D11ShaderResourceView* a_source, ID3D11ShaderResourceView* const (&a_skin)[3],
			ID3D11ShaderResourceView* const (&a_scars)[3], ID3D11PixelShader* a_ps, float a_lod) const
		{
			a_ctx->OMSetRenderTargets(1, a_to.to.GetAddressOf(), nullptr);
			const D3D11_VIEWPORT view{ 0, 0, static_cast<float>(a_to.width), static_cast<float>(a_to.height), 0, 1 };
			a_ctx->RSSetViewports(1, &view);
			ID3D11ShaderResourceView* nothing[3]{};
			a_ctx->PSSetShaderResources(122, 3, nothing);
			a_ctx->PSSetShaderResources(0, 1, &a_source);
			if (!Move(a_ctx, 0, 0, a_lod))
				return false;
			a_ctx->VSSetShader(_full.Get(), nullptr, 0);
			a_ctx->PSSetShader(_copy.Get(), nullptr, 0);
			a_ctx->Draw(3, 0);
			a_ctx->PSSetShaderResources(0, 3, a_skin);
			a_ctx->PSSetShaderResources(122, 3, a_scars);
			a_ctx->VSSetShader(_vs.Get(), nullptr, 0);
			a_ctx->PSSetShader(a_ps, nullptr, 0);
			constexpr float aside[5][2]{ { -1.5f, -1.5f }, { 1.5f, -1.5f }, { -1.5f, 1.5f }, { 1.5f, 1.5f }, { 0, 0 } };
			for (auto& a : aside) {
				if (!Move(a_ctx, a[0] * 2 / a_to.width, a[1] * 2 / a_to.height, a_lod))
					return false;
				a_ctx->DrawIndexed(a_g.count, 0, 0);
			}
			return true;
		}

		ComPtr<ID3D11Device>            _device;
		ComPtr<ID3D11VertexShader>      _vs, _full;
		ComPtr<ID3D11PixelShader>       _copy, _colour, _msn, _tangent, _specular, _fur;
		ComPtr<ID3D11InputLayout>       _layout;
		ComPtr<ID3D11SamplerState>      _sampler;
		ComPtr<ID3D11RasterizerState>   _raster;
		ComPtr<ID3D11DepthStencilState> _depth;
		ComPtr<ID3D11BlendState>        _blend;
		ComPtr<ID3D11Buffer>            _moved;
		bool                            _ok = false;
	};
}
