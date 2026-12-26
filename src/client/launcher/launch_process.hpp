#pragma once
namespace launcher_process
{
	void use_executable_directory();
	// Shows the text console, for people who start the game with -console.
	void open_console();
	void start_game(bool unlock_campaign);
}
