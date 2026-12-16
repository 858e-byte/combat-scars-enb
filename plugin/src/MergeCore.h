// Procedural Combat Scars - ENB edition: puts a skin's painted scars into copies of its own colour and normal textures (shaders\PCS\
// Merge.hlsl). Direct3D only, no game code: tools\skin_test can run it.
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Community Shaders reads the scars' textures beside the skin's while drawing; ENB has no such door. So the scars go into the skin's own
// textures: a copy of each, as large as the skin's, with its mips, given to the draw in place of the skin's (Render.cpp).
#pragma once

#include "BakeCore.h"

namespace PCS::Merge
{
	using Bake::ComPtr;

	struct Copy
	{
		ComPtr<ID3D11Texture2D>          texture;
		ComPtr<ID3D11RenderTargetView>   to;
		ComPtr<ID3D11ShaderResourceView> from;
		UINT                             width = 0, height = 0;
	};
	struct Merged
	{
		Copy colour, normal;
	};

	inline bool SizeOf(ID3D11ShaderResourceView* a_view, UINT& o_w, UINT& o_h)
	{
		if (!a_view)
			return false;
		ComPtr<ID3D11Resource> r;
		a_view->GetResource(&r);
		ComPtr<ID3D11Texture2D> t;
		if (!r || FAILED(r.As(&t)))
			return false;
		D3D11_TEXTURE2D_DESC d{};
		t->GetDesc(&d);
		o_w = d.Width;
		o_h = d.Height;
		return o_w && o_h && o_w <= 8192 && o_h <= 8192;
	}

	class Merger
	{
	public:
		struct Code
		{
			std::vector<char> vs, full, copy, colour, msn, tangent;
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
			_ok = vs(a_c.vs, _vs) && vs(a_c.full, _full) && ps(a_c.copy, _copy) && ps(a_c.colour, _colour) && ps(a_c.msn, _msn) && ps(a_c.tangent, _tangent) &&
			      SUCCEEDED(a_device->CreateInputLayout(e, 3, a_c.vs.data(), a_c.vs.size(), &_layout)) && SUCCEEDED(a_device->CreateSamplerState(&s, &_sampler)) &&
			      SUCCEEDED(a_device->CreateRasterizerState(&r, &_raster)) && SUCCEEDED(a_device->CreateDepthStencilState(&d, &_depth)) && SUCCEEDED(a_device->CreateBlendState(&b, &_blend)) &&
			      SUCCEEDED(a_device->CreateBuffer(&c, nullptr, &_moved));
			return _ok;
		}
		bool Ok() const { return _ok; }

		// the skin's colour and normal (as the game holds them) with the scars of a_scars, into io (made or remade to their sizes)
		bool Run(ID3D11DeviceContext* a_ctx, const Bake::Geometry& a_g, const Bake::Target& a_scars, ID3D11ShaderResourceView* a_colour, ID3D11ShaderResourceView* a_normal, bool a_modelSpace,
			Merged& io) const
		{
			if (!_ok || !a_colour || !a_normal)
				return false;
			UINT cw = 0, ch = 0, nw = 0, nh = 0;
			if (!SizeOf(a_colour, cw, ch) || !SizeOf(a_normal, nw, nh) || !Fit(io.colour, cw, ch) || !Fit(io.normal, nw, nh))
				return false;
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
			ID3D11ShaderResourceView* scars[3]{ a_scars.from[0].Get(), a_scars.from[1].Get(), a_scars.from[2].Get() };
			const bool                done = Pass(a_ctx, a_g, io.colour, a_colour, a_colour, a_normal, scars, _colour.Get()) &&
			                  Pass(a_ctx, a_g, io.normal, a_normal, a_colour, a_normal, scars, a_modelSpace ? _msn.Get() : _tangent.Get());
			ID3D11ShaderResourceView* none[3]{};
			a_ctx->PSSetShaderResources(0, 2, none);
			a_ctx->PSSetShaderResources(122, 3, none);
			ID3D11RenderTargetView* no = nullptr;
			a_ctx->OMSetRenderTargets(1, &no, nullptr);
			if (done) {
				a_ctx->GenerateMips(io.colour.from.Get());
				a_ctx->GenerateMips(io.normal.from.Get());
			}
			return done;
		}

	private:
		bool Fit(Copy& io, UINT a_w, UINT a_h) const
		{
			if (io.texture && io.width == a_w && io.height == a_h)
				return true;
			io = {};
			D3D11_TEXTURE2D_DESC d{};
			d.Width = a_w;
			d.Height = a_h;
			d.MipLevels = 0;
			d.ArraySize = 1;
			d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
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
			return true;
		}

		bool Move(ID3D11DeviceContext* a_ctx, float a_x, float a_y) const
		{
			D3D11_MAPPED_SUBRESOURCE ms{};
			if (FAILED(a_ctx->Map(_moved.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &ms)))
				return false;
			const float c[4]{ a_x, a_y, 0, 0 };
			std::memcpy(ms.pData, c, sizeof(c));
			a_ctx->Unmap(_moved.Get(), 0);
			return true;
		}

		// one texture: all of it as it is, then the skin's triangles with the scars, a little aside first (the edges of the skin are
		// painted past, or a wound across a seam would show a line of bare skin), in place last
		bool Pass(ID3D11DeviceContext* a_ctx, const Bake::Geometry& a_g, const Copy& a_to, ID3D11ShaderResourceView* a_source, ID3D11ShaderResourceView* a_colour, ID3D11ShaderResourceView* a_normal,
			ID3D11ShaderResourceView* const (&a_scars)[3], ID3D11PixelShader* a_ps) const
		{
			a_ctx->OMSetRenderTargets(1, a_to.to.GetAddressOf(), nullptr);
			const D3D11_VIEWPORT view{ 0, 0, static_cast<float>(a_to.width), static_cast<float>(a_to.height), 0, 1 };
			a_ctx->RSSetViewports(1, &view);
			ID3D11ShaderResourceView* nothing[3]{};
			a_ctx->PSSetShaderResources(122, 3, nothing);
			a_ctx->PSSetShaderResources(0, 1, &a_source);
			a_ctx->VSSetShader(_full.Get(), nullptr, 0);
			a_ctx->PSSetShader(_copy.Get(), nullptr, 0);
			a_ctx->Draw(3, 0);
			ID3D11ShaderResourceView* skin[2]{ a_colour, a_normal };
			a_ctx->PSSetShaderResources(0, 2, skin);
			a_ctx->PSSetShaderResources(122, 3, a_scars);
			a_ctx->VSSetShader(_vs.Get(), nullptr, 0);
			a_ctx->PSSetShader(a_ps, nullptr, 0);
			constexpr float aside[5][2]{ { -1.5f, -1.5f }, { 1.5f, -1.5f }, { -1.5f, 1.5f }, { 1.5f, 1.5f }, { 0, 0 } };
			for (auto& a : aside) {
				if (!Move(a_ctx, a[0] * 2 / a_to.width, a[1] * 2 / a_to.height))
					return false;
				a_ctx->DrawIndexed(a_g.count, 0, 0);
			}
			return true;
		}

		ComPtr<ID3D11Device>            _device;
		ComPtr<ID3D11VertexShader>      _vs, _full;
		ComPtr<ID3D11PixelShader>       _copy, _colour, _msn, _tangent;
		ComPtr<ID3D11InputLayout>       _layout;
		ComPtr<ID3D11SamplerState>      _sampler;
		ComPtr<ID3D11RasterizerState>   _raster;
		ComPtr<ID3D11DepthStencilState> _depth;
		ComPtr<ID3D11BlendState>        _blend;
		ComPtr<ID3D11Buffer>            _moved;
		bool                            _ok = false;
	};
}
