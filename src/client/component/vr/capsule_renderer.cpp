#include <std_include.hpp>
#include "capsule_renderer.hpp"
#include "native_conversion_command_list.hpp"
#include <d3dcompiler.h>
#include "dxbc_checksum.hpp"
#pragma comment(lib, "d3dcompiler.lib")

namespace vr::capsules
{
	namespace
	{
		constexpr unsigned rings = 8, sides = 14, vertex_count = (rings - 1) * sides * 6;
		constexpr char shader[] = R"(
struct Capsule { float4 start; float4 finish; float4 color; };
cbuffer Scene : register(b0) { float4 view_projection[4]; float4 options; Capsule capsules[96]; };
struct Vertex { float4 position : SV_Position; float4 color : COLOR0; float3 normal : NORMAL0; float3 eye : TEXCOORD0; };
Vertex vs(uint index : SV_VertexID, uint id : SV_InstanceID) {
    Capsule shape = capsules[id];
    uint quad = index / 6, corner = index % 6;
    uint ring = quad / 14 + (corner == 1 || corner == 2 || corner == 4 ? 1 : 0);
    uint side = quad % 14 + (corner == 2 || corner == 4 || corner == 5 ? 1 : 0);
    float3 delta = shape.finish.xyz - shape.start.xyz;
    float size = length(delta);
    float3 axis = size > 0.00001 ? delta / size : float3(0, 0, 1);
    float3 across = normalize(cross(axis, abs(axis.z) < 0.9 ? float3(0, 0, 1) : float3(1, 0, 0)));
    float3 other = cross(axis, across);
    float latitude = (ring < 4 ? (float)ring - 3 : (float)ring - 4) * 0.52359878;
    float angle = (side % 14) * 0.44879895;
    float3 normal = axis * sin(latitude) + (across * cos(angle) + other * sin(angle)) * cos(latitude);
    float4 end = ring < 4 ? shape.start : shape.finish;
    float3 p = end.xyz + normal * end.w;
    Vertex v;
    v.position = p.x * view_projection[0] + p.y * view_projection[1] + p.z * view_projection[2] + view_projection[3];
    v.color = shape.color; v.normal = normal; v.eye = -p;
    return v;
}
float4 ps(Vertex v) : SV_Target {
    float3 normal = normalize(v.normal), eye = normalize(v.eye);
    float edge = 1 - saturate(abs(dot(normal, eye)));
    edge *= edge;
    float light = 0.5 + 0.5 * saturate(0.5 + 0.5 * dot(normal, normalize(float3(-0.5, 0.3, 0.8))));
    return float4(v.color.rgb * light * (1 - edge * 0.55), saturate(v.color.a + edge * 0.25) * options.x);
}
)";
		struct constants
		{
			matrix view_projection;
			vec4 options;
			std::array<instance, capacity> capsules;
		};
		static_assert(sizeof(constants) == 64 + 16 + capacity * 48);
		bool valid(std::span<const instance> shapes) noexcept
		{
			for (const auto& shape : shapes)
				for (const auto& value : {shape.start, shape.end, shape.color})
					for (const float v : value) if (!std::isfinite(v)) return false;
			return shapes.size() <= capacity;
		}
	}
	bool renderer::ensure(ID3D11Device* device) noexcept
	{
		if (device_.Get() == device) return ready_;
		*this = {};
		device_ = device;
		Microsoft::WRL::ComPtr<ID3DBlob> vs, ps, errors;
		if (FAILED(vr::dxbc_checksum::compile_signed(shader, sizeof(shader) - 1, "capsules", nullptr, nullptr, "vs",
				"vs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &vs, &errors)) ||
			FAILED(vr::dxbc_checksum::compile_signed(shader, sizeof(shader) - 1, "capsules", nullptr, nullptr, "ps",
				"ps_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &ps, &errors)) ||
			FAILED(device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &vs_)) ||
			FAILED(device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &ps_)) ||
			FAILED(device->CreateDeferredContext(0, &deferred_))) return false;
		D3D11_BUFFER_DESC buffer{};
		buffer.ByteWidth = sizeof(constants);
		buffer.Usage = D3D11_USAGE_DYNAMIC;
		buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
		buffer.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
		D3D11_RASTERIZER_DESC raster{};
		raster.FillMode = D3D11_FILL_SOLID;
		raster.CullMode = D3D11_CULL_NONE;
		raster.DepthClipEnable = TRUE;
		// The game projects with reversed depth: nearer is greater.
		D3D11_DEPTH_STENCIL_DESC depth{};
		depth.DepthEnable = TRUE;
		depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
		depth.DepthFunc = D3D11_COMPARISON_GREATER;
		auto equal = depth;
		equal.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
		equal.DepthFunc = D3D11_COMPARISON_EQUAL;
		D3D11_BLEND_DESC blend{};
		auto& target = blend.RenderTarget[0];
		target.BlendEnable = TRUE;
		target.SrcBlend = D3D11_BLEND_SRC_ALPHA;
		target.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
		target.BlendOp = D3D11_BLEND_OP_ADD;
		target.SrcBlendAlpha = D3D11_BLEND_ONE;
		target.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
		target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
		target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
		ready_ = SUCCEEDED(device->CreateBuffer(&buffer, nullptr, &constants_)) &&
			SUCCEEDED(device->CreateRasterizerState(&raster, &raster_)) &&
			SUCCEEDED(device->CreateDepthStencilState(&depth, &depth_write_)) &&
			SUCCEEDED(device->CreateDepthStencilState(&equal, &depth_equal_)) &&
			SUCCEEDED(device->CreateBlendState(&blend, &blend_));
		return ready_;
	}
	bool renderer::ensure_depth(unsigned width, unsigned height) noexcept
	{
		if (depth_view_ && width_ == width && height_ == height) return true;
		depth_view_.Reset();
		D3D11_TEXTURE2D_DESC desc{};
		desc.Width = width;
		desc.Height = height;
		desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
		desc.Format = DXGI_FORMAT_D32_FLOAT;
		desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
		Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
		if (FAILED(device_->CreateTexture2D(&desc, nullptr, &texture)) ||
			FAILED(device_->CreateDepthStencilView(texture.Get(), nullptr, &depth_view_))) return false;
		width_ = width;
		height_ = height;
		return true;
	}
	bool renderer::render(ID3D11DeviceContext* context, ID3D11RenderTargetView* target, std::span<const instance> back,
		std::span<const instance> front, const matrix& view_projection, unsigned width, unsigned height,
		float opacity) noexcept
	{
		if (!context || !target || !width || !height || width > 16384 || height > 16384 || !valid(back) || !valid(front) ||
			!std::isfinite(opacity) || opacity < 0 || opacity > 1 ||
			context->GetType() != D3D11_DEVICE_CONTEXT_IMMEDIATE) return false;
		for (const float v : view_projection) if (!std::isfinite(v)) return false;
		if (opacity == 0 || (back.empty() && front.empty())) return true;
		Microsoft::WRL::ComPtr<ID3D11Device> device, owner;
		context->GetDevice(&device);
		target->GetDevice(&owner);
		if (device.Get() != owner.Get() || !ensure(device.Get()) || !ensure_depth(width, height)) return false;
		const D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
		deferred_->RSSetViewports(1, &viewport);
		deferred_->RSSetState(raster_.Get());
		deferred_->OMSetRenderTargets(1, &target, depth_view_.Get());
		deferred_->OMSetBlendState(blend_.Get(), nullptr, UINT_MAX);
		deferred_->IASetInputLayout(nullptr);
		deferred_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		deferred_->VSSetShader(vs_.Get(), nullptr, 0);
		auto* buffer = constants_.Get();
		deferred_->VSSetConstantBuffers(0, 1, &buffer);
		deferred_->PSSetConstantBuffers(0, 1, &buffer);
		for (const auto shapes : {back, front})
		{
			if (shapes.empty()) continue;
			D3D11_MAPPED_SUBRESOURCE mapped{};
			if (FAILED(deferred_->Map(constants_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
			{
				deferred_->ClearState();
				return false;
			}
			auto& data = *static_cast<constants*>(mapped.pData);
			data.view_projection = view_projection;
			data.options = {opacity, 0, 0, 0};
			std::memcpy(data.capsules.data(), shapes.data(), shapes.size_bytes());
			deferred_->Unmap(constants_.Get(), 0);
			deferred_->ClearDepthStencilView(depth_view_.Get(), D3D11_CLEAR_DEPTH, 0, 0);
			// Find the nearest surface first, then blend only that one.
			deferred_->OMSetDepthStencilState(depth_write_.Get(), 0);
			deferred_->PSSetShader(nullptr, nullptr, 0);
			deferred_->DrawInstanced(vertex_count, UINT(shapes.size()), 0, 0);
			deferred_->OMSetDepthStencilState(depth_equal_.Get(), 0);
			deferred_->PSSetShader(ps_.Get(), nullptr, 0);
			deferred_->DrawInstanced(vertex_count, UINT(shapes.size()), 0, 0);
		}
		Microsoft::WRL::ComPtr<ID3D11CommandList> commands;
		if (FAILED(deferred_->FinishCommandList(FALSE, &commands)))
		{
			deferred_->ClearState();
			return false;
		}
		if (!native_conversion_command_list::mark(commands.Get())) return false;
		context->ExecuteCommandList(commands.Get(), TRUE);
		return true;
	}
}
