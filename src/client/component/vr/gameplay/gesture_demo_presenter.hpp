#pragma once
#include "gesture_figure.hpp"
#include "component/game_text.hpp"

namespace vr::gameplay::gesture_demo
{
	// Call on every frame an instruction is drawn. The matching animated hands
	// appear beside it, or nothing when the gesture needs no demonstration.
	void instruction_shown(game_text::key message, bool from_mission) noexcept;
	// The Cliffhanger gap needs two gestures in a row, so it has its own scene.
	void leap_shown() noexcept;
	// One step of the weapon guide.
	void guide_shown(gesture value) noexcept;
	// A tutorial the player chose in the menu. It plays even with the gesture help
	// turned off, and takes the stage from every other demonstration.
	void replay_shown(gesture value) noexcept;
	// The mission itself shows the text for the grenade launcher right now.
	bool launcher_explained() noexcept;
	// In the training camp the reload comes `first`, before other gestures.
	void reload_shown(bool first) noexcept;
	// Whether the held weapon drops its magazine with a button. Call it before the
	// instructions of a frame: it chooses which reload is demonstrated.
	void magazine_button(bool drops) noexcept;
}
