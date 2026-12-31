#pragma once

#include <iosfwd>

struct ID3D11DeviceContext;
struct ID3D11DepthStencilView;
struct ID3D11RenderTargetView;

// Shades the edges of the view with less detail, where the lens is blurry and the
// eye sees little. NVIDIA cards from the GTX 16 and RTX 20 series onwards.
namespace vr::foveation
{
	// Called after every change of render target on the game's immediate context.
	void on_targets_bound(ID3D11DeviceContext* context, ID3D11DepthStencilView* depth,
		ID3D11RenderTargetView* color) noexcept;
	void invalidate_device() noexcept;
	void append_status(std::ostream& output);
}
