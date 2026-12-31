#pragma once

#include <d3d11.h>

#include <array>
#include <cstddef>
#include <cstdint>

// The few NVAPI calls that change how many pixels share one colour calculation.
// The library belongs to the installed driver, so nothing has to be shipped. Names,
// numbers and layouts follow NVIDIA's public nvapi.h (MIT), driver 410 or newer.
namespace vr::nvidia_shading_rate
{
	enum class pixel_rate : std::uint32_t
	{
		full = 5,
		wide = 6,      // 2 x 1
		tall = 7,      // 1 x 2
		quarter = 8,   // 2 x 2
		sixteenth = 11, // 4 x 4
	};

	template <typename T>
	[[nodiscard]] constexpr std::uint32_t version_of(const std::uint32_t revision) noexcept
	{
		return static_cast<std::uint32_t>(sizeof(T)) | revision << 16;
	}

	struct capabilities
	{
		std::uint32_t flags{};
		std::uint16_t shader_model[4]{};
		std::uint32_t reserved[13]{};
	};
	static_assert(sizeof(capabilities) == 64);
	inline constexpr std::uint32_t variable_rate_flag = 1u << 1;

	struct viewport_rates
	{
		bool enabled{};
		std::array<pixel_rate, 16> table{};
	};
	static_assert(sizeof(viewport_rates) == 68 && offsetof(viewport_rates, table) == 4);

	struct viewports_rates
	{
		std::uint32_t version{};
		std::uint32_t count{};
		viewport_rates* viewports{};
	};
	static_assert(sizeof(viewports_rates) == 16);

	struct view_description
	{
		std::uint32_t version{};
		DXGI_FORMAT format{};
		std::uint32_t dimension{}; // 4 is a plain 2D texture
		std::uint32_t mip{};
		std::uint32_t unused[2]{};
	};
	static_assert(sizeof(view_description) == 24);

	// Every call returns 0 on success.
	struct entry_points
	{
		using query_fn = void*(__cdecl*)(std::uint32_t);
		int(__cdecl* initialize)(){};
		int(__cdecl* get_capabilities)(IUnknown*, std::uint32_t, capabilities*){};
		int(__cdecl* create_view)(ID3D11Device*, ID3D11Resource*, view_description*, IUnknown**){};
		int(__cdecl* set_view)(IUnknown*, IUnknown*){};
		int(__cdecl* set_rates)(IUnknown*, viewports_rates*){};

		[[nodiscard]] bool load(const query_fn query) noexcept
		{
			if (!query) return false;
			const auto find = [query](const std::uint32_t id, auto& target)
			{
				target = reinterpret_cast<std::remove_reference_t<decltype(target)>>(query(id));
				return target != nullptr;
			};
			return find(0x0150E828, initialize) && find(0x52B1499A, get_capabilities) &&
				find(0x99CA2DFF, create_view) && find(0x1B0C2F83, set_view) && find(0x34F7938F, set_rates);
		}
	};
}
