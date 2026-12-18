// Procedural Combat Scars - ENB edition: a Direct3D context's state that the painting and the merging change, taken and put back.
// Direct3D only, no game code: tools\skin_test checks it.
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "BakeCore.h"

namespace PCS::Bake
{
	// 0.2.2: all the game's context had that the painting and the merging change, taken before and put back after (the game keeps its
	// own record of what is bound and does not bind again what it thinks is there)
	struct Saved
	{
		ID3D11DeviceContext*               c;
		ComPtr<ID3D11InputLayout>          layout;
		D3D11_PRIMITIVE_TOPOLOGY           topology{};
		ComPtr<ID3D11Buffer>               vb, ib, vscb, pscb;
		UINT                               stride = 0, offset = 0, ibOffset = 0;
		DXGI_FORMAT                        ibFormat{};
		ComPtr<ID3D11VertexShader>         vs;
		ComPtr<ID3D11PixelShader>          ps;
		ComPtr<ID3D11GeometryShader>       gs;
		ComPtr<ID3D11HullShader>           hs;
		ComPtr<ID3D11DomainShader>         ds;
		ComPtr<ID3D11SamplerState>         sampler;
		ComPtr<ID3D11ShaderResourceView>   low[3], high[5];  // t0 to t2, t122 to t126
		ComPtr<ID3D11RenderTargetView>     rt[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT];
		ComPtr<ID3D11DepthStencilView>     dsv;
		ComPtr<ID3D11BlendState>           blend;
		float                              factor[4]{};
		UINT                               mask = 0, ref = 0, viewports = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
		ComPtr<ID3D11DepthStencilState>    depth;
		ComPtr<ID3D11RasterizerState>      raster;
		D3D11_VIEWPORT                     view[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};

		explicit Saved(ID3D11DeviceContext* a_c) : c(a_c)
		{
			c->IAGetInputLayout(&layout);
			c->IAGetPrimitiveTopology(&topology);
			c->IAGetVertexBuffers(0, 1, &vb, &stride, &offset);
			c->IAGetIndexBuffer(&ib, &ibFormat, &ibOffset);
			c->VSGetShader(&vs, nullptr, nullptr);
			c->PSGetShader(&ps, nullptr, nullptr);
			c->GSGetShader(&gs, nullptr, nullptr);
			c->HSGetShader(&hs, nullptr, nullptr);
			c->DSGetShader(&ds, nullptr, nullptr);
			c->VSGetConstantBuffers(0, 1, &vscb);
			c->PSGetConstantBuffers(0, 1, &pscb);
			c->PSGetSamplers(0, 1, &sampler);
			c->PSGetShaderResources(0, 3, reinterpret_cast<ID3D11ShaderResourceView**>(low));
			c->PSGetShaderResources(122, 5, reinterpret_cast<ID3D11ShaderResourceView**>(high));
			c->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, reinterpret_cast<ID3D11RenderTargetView**>(rt), &dsv);
			c->OMGetBlendState(&blend, factor, &mask);
			c->OMGetDepthStencilState(&depth, &ref);
			c->RSGetState(&raster);
			c->RSGetViewports(&viewports, view);
		}
		~Saved()
		{
			c->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, reinterpret_cast<ID3D11RenderTargetView* const*>(rt), dsv.Get());  // ours unbound first
			c->OMSetBlendState(blend.Get(), factor, mask);
			c->OMSetDepthStencilState(depth.Get(), ref);
			c->RSSetState(raster.Get());
			c->RSSetViewports(viewports, view);
			c->IASetInputLayout(layout.Get());
			c->IASetPrimitiveTopology(topology);
			c->IASetVertexBuffers(0, 1, vb.GetAddressOf(), &stride, &offset);
			c->IASetIndexBuffer(ib.Get(), ibFormat, ibOffset);
			c->VSSetShader(vs.Get(), nullptr, 0);
			c->PSSetShader(ps.Get(), nullptr, 0);
			c->GSSetShader(gs.Get(), nullptr, 0);
			c->HSSetShader(hs.Get(), nullptr, 0);
			c->DSSetShader(ds.Get(), nullptr, 0);
			c->VSSetConstantBuffers(0, 1, vscb.GetAddressOf());
			c->PSSetConstantBuffers(0, 1, pscb.GetAddressOf());
			c->PSSetSamplers(0, 1, sampler.GetAddressOf());
			c->PSSetShaderResources(0, 3, reinterpret_cast<ID3D11ShaderResourceView* const*>(low));
			c->PSSetShaderResources(122, 5, reinterpret_cast<ID3D11ShaderResourceView* const*>(high));
		}
		Saved(const Saved&) = delete;
	};
}
