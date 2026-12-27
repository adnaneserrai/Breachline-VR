#pragma once
#include <string>
#include <filesystem>
#include <fstream>
#include "../game/build.hpp"

namespace game_data
{
	// Any game build with a known memory layout is accepted, whatever its file size.
	inline constexpr std::uintmax_t minimum_binary_size = 0x100000;
	inline constexpr std::uintmax_t maximum_binary_size = 0x8000000;

	inline bool supported_binary_size(const std::uintmax_t size) noexcept
	{
		return size >= minimum_binary_size && size <= maximum_binary_size;
	}

	inline std::string get_game_binary_path()
	{
		return std::ifstream("MW2CR.exe").good() ? "MW2CR.exe" : "h2_sp64_bnet_ship.exe";
	}

	// Match the loader's supported builds without loading the game or allocating
	// its full image. A missing profile alone never identifies an installation.
	inline bool is_game_directory_available() noexcept
	{
		try
		{
			const auto path = get_game_binary_path();
			if (!std::filesystem::is_regular_file(path) || !supported_binary_size(std::filesystem::file_size(path))) return false;
			return game_build::identify_file(path).has_value();
		}
		catch (...) { return false; }
	}

	// Launcher reads the same profile that the game will initialize and use.
	std::string get_config_file_path();
	std::string get_config_source_path();
	void initialize_players_folder();
}
