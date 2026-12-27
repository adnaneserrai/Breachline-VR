#pragma once
#include <cstddef>
#include <string>
#include <vector>

// Used by the "VR tutorials" page of the pause menu. LUI thread only.
namespace vr::gameplay::tutorials::menu
{
	bool available() noexcept;
	std::string title();
	std::vector<std::string> categories();
	std::vector<std::string> lessons(std::size_t category);
	// The lesson starts when the menu has closed.
	bool play(std::size_t category, std::size_t lesson) noexcept;
}
