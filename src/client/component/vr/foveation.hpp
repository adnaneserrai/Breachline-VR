#pragma once

#include "foveation_map.hpp"

#include <array>
#include <iosfwd>
#include <mutex>

struct ID3D11DeviceContext;
struct ID3D11DepthStencilView;
struct ID3D11RenderTargetView;

// Shades the edges of the view with less detail, where the lens is blurry and the
// eye sees little. NVIDIA cards from the GTX 16 and RTX 20 series onwards.
namespace vr::foveation
{
	namespace detail
	{
		struct lens_state
		{
			std::mutex mutex;
			std::array<engine_stereo_bridge::eye_projection, 2> eyes{};
			std::array<std::uint64_t, 2> revision{};
		};

		inline lens_state& lenses() noexcept
		{
			static lens_state instance;
			return instance;
		}
	}

	// The runtime reports the shape of each lens with every frame.
	inline void set_eye_projection(const std::uint32_t eye,
		const engine_stereo_bridge::eye_projection& projection) noexcept
	{
		if (eye >= 2 || !projection.valid()) return;
		auto& state = detail::lenses();
		const std::lock_guard lock(state.mutex);
		auto& current = state.eyes[eye];
		if (state.revision[eye] && current.tan_left == projection.tan_left &&
			current.tan_right == projection.tan_right && current.tan_down == projection.tan_down &&
			current.tan_up == projection.tan_up)
			return;
		current = projection;
		++state.revision[eye];
	}

	// Called after every change of render target on the game's immediate context.
	void on_targets_bound(ID3D11DeviceContext* context, ID3D11DepthStencilView* depth,
		ID3D11RenderTargetView* color) noexcept;
	void invalidate_device() noexcept;
	void append_status(std::ostream& output);
}
