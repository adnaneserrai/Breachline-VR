#include <std_include.hpp>

#include "component/vr/eye_dlss_upscaler.hpp"
#include "component/vr/eye_fsr3_upscaler.hpp"

// The runtime tests have no game scene, so they always use the plain blit.
namespace vr::eye_dlss_upscaler
{
	bool requested() noexcept { return false; }
	bool upscale_eye(std::uint32_t, const d3d11::device_snapshot&, ID3D11Texture2D*,
		std::uint32_t, std::uint32_t, ID3D11Texture2D*& out) noexcept
	{
		out = nullptr;
		return false;
	}
}

namespace vr::eye_fsr3_upscaler
{
	bool upscale_eye(std::uint32_t, const d3d11::device_snapshot&, ID3D11Texture2D*,
		std::uint32_t, std::uint32_t, ID3D11Texture2D*& out) noexcept
	{
		out = nullptr;
		return false;
	}
}
