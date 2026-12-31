#include "component/vr/foveation_map.hpp"

#include <cstdlib>
#include <iostream>
#include <limits>

namespace
{
	void require(const bool condition, const char* const message)
	{
		if (condition) return;
		std::cerr << "FAIL: " << message << '\n';
		std::exit(1);
	}
}

int main()
{
	using namespace vr::foveation;
	// A wide outer edge, like the left eye of a real headset.
	const vr::engine_stereo_bridge::eye_projection left{-1.2f, .9f, -1.1f, 1.f};
	constexpr std::uint32_t width = 1408, height = 1444;
	const auto columns = tiles(width), rows = tiles(height);
	require(columns == 88 && rows == 91, "a partial block still needs an entry");

	const auto light = build_map(width, height, left, level::light);
	const auto strong = build_map(width, height, left, level::strong);
	require(light.size() == std::size_t(columns) * rows && strong.size() == light.size(), "one entry per block");

	const auto center_column = std::uint32_t(1.2f / 2.1f * width) / tile_size;
	const auto center_row = std::uint32_t(1.f / 2.1f * height) / tile_size;
	const auto at = [&](const auto& map, const std::uint32_t column, const std::uint32_t row)
	{
		return static_cast<rate>(map[std::size_t(row) * columns + column]);
	};
	require(at(light, center_column, center_row) == rate::full, "the lens centre keeps full detail");
	require(at(strong, center_column, center_row) == rate::full, "the strong level keeps the centre too");
	require(at(light, 0, 0) == rate::quarter, "a corner is coarse");
	require(at(strong, 0, 0) == rate::sixteenth, "a corner is coarsest with the strong level");
	require(at(light, columns - 1, center_row) == rate::quarter ||
		at(light, columns - 1, center_row) == rate::wide, "the side loses detail sideways first");

	bool sideways{}, upright{};
	for (std::size_t index{}; index < light.size(); ++index)
	{
		require(light[index] < std::uint8_t(rate::count), "only known rates are used");
		require(light[index] != std::uint8_t(rate::sixteenth), "the light level never uses the coarsest rate");
		if (light[index] == 0) continue;
		require(strong[index] != 0, "the strong level contains the light one");
		sideways |= light[index] == std::uint8_t(rate::wide);
		upright |= light[index] == std::uint8_t(rate::tall);
	}
	require(sideways && upright, "both directions appear around the centre");
	require(remaining_work(strong) < remaining_work(light) && remaining_work(light) < .85f,
		"each level saves more than the previous one");
	require(remaining_work({}) == 1.f, "no map saves nothing");

	require(build_map(width, height, left, level::off).empty(), "off builds nothing");
	require(build_map(0, height, left, level::light).empty(), "an empty image builds nothing");
	require(build_map(width, height, {}, level::light).empty(), "an unknown lens builds nothing");
	const auto nan = std::numeric_limits<float>::quiet_NaN();
	require(build_map(width, height, {nan, 1.f, -1.f, 1.f}, level::light).empty(), "a broken lens builds nothing");
	std::cout << "light " << remaining_work(light) << ", strong " << remaining_work(strong) << '\n';
	return 0;
}
