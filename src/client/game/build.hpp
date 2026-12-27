#pragma once
#include <atomic>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <optional>
#include <span>

// One client runs on several builds of the game. Code and read-only data sit at
// the same addresses in all supported builds; only the writable data section
// moves, as a block. Addresses in the source are those of build 1.1.2.1279292.
// Every address inside the data section must go through game_build::data().
// See docs/game-builds.md.
namespace game_build
{
	inline constexpr std::uintptr_t image_base = 0x140000000;
	inline constexpr std::uintptr_t reference_data_begin = 0x140BE7000;
	inline constexpr std::int64_t maximum_shift = 0x100000;

	struct layout
	{
		std::int64_t data_shift{};
		std::uint32_t timestamp{};
		// Listed below. Other builds are accepted from their section table and
		// still have to pass the code check once the game is in memory.
		bool listed{};
	};

	struct listed_build
	{
		std::uint32_t timestamp;
		std::int64_t data_shift;
	};

	inline constexpr std::array listed_builds{
		listed_build{0x5EAB60CD, 0},      // April 2020, 1.1.2.1279292
		listed_build{0x6023ED08, 0x1000}, // February 2021
	};

	namespace detail
	{
		template <class T> std::optional<T> field(const std::span<const char> bytes, const std::size_t offset)
		{
			if (offset > bytes.size() || sizeof(T) > bytes.size() - offset) return std::nullopt;
			T value{};
			std::memcpy(&value, bytes.data() + offset, sizeof(value));
			return value;
		}
	}

	// Reads the PE headers only. An empty result means that this file is not a
	// build the client can run.
	inline std::optional<layout> identify(const std::span<const char> bytes)
	{
		using detail::field;
		const auto pe = field<std::uint32_t>(bytes, 0x3C);
		if (field<std::uint16_t>(bytes, 0) != std::uint16_t{0x5A4D} || !pe || *pe > 0x10000) return std::nullopt;
		const std::size_t optional_header = std::size_t{*pe} + 24;
		const auto sections = field<std::uint16_t>(bytes, *pe + std::size_t{6});
		const auto timestamp = field<std::uint32_t>(bytes, *pe + std::size_t{8});
		const auto optional_size = field<std::uint16_t>(bytes, *pe + std::size_t{20});
		if (field<std::uint32_t>(bytes, *pe) != std::uint32_t{0x4550} ||
			field<std::uint16_t>(bytes, *pe + std::size_t{4}) != std::uint16_t{0x8664} ||
			field<std::uint16_t>(bytes, optional_header) != std::uint16_t{0x20B} ||
			field<std::uint64_t>(bytes, optional_header + 24) != std::uint64_t{image_base} ||
			!sections || !timestamp || !optional_size) return std::nullopt;

		for (const auto& build : listed_builds)
			if (build.timestamp == *timestamp) return layout{build.data_shift, *timestamp, true};

		bool code{};
		for (std::size_t i = 0; i < *sections; ++i)
		{
			const auto section = optional_header + *optional_size + i * 40;
			const auto name = field<std::array<char, 8>>(bytes, section);
			const auto size = field<std::uint32_t>(bytes, section + 8);
			const auto address = field<std::uint32_t>(bytes, section + 12);
			if (!name || !size || !address) return std::nullopt;
			if (*name == std::array<char, 8>{'.', 't', 'e', 'x', 't'} && *address == 0x1000)
				code = *size >= 0x900000;
			if (*name != std::array<char, 8>{'.', 'd', 'a', 't', 'a'}) continue;
			const auto shift = static_cast<std::int64_t>(image_base + *address) -
				static_cast<std::int64_t>(reference_data_begin);
			if (!code || shift % 0x1000 || shift > maximum_shift || shift < -maximum_shift) return std::nullopt;
			return layout{shift, *timestamp, false};
		}
		return std::nullopt;
	}

	template <class Path> std::optional<layout> identify_file(const Path& path)
	{
		std::ifstream file(path, std::ios::binary);
		std::array<char, 0x2000> header{};
		if (!file) return std::nullopt;
		file.read(header.data(), header.size());
		return identify(std::span(header.data(), static_cast<std::size_t>(file.gcount())));
	}

	namespace detail
	{
		inline constexpr auto unknown_shift = (std::numeric_limits<std::int64_t>::min)();
		inline constinit std::atomic<std::int64_t> data_shift{unknown_shift};
	}

	// Decided once, from the executable in the current directory. Constants with
	// static storage are initialized before main, so this cannot wait for the loader.
	// The loader compares it with the file it maps.
	inline std::int64_t data_shift() noexcept
	{
		auto shift = detail::data_shift.load(std::memory_order_relaxed);
		if (shift != detail::unknown_shift) return shift;
		shift = 0;
		try
		{
			auto found = identify_file("MW2CR.exe");
			if (!found) found = identify_file("h2_sp64_bnet_ship.exe");
			if (found) shift = found->data_shift;
		}
		catch (...) {}
		detail::data_shift.store(shift, std::memory_order_relaxed);
		return shift;
	}

	// Addresses outside the data section are returned unchanged.
	[[nodiscard]] inline std::uintptr_t data(const std::uintptr_t address) noexcept
	{
		return address >= reference_data_begin && address < image_base + 0x12000000
			? address + static_cast<std::uintptr_t>(data_shift()) : address;
	}
}
