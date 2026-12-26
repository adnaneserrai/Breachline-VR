#include <std_include.hpp>
#include "gesture_renderer.hpp"
#include "native_conversion_command_list.hpp"
#include <d3dcompiler.h>
#include "dxbc_checksum.hpp"
#pragma comment(lib, "d3dcompiler.lib")

namespace vr::gesture_renderer
{
	namespace
	{
		namespace demo = gameplay::gesture_demo;
		constexpr unsigned rings = 8, sides = 14, capsule_vertices = (rings - 1) * sides * 6;
		constexpr std::size_t data_rows = 96;
		static_assert(demo::joint_count * 3 <= data_rows && demo::figure::capsule_capacity * 3 <= data_rows);
		constexpr char shader[] = R"(
cbuffer Scene : register(b0) {
    float4 view_projection[4];
    float4 tint;    // Color and coverage.
    float4 look;    // Glow, edge darkening, gloss, texture slice.
    float4 options; // Opacity.
    float4 data[96]; // Bone rows, or start, finish and color of each capsule.
};
Texture2DArray<float> prints : register(t0);
SamplerState smooth : register(s0);
struct Vertex {
    float4 position : SV_Position; float4 color : COLOR0; float3 normal : NORMAL0; float3 eye : TEXCOORD0;
    float3 uv : TEXCOORD1; // The last value is the glow.
};
Vertex finish_vertex(float3 p, float3 normal, float4 color, float3 uv) {
    Vertex v;
    v.position = p.x * view_projection[0] + p.y * view_projection[1] + p.z * view_projection[2] + view_projection[3];
    v.color = color; v.normal = normal; v.eye = -p; v.uv = uv;
    return v;
}
Vertex model_vs(float3 position : POSITION, float3 normal : NORMAL, float2 uv : TEXCOORD, uint4 joints : BLENDINDICES,
    float4 weights : BLENDWEIGHT) {
    float4 rows[3] = {float4(0, 0, 0, 0), float4(0, 0, 0, 0), float4(0, 0, 0, 0)};
    [unroll] for (int i = 0; i < 4; ++i)
        [unroll] for (int r = 0; r < 3; ++r) rows[r] += data[joints[i] * 3 + r] * weights[i];
    float4 p = float4(position, 1);
    return finish_vertex(float3(dot(rows[0], p), dot(rows[1], p), dot(rows[2], p)),
        float3(dot(rows[0].xyz, normal), dot(rows[1].xyz, normal), dot(rows[2].xyz, normal)), tint, float3(uv, look.x));
}
Vertex capsule_vs(uint index : SV_VertexID, uint id : SV_InstanceID) {
    float4 start = data[id * 3], finish = data[id * 3 + 1], color = data[id * 3 + 2];
    uint quad = index / 6, corner = index % 6;
    uint ring = quad / 14 + (corner == 1 || corner == 2 || corner == 4 ? 1 : 0);
    uint side = quad % 14 + (corner == 2 || corner == 4 || corner == 5 ? 1 : 0);
    float3 delta = finish.xyz - start.xyz;
    float size = length(delta);
    float3 axis = size > 0.00001 ? delta / size : float3(0, 0, 1);
    float3 across = normalize(cross(axis, abs(axis.z) < 0.9 ? float3(0, 0, 1) : float3(1, 0, 0)));
    float3 other = cross(axis, across);
    float latitude = (ring < 4 ? (float)ring - 3 : (float)ring - 4) * 0.52359878;
    float angle = (side % 14) * 0.44879895;
    float3 normal = axis * sin(latitude) + (across * cos(angle) + other * sin(angle)) * cos(latitude);
    float4 end = ring < 4 ? start : finish;
    return finish_vertex(end.xyz + normal * end.w, normal, color, float3(-1, 1, color.a > 0.9 ? 1 : 0));
}
float4 ps(Vertex v) : SV_Target {
    float3 normal = normalize(v.normal), eye = normalize(v.eye);
    float facing = dot(normal, eye);
    if (facing < 0) { normal = -normal; facing = -facing; }
    float edge = 1 - saturate(facing);
    edge *= edge;
    float3 sun = normalize(float3(-0.5, 0.3, 0.8));
    float light = 0.35 + 0.65 * saturate(0.5 + 0.5 * dot(normal, sun));
    float gloss = pow(saturate(dot(normal, normalize(sun + eye))), 40) * look.z;
    // A negative u marks a part without a print; v then holds its shade.
    float print = prints.Sample(smooth, float3(max(v.uv.xy, 0), look.w));
    float shade = v.uv.x < -0.5 ? v.uv.y : pow(saturate(print), 2.2);
    float glow = v.uv.z;
    float3 color = lerp(v.color.rgb * shade, float3(1, 0.42, 0.02), glow);
    light = lerp(light, 1, glow * 0.6);
    float cover = saturate(max(v.color.a, 0.95 * glow) + edge * 0.35);
    return float4(color * light * (1 - edge * look.y) + gloss, cover * options.x);
}
)";
		using row = std::array<float, 4>;
		struct constants
		{
			matrix view_projection;
			row tint, look, options;
			std::array<row, data_rows> data;
		};
		static_assert(sizeof(constants) == 64 + 48 + data_rows * 16);

		struct material { row tint; float edge, gloss; };
		material material_of(demo::paint value) noexcept
		{
			switch (value)
			{
			case demo::paint::body: return {{.10f, .20f, .32f, .34f}, .55f, .05f};
			case demo::paint::hand: return {{.10f, .42f, .85f, .42f}, .55f, .12f};
			case demo::paint::object: return {{.34f, .38f, .44f, .50f}, .55f, .15f};
			case demo::paint::controller: return {{.80f, .82f, .85f, 1}, .25f, .22f};
			case demo::paint::active: break;
			}
			return {{1, .42f, .02f, .95f}, .55f, .10f};
		}
		bool valid(const demo::figure& shown) noexcept
		{
			if (shown.capsule_count > shown.capsules.size() || shown.model_count > shown.models.size() ||
				shown.bone_count > shown.bones.size()) return false;
			for (std::size_t i = 0; i < shown.capsule_count; ++i)
			{
				const auto& part = shown.capsules[i];
				for (const auto& point : {part.a, part.b}) for (const float v : point) if (!std::isfinite(v)) return false;
				if (!std::isfinite(part.start_radius) || !std::isfinite(part.end_radius)) return false;
			}
			for (std::size_t i = 0; i < shown.model_count; ++i)
			{
				const auto& part = shown.models[i];
				const std::size_t expected = part.shape == demo::mesh::hand ? demo::joint_count : 1;
				if (part.shape >= demo::mesh::count || part.bones != expected ||
					std::size_t(part.first_bone) + part.bones > shown.bone_count || !std::isfinite(part.glow)) return false;
			}
			for (std::size_t i = 0; i < shown.bone_count; ++i)
				for (const auto& values : shown.bones[i].rows) for (const float v : values) if (!std::isfinite(v)) return false;
			return true;
		}
	}
	bool renderer::ensure_textures(const demo::models& source) noexcept
	{
		constexpr unsigned size = demo::models::texture_size, levels = 6;
		D3D11_TEXTURE2D_DESC desc{};
		desc.Width = desc.Height = size;
		desc.MipLevels = levels;
		desc.ArraySize = UINT(source.textures.size());
		desc.SampleDesc.Count = 1;
		desc.Format = DXGI_FORMAT_R8_UNORM;
		desc.Usage = D3D11_USAGE_IMMUTABLE;
		desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
		std::array<std::vector<std::uint8_t>, 2 * levels> images;
		std::array<D3D11_SUBRESOURCE_DATA, 2 * levels> data{};
		for (std::size_t slice = 0; slice < source.textures.size(); ++slice)
		{
			if (source.textures[slice].size() != std::size_t(size) * size) return false;
			const auto* above = source.textures[slice].data();
			for (unsigned level = 0; level < levels; ++level)
			{
				const unsigned side = size >> level;
				if (level)
				{
					auto& image = images[slice * levels + level];
					image.resize(std::size_t(side) * side);
					for (unsigned y = 0; y < side; ++y)
						for (unsigned x = 0; x < side; ++x)
						{
							const auto* p = above + (std::size_t(y) * side * 2 + x) * 2;
							image[std::size_t(y) * side + x] = std::uint8_t((p[0] + p[1] + p[side * 2] + p[side * 2 + 1] + 2) / 4);
						}
					above = image.data();
				}
				data[slice * levels + level] = {above, side, 0};
			}
		}
		Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
		return SUCCEEDED(device_->CreateTexture2D(&desc, data.data(), &texture)) &&
			SUCCEEDED(device_->CreateShaderResourceView(texture.Get(), nullptr, &texture_));
	}
	bool renderer::ensure(ID3D11Device* device, const demo::models& source) noexcept
	{
		if (device_.Get() == device) return ready_;
		*this = {};
		device_ = device;
		if (source.vertices.empty() || source.indices.empty()) return false;
		const auto compile = [](const char* entry, const char* target)
		{
			Microsoft::WRL::ComPtr<ID3DBlob> code, errors;
			if (FAILED(vr::dxbc_checksum::compile_signed(shader, sizeof(shader) - 1, "gestures", nullptr, nullptr, entry,
				target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors))) code.Reset();
			return code;
		};
		const auto model = compile("model_vs", "vs_5_0"), capsule = compile("capsule_vs", "vs_5_0"), pixel = compile("ps", "ps_5_0");
		constexpr D3D11_INPUT_ELEMENT_DESC elements[]{
			{"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
			{"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
			{"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0},
			{"BLENDINDICES", 0, DXGI_FORMAT_R8G8B8A8_UINT, 0, 32, D3D11_INPUT_PER_VERTEX_DATA, 0},
			{"BLENDWEIGHT", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 36, D3D11_INPUT_PER_VERTEX_DATA, 0}};
		if (!model || !capsule || !pixel ||
			FAILED(device->CreateVertexShader(model->GetBufferPointer(), model->GetBufferSize(), nullptr, &model_vs_)) ||
			FAILED(device->CreateVertexShader(capsule->GetBufferPointer(), capsule->GetBufferSize(), nullptr, &capsule_vs_)) ||
			FAILED(device->CreatePixelShader(pixel->GetBufferPointer(), pixel->GetBufferSize(), nullptr, &ps_)) ||
			FAILED(device->CreateInputLayout(elements, UINT(std::size(elements)), model->GetBufferPointer(),
				model->GetBufferSize(), &layout_)) ||
			FAILED(device->CreateDeferredContext(0, &deferred_)) || !ensure_textures(source)) return false;
		D3D11_BUFFER_DESC buffer{};
		buffer.ByteWidth = sizeof(constants);
		buffer.Usage = D3D11_USAGE_DYNAMIC;
		buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
		buffer.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
		const auto fixed_buffer = [&](const void* data, std::size_t size, UINT bind, ID3D11Buffer** result)
		{
			const D3D11_BUFFER_DESC desc{UINT(size), D3D11_USAGE_IMMUTABLE, bind, 0, 0, 0};
			const D3D11_SUBRESOURCE_DATA initial{data, 0, 0};
			return SUCCEEDED(device->CreateBuffer(&desc, &initial, result));
		};
		D3D11_SAMPLER_DESC sampler{};
		sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
		sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
		sampler.MaxLOD = D3D11_FLOAT32_MAX;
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
			fixed_buffer(source.vertices.data(), source.vertices.size() * sizeof(demo::vertex), D3D11_BIND_VERTEX_BUFFER,
				&vertices_) &&
			fixed_buffer(source.indices.data(), source.indices.size() * sizeof(std::uint16_t), D3D11_BIND_INDEX_BUFFER,
				&indices_) &&
			SUCCEEDED(device->CreateSamplerState(&sampler, &sampler_)) &&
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
	bool renderer::render(ID3D11DeviceContext* context, ID3D11RenderTargetView* target, const demo::models& source,
		const demo::figure& shown, const spatial_math::anchor& placement, const matrix& view_projection, unsigned width,
		unsigned height, float opacity) noexcept
	{
		if (!context || !target || !width || !height || width > 16384 || height > 16384 || !valid(shown) ||
			!std::isfinite(opacity) || opacity < 0 || opacity > 1 ||
			context->GetType() != D3D11_DEVICE_CONTEXT_IMMEDIATE) return false;
		for (const float v : view_projection) if (!std::isfinite(v)) return false;
		const auto placed = demo::to_affine(placement);
		for (const auto& values : placed.rows) for (const float v : values) if (!std::isfinite(v)) return false;
		if (opacity == 0 || (!shown.capsule_count && !shown.model_count)) return true;
		Microsoft::WRL::ComPtr<ID3D11Device> device, owner;
		context->GetDevice(&device);
		target->GetDevice(&owner);
		if (device.Get() != owner.Get() || !ensure(device.Get(), source) || !ensure_depth(width, height)) return false;
		const D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
		deferred_->RSSetViewports(1, &viewport);
		deferred_->RSSetState(raster_.Get());
		deferred_->OMSetRenderTargets(1, &target, depth_view_.Get());
		deferred_->OMSetBlendState(blend_.Get(), nullptr, UINT_MAX);
		deferred_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		constexpr UINT stride = sizeof(demo::vertex), offset = 0;
		deferred_->IASetVertexBuffers(0, 1, vertices_.GetAddressOf(), &stride, &offset);
		deferred_->IASetIndexBuffer(indices_.Get(), DXGI_FORMAT_R16_UINT, 0);
		deferred_->VSSetConstantBuffers(0, 1, constants_.GetAddressOf());
		deferred_->PSSetConstantBuffers(0, 1, constants_.GetAddressOf());
		deferred_->PSSetShaderResources(0, 1, texture_.GetAddressOf());
		deferred_->PSSetSamplers(0, 1, sampler_.GetAddressOf());

		bool written = true;
		const auto write = [&](const material& look, float glow, float slice, float strength, const auto& fill)
		{
			D3D11_MAPPED_SUBRESOURCE mapped{};
			if (FAILED(deferred_->Map(constants_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return written = false;
			auto& data = *static_cast<constants*>(mapped.pData);
			data.view_projection = view_projection;
			data.tint = look.tint;
			data.look = {glow, look.edge, look.gloss, slice};
			data.options = {opacity * strength, 0, 0, 0};
			fill(data.data);
			deferred_->Unmap(constants_.Get(), 0);
			return true;
		};
		const auto draw = [&](demo::layer stage, pass step)
		{
			const bool lit = step == pass::glow_depth || step == pass::glow, find = step == pass::depth || step == pass::glow_depth;
			deferred_->OMSetDepthStencilState(find ? depth_write_.Get() : depth_equal_.Get(), 0);
			deferred_->PSSetShader(find ? nullptr : ps_.Get(), nullptr, 0);
			deferred_->IASetInputLayout(layout_.Get());
			deferred_->VSSetShader(model_vs_.Get(), nullptr, 0);
			for (std::size_t i = 0; i < shown.model_count; ++i)
			{
				const auto& part = shown.models[i];
				if (part.stage != stage || (lit && part.glow <= 0)) continue;
				const bool left = part.shape >= demo::mesh::left_shell && part.shape < demo::mesh::hand;
				const auto& range = source.meshes[std::size_t(part.shape)];
				if (write(material_of(part.color), part.glow, left ? 1.f : 0.f, step == pass::glow ? .7f * part.glow : 1.f,
					[&](auto& rows)
					{
						for (std::size_t bone = 0; bone < part.bones; ++bone)
						{
							const auto moved = demo::multiply(placed, shown.bones[part.first_bone + bone]);
							std::copy(moved.rows.begin(), moved.rows.end(), rows.begin() + bone * 3);
						}
					})) deferred_->DrawIndexed(range.indices, range.first_index, INT(range.first_vertex));
			}
			if (lit) return;
			UINT count = 0;
			if (!write({{}, .55f, .1f}, 0, 0, 1, [&](auto& rows)
				{
					for (std::size_t i = 0; i < shown.capsule_count; ++i)
					{
						const auto& part = shown.capsules[i];
						if (part.stage != stage) continue;
						const auto a = demo::transform(placed, part.a), b = demo::transform(placed, part.b);
						rows[count * 3] = {a[0], a[1], a[2], part.start_radius * placement.scale};
						rows[count * 3 + 1] = {b[0], b[1], b[2], part.end_radius * placement.scale};
						rows[count * 3 + 2] = material_of(part.color).tint;
						++count;
					}
				}) || !count) return;
			deferred_->IASetInputLayout(nullptr);
			deferred_->VSSetShader(capsule_vs_.Get(), nullptr, 0);
			deferred_->DrawInstanced(capsule_vertices, count, 0, 0);
		};
		const auto clear = [&] { deferred_->ClearDepthStencilView(depth_view_.Get(), D3D11_CLEAR_DEPTH, 0, 0); };
		for (const auto stage : {demo::layer::body, demo::layer::object, demo::layer::controller, demo::layer::hand})
		{
			if (stage != demo::layer::hand) clear();
			// Find the nearest surface first, then blend only that one.
			draw(stage, pass::depth);
			draw(stage, pass::color);
		}
		// The lit button shines through the finger and the controller, so it is seen
		// from every side.
		clear();
		draw(demo::layer::controller, pass::glow_depth);
		draw(demo::layer::controller, pass::glow);
		Microsoft::WRL::ComPtr<ID3D11CommandList> commands;
		if (!written || FAILED(deferred_->FinishCommandList(FALSE, &commands)))
		{
			deferred_->ClearState();
			Microsoft::WRL::ComPtr<ID3D11CommandList> discarded;
			deferred_->FinishCommandList(FALSE, &discarded);
			return false;
		}
		if (!native_conversion_command_list::mark(commands.Get())) return false;
		context->ExecuteCommandList(commands.Get(), TRUE);
		return true;
	}
}
