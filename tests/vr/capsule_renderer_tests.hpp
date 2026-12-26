#pragma once
#include "component/vr/capsule_renderer.hpp"

template<class Check> void capsule_renderer_tests(ID3D11Device* device, ID3D11DeviceContext* context, Check check)
{
	using namespace vr::capsules;
	using Microsoft::WRL::ComPtr;
	constexpr unsigned size = 32;
	D3D11_TEXTURE2D_DESC desc{};
	desc.Width = desc.Height = size;
	desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
	desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	desc.BindFlags = D3D11_BIND_RENDER_TARGET;
	ComPtr<ID3D11Texture2D> color, readback;
	ComPtr<ID3D11RenderTargetView> target;
	check(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &color)) &&
		SUCCEEDED(device->CreateRenderTargetView(color.Get(), nullptr, &target)), "capsule color target");
	desc.BindFlags = 0;
	desc.Usage = D3D11_USAGE_STAGING;
	desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	check(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &readback)), "capsule readback");
	if (!target || !readback) return;

	renderer renderer;
	const matrix identity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
	// Reversed depth: the greater z is nearer.
	const instance far_red{{-.2f, 0, .3f, .2f}, {.2f, 0, .3f, .2f}, {1, 0, 0, .5f}};
	const instance near_blue{{-.2f, 0, .7f, .2f}, {.2f, 0, .7f, .2f}, {0, 0, 1, .5f}};
	const auto draw = [&](std::span<const instance> back, std::span<const instance> front, float opacity)
	{
		const float black[]{0, 0, 0, 1};
		context->ClearRenderTargetView(target.Get(), black);
		check(renderer.render(context, target.Get(), back, front, identity, size, size, opacity), "capsules draw");
	};
	const auto pixel = [&](unsigned x, unsigned y)
	{
		context->CopyResource(readback.Get(), color.Get());
		D3D11_MAPPED_SUBRESOURCE map{};
		std::array<unsigned char, 4> rgba{};
		if (SUCCEEDED(context->Map(readback.Get(), 0, D3D11_MAP_READ, 0, &map)))
		{
			std::memcpy(rgba.data(), static_cast<const std::byte*>(map.pData) + y * map.RowPitch + x * 4, 4);
			context->Unmap(readback.Get(), 0);
		}
		return rgba;
	};
	const D3D11_VIEWPORT before{2, 1, 3, 4, 0, 1};
	context->RSSetViewports(1, &before);
	const std::array both{far_red, near_blue};
	draw({}, both, 1);
	auto center = pixel(size / 2, size / 2);
	check(center[2] > 40 && center[0] == 0, "the nearer capsule hides the one behind it");
	check(pixel(1, 1) == std::array<unsigned char, 4>{0, 0, 0, 255}, "nothing is drawn around the capsules");
	draw({&far_red, 1}, {&near_blue, 1}, 1);
	center = pixel(size / 2, size / 2);
	check(center[2] > 40 && center[0] > 10, "the body stays visible behind the hands");
	const auto full = center[2];
	draw({}, both, .5f);
	center = pixel(size / 2, size / 2);
	check(center[2] > 10 && center[2] < full, "opacity fades the whole figure");
	D3D11_VIEWPORT after{};
	UINT count = 1;
	context->RSGetViewports(&count, &after);
	check(count == 1 && std::memcmp(&before, &after, sizeof(before)) == 0, "capsules restore the native pipeline");
	auto broken = near_blue;
	broken.start[0] = (std::numeric_limits<float>::quiet_NaN)();
	check(!renderer.render(context, target.Get(), {}, {&broken, 1}, identity, size, size, 1), "capsules refuse invalid positions");
}
