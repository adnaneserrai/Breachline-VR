#pragma once
#include "component/vr/gesture_renderer.hpp"

template<class Check> void gesture_renderer_tests(ID3D11Device* device, ID3D11DeviceContext* context, Check check)
{
	using namespace vr::gesture_renderer;
	namespace demo = vr::gameplay::gesture_demo;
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
		SUCCEEDED(device->CreateRenderTargetView(color.Get(), nullptr, &target)), "gesture color target");
	desc.BindFlags = 0;
	desc.Usage = D3D11_USAGE_STAGING;
	desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	check(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &readback)), "gesture readback");
	if (!target || !readback) return;

	// Every model is the same square, which covers the middle of the target.
	demo::models source;
	for (const auto& corner : {std::array{-.5f, -.5f}, std::array{.5f, -.5f}, std::array{.5f, .5f}, std::array{-.5f, .5f}})
		source.vertices.push_back({{corner[0], corner[1], 0}, {0, 0, 1}, {-1, 1}, {}, {255, 0, 0, 0}});
	source.indices = {0, 1, 2, 0, 2, 3};
	source.meshes.fill({0, 4, 0, 6, {}});
	for (auto& texture : source.textures) texture.assign(demo::models::texture_size * demo::models::texture_size, 255);

	renderer renderer;
	const matrix identity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
	const auto draw = [&](const demo::figure& shown, float opacity)
	{
		const float black[]{0, 0, 0, 1};
		context->ClearRenderTargetView(target.Get(), black);
		check(renderer.render(context, target.Get(), source, shown, {}, identity, size, size, opacity), "a gesture draws");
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
	const auto at = [](float z) { return vr::spatial_math::anchor{{0, 0, z}}; };
	const D3D11_VIEWPORT before{2, 1, 3, 4, 0, 1};
	context->RSSetViewports(1, &before);

	// Reversed depth: the greater z is nearer.
	demo::figure shown;
	shown.add({-.2f, 0, .3f}, {.2f, 0, .3f}, .2f, .2f, demo::paint::active, demo::layer::object);
	draw(shown, 1);
	auto center = pixel(size / 2, size / 2);
	check(center[0] > 120 && center[0] > center[2] * 3, "a cue is orange");
	check(pixel(1, 1) == std::array<unsigned char, 4>{0, 0, 0, 255}, "nothing is drawn around a gesture");
	shown.add({-.2f, 0, .7f}, {.2f, 0, .7f}, .2f, .2f, demo::paint::body, demo::layer::object);
	draw(shown, 1);
	center = pixel(size / 2, size / 2);
	check(center[0] < 60, "the nearer part of a layer hides the one behind it");

	shown = {};
	shown.add(demo::mesh::right_shell, demo::paint::controller, demo::layer::controller, 0, at(.5f));
	draw(shown, 1);
	const auto shell = pixel(size / 2, size / 2);
	// This square is lit from behind, so its light color is dimmed.
	check(shell[0] > 70 && std::abs(shell[0] - shell[2]) < 25, "the controller is light and solid");
	check(pixel(2, size / 2)[0] == 0, "a model keeps its outline");
	std::array<demo::affine, demo::joint_count> bones;
	bones.fill(demo::to_affine(at(.7f)));
	shown.add(demo::mesh::hand, demo::paint::hand, demo::layer::hand, 0, bones);
	draw(shown, 1);
	const auto held = pixel(size / 2, size / 2);
	check(held[2] > held[0] + 30 && held[0] > 40, "the controller stays visible through the hand");
	shown.add(demo::mesh::right_trigger, demo::paint::controller, demo::layer::controller, 1, at(.6f));
	draw(shown, 1);
	const auto pressed = pixel(size / 2, size / 2);
	check(pressed[0] > pressed[2] + 60, "a pressed button shines through the hand");
	draw(shown, .5f);
	center = pixel(size / 2, size / 2);
	check(center[0] > 20 && center[0] < pressed[0], "opacity fades the whole gesture");

	D3D11_VIEWPORT after{};
	UINT count = 1;
	context->RSGetViewports(&count, &after);
	check(count == 1 && std::memcmp(&before, &after, sizeof(before)) == 0, "a gesture restores the native pipeline");
	shown.bones[0].rows[0][3] = (std::numeric_limits<float>::quiet_NaN)();
	check(!renderer.render(context, target.Get(), source, shown, {}, identity, size, size, 1),
		"a gesture refuses invalid positions");
}
