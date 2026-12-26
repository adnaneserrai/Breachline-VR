#pragma once

#include "native_hud_capture.hpp"
#include "spatial_panel_renderer.hpp"
#include <d3d11.h>
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>
#include <wrl/client.h>

// Subtitles, announcements and fades follow the head, so an upscaler that
// reprojects the scene smears them, and it only gets them at render size. Each
// eye therefore keeps a copy without them. DLSS or FSR reads it and the text is
// drawn once on the full-size result. The scene image still carries the text as a
// fallback, for the headset and the desktop mirror.
namespace vr::upscaled_text
{
	struct layer
	{
		std::shared_ptr<const native_hud_capture::frame> ink;
		spatial_panel::projected_quad canvas{};
		std::array<spatial_panel::blur_region, spatial_panel::blur_region_capacity> backdrops{};
		unsigned backdrop_count{};
	};

	struct pending
	{
		Microsoft::WRL::ComPtr<ID3D11Texture2D> clean;
		std::vector<layer> layers;
	};

	// Composition side, on H2's immediate-context owner.
	// Forgets what an earlier pair stored for this image.
	void cancel(ID3D11RenderTargetView* target) noexcept;
	// Copies the image before the text is drawn. False when no upscaler needs it.
	[[nodiscard]] bool capture_clean(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
		std::uint32_t eye) noexcept;
	// Canvases still carry the jitter of `pair_id`; it is removed here.
	void commit(ID3D11RenderTargetView* target, std::uint32_t eye, std::uint64_t pair_id,
		std::vector<layer> layers) noexcept;

	// Upscaler side.
	[[nodiscard]] std::optional<pending> take(ID3D11Texture2D* scene, std::uint32_t eye) noexcept;
	// Draws on the upscaled image. On failure the text stays in the scene from the next pair on.
	void draw(const pending& text, ID3D11DeviceContext* context, ID3D11Texture2D* upscaled,
		std::uint32_t width, std::uint32_t height) noexcept;

	void reset() noexcept;
}
