#pragma once
#include "gameplay/gesture_demo.hpp"
#include "spatial_panel.hpp"
#include <d3d11.h>
#include <wrl/client.h>
#include <span>

namespace vr::gesture_renderer
{
	using spatial_panel::matrix;

	// Draws a gesture demonstration over the scene. It ignores scene depth, but its
	// own parts hide each other. Private depth target; restores the native pipeline.
	class renderer
	{
	public:
		// The placement is relative to the eye, in native units. The models must
		// outlive the renderer and never change.
		bool render(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
			const gameplay::gesture_demo::models& source, const gameplay::gesture_demo::figure& shown,
			const spatial_math::anchor& placement, const matrix& view_projection, unsigned width, unsigned height,
			float opacity) noexcept;
	private:
		enum class pass { depth, color, glow_depth, glow };
		bool ensure(ID3D11Device* device, const gameplay::gesture_demo::models& source) noexcept;
		bool ensure_textures(const gameplay::gesture_demo::models& source) noexcept;
		bool ensure_depth(unsigned width, unsigned height) noexcept;
		Microsoft::WRL::ComPtr<ID3D11Device> device_;
		Microsoft::WRL::ComPtr<ID3D11DeviceContext> deferred_;
		Microsoft::WRL::ComPtr<ID3D11VertexShader> model_vs_, capsule_vs_;
		Microsoft::WRL::ComPtr<ID3D11PixelShader> ps_;
		Microsoft::WRL::ComPtr<ID3D11InputLayout> layout_;
		Microsoft::WRL::ComPtr<ID3D11Buffer> vertices_, indices_, constants_;
		Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> texture_;
		Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler_;
		Microsoft::WRL::ComPtr<ID3D11RasterizerState> raster_;
		Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depth_write_, depth_equal_;
		Microsoft::WRL::ComPtr<ID3D11BlendState> blend_;
		Microsoft::WRL::ComPtr<ID3D11DepthStencilView> depth_view_;
		unsigned width_{}, height_{};
		bool ready_{};
	};
}
