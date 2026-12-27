#pragma once

#include "engine_stereo_bridge.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// Which parts of an eye image are shaded at full detail. Everything here is plain
// arithmetic; foveation.cpp hands the result to the graphics driver.
namespace vr::foveation
{
	// The driver reads one shading rate for every block of 16 x 16 pixels.
	inline constexpr std::uint32_t tile_size = 16;

	// How many pixels share one colour calculation. Edges stay at full resolution.
	enum class rate : std::uint8_t
	{
		full,
		wide,   // 2 x 1
		tall,   // 1 x 2
		quarter, // 2 x 2
		sixteenth, // 4 x 4
		count,
	};

	enum class level : int
	{
		off,
		light,
		strong,
	};

	// Angles from the centre of the lens, in degrees.
	struct zones
	{
		float full{};
		float half{};
		float quarter{};
	};

	[[nodiscard]] constexpr zones zones_for(const level value) noexcept
	{
		// Light keeps the area the eye normally looks at untouched.
		return value == level::strong ? zones{22.f, 30.f, 42.f} : zones{33.f, 40.f, 90.f};
	}

	[[nodiscard]] constexpr std::uint32_t tiles(const std::uint32_t pixels) noexcept
	{
		return (pixels + tile_size - 1u) / tile_size;
	}

	// `x` and `y` are tangents from the optical axis.
	[[nodiscard]] inline rate rate_at(const float x, const float y, const zones& limits) noexcept
	{
		constexpr float degrees = 57.2957795f;
		const float angle = std::atan(std::sqrt(x * x + y * y)) * degrees;
		if (!(angle > limits.full)) return rate::full;
		// Detail is lost first along the line that points away from the centre.
		if (angle <= limits.half) return std::abs(x) >= std::abs(y) ? rate::wide : rate::tall;
		return angle <= limits.quarter ? rate::quarter : rate::sixteenth;
	}

	// One byte per block, row by row from the top left. Empty when nothing can be built.
	[[nodiscard]] inline std::vector<std::uint8_t> build_map(const std::uint32_t width, const std::uint32_t height,
		const engine_stereo_bridge::eye_projection& projection, const level value)
	{
		if (value == level::off || !width || !height || width > 16384u || height > 16384u || !projection.valid())
			return {};
		const auto columns = tiles(width), rows = tiles(height);
		const auto limits = zones_for(value);
		// The point of a block nearest to the lens centre decides, so a block is
		// never coarser than its most visible pixel allows.
		const auto nearest = [](const float a, const float b) noexcept
		{
			return (a <= 0.f && b >= 0.f) || (a >= 0.f && b <= 0.f) ? 0.f : (std::min)(std::abs(a), std::abs(b));
		};
		const auto at = [](const float from, const float to, const std::uint32_t pixel, const std::uint32_t size) noexcept
		{
			return from + (to - from) * float((std::min)(pixel, size)) / float(size);
		};
		std::vector<std::uint8_t> result(std::size_t(columns) * rows);
		for (std::uint32_t row{}; row < rows; ++row)
		{
			const float y = nearest(at(projection.tan_up, projection.tan_down, row * tile_size, height),
				at(projection.tan_up, projection.tan_down, (row + 1u) * tile_size, height));
			for (std::uint32_t column{}; column < columns; ++column)
			{
				const float x = nearest(at(projection.tan_left, projection.tan_right, column * tile_size, width),
					at(projection.tan_left, projection.tan_right, (column + 1u) * tile_size, width));
				result[std::size_t(row) * columns + column] = static_cast<std::uint8_t>(rate_at(x, y, limits));
			}
		}
		return result;
	}

	// Colour calculations left compared with full detail, from 0 to 1.
	[[nodiscard]] inline float remaining_work(const std::vector<std::uint8_t>& map) noexcept
	{
		if (map.empty()) return 1.f;
		constexpr float cost[]{1.f, .5f, .5f, .25f, .0625f};
		float total{};
		for (const auto tile : map) total += cost[(std::min<std::size_t>)(tile, std::size(cost) - 1)];
		return total / float(map.size());
	}
}
