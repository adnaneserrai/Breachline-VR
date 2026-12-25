#pragma once

#include "component/d3d11.hpp"
#include <d3d11.h>
#include <cstdint>

namespace vr::eye_dlss_upscaler
{
	// True while vr_dlss is on and DLSS has not failed permanently.
	[[nodiscard]] bool requested() noexcept;

	// Runs NVIDIA DLSS (or DLAA when both sizes match) for `eye` (0 or 1).
	// Returns false when unavailable so the caller can use the plain blit.
	[[nodiscard]] bool upscale_eye(std::uint32_t eye,
		const d3d11::device_snapshot& graphics,
		ID3D11Texture2D* source,
		std::uint32_t display_width,
		std::uint32_t display_height,
		ID3D11Texture2D*& out_upscaled) noexcept;
}
