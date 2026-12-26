#pragma once
namespace launcher_process
{
	void use_executable_directory();
	// Shows the text console, for people who start the game with -console.
	void open_console();
	// Quest Link can hold the game at half the headset rate (Asynchronous
	// Spacewarp). Runs Meta's own tool, out of sight and without waiting, when
	// quest-link-asw-off.txt sits next to the executable. Never throws.
	void disable_link_spacewarp() noexcept;
	void start_game(bool unlock_campaign);
}
