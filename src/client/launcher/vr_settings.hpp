#pragma once
#include <string>

namespace launcher_vr_settings
{
	// JSON envelopes cross the WebView2 bridge; errors are shown in-page.
	std::string load();
	std::string save(const std::string& payload);
	std::string disable_risk_settings();
	// DLSS and FSR replace the game's own edge smoothing.
	std::string prepare_upscaler(); // Also returns the mode it replaced.
	std::string restore_antialiasing(const std::string& mode);
	std::string read_profile();
	void repair_risk_settings(const std::string& group);
	// Also used by direct -singleplayer starts that bypass the launcher UI.
	void initialize_startup_options(bool from_launcher);
}
