#pragma once
#include "spatial_panel.hpp"
#include <d3d11.h>
#include <wrl/client.h>
#include <initializer_list>
#include <span>

namespace vr::capsules
{
	using spatial_panel::matrix;
	using spatial_panel::vec4;
	// Positions are relative to the eye, in native units; w holds the radius.
	struct instance { vec4 start{}, end{}, color{}; };
	inline constexpr std::size_t capacity = 96;

	// Translucent capsules that ignore scene depth but hide each other, so a hand
	// reads as one shape. Private depth target; restores the native pipeline.
	class renderer
	{
	public:
		// Each layer is resolved alone, then drawn over the previous one.
		bool render(ID3D11DeviceContext* context, ID3D11RenderTargetView* target, std::span<const instance> back,
			std::span<const instance> front, const matrix& view_projection, unsigned width, unsigned height,
			float opacity) noexcept;
	private:
		bool ensure(ID3D11Device* device) noexcept;
		bool ensure_depth(unsigned width, unsigned height) noexcept;
		Microsoft::WRL::ComPtr<ID3D11Device> device_;
		Microsoft::WRL::ComPtr<ID3D11DeviceContext> deferred_;
		Microsoft::WRL::ComPtr<ID3D11VertexShader> vs_;
		Microsoft::WRL::ComPtr<ID3D11PixelShader> ps_;
		Microsoft::WRL::ComPtr<ID3D11Buffer> constants_;
		Microsoft::WRL::ComPtr<ID3D11RasterizerState> raster_;
		Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depth_write_, depth_equal_;
		Microsoft::WRL::ComPtr<ID3D11BlendState> blend_;
		Microsoft::WRL::ComPtr<ID3D11DepthStencilView> depth_view_;
		unsigned width_{}, height_{};
		bool ready_{};
	};
}
