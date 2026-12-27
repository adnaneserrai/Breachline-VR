#pragma once
#include "gesture_director.hpp"
#include "weapon_guide.hpp"
#include <span>

// The tutorials a player can watch again from the pause menu, and the player
// that runs them. The texts and demonstrations are those of the campaign, so an
// instruction exists only once. Nothing here reads the engine.
namespace vr::gameplay::tutorials
{
	using game_text::key;
	using gesture_demo::gesture;

	struct step
	{
		key text{};
		gesture demo{};
		key more{}; // A second instruction under the first one, if any.
	};
	inline constexpr std::size_t longest_lesson = 6;
	struct lesson
	{
		key title{};
		std::array<step, longest_lesson> steps{};
		constexpr std::size_t count() const noexcept
		{
			std::size_t n{};
			while (n < steps.size() && steps[n].demo != gesture::none) ++n;
			return n;
		}
	};
	struct category
	{
		key title{};
		std::span<const lesson> lessons;
	};

	constexpr step from(key text) noexcept { return {text, gesture_demo::demonstration(text)}; }
	constexpr step from(weapon_guide::step value) noexcept
	{
		const auto entry = weapon_guide::describe(value);
		return {entry.text, entry.demo};
	}

	namespace lists
	{
		using enum game_text::key;
		using weapon = weapon_guide::step;
		inline constexpr std::array basics{
			lesson{lesson_magazine_button, {from(help_reload_button)}},
			lesson{lesson_magazine_pull, {from(help_reload)}},
			lesson{lesson_chamber, {from(weapon::charge)}},
			lesson{lesson_aim, {from(trainer_ads)}},
			lesson{lesson_grenade, {from(trainer_frag)}},
			lesson{lesson_knife, {from(trainer_knife)}},
			lesson{lesson_stow, {from(trainer_sidearm)}},
			lesson{lesson_stance, {from(trainer_crouch), from(trainer_stand), from(trainer_prone)}},
			lesson{lesson_run, {from(trainer_sprint), from(trainer_jump)}},
		};
		inline constexpr std::array weapons{
			lesson{lesson_belt, {from(weapon::cover_open), from(weapon::box_remove), from(weapon::box_insert),
				from(weapon::belt_lay), from(weapon::cover_close), from(weapon::handle)}},
			lesson{lesson_pump, {from(weapon::shell), from(weapon::pump)}},
			lesson{lesson_bolt, {from(weapon::bolt)}},
			lesson{lesson_lever, {from(weapon::lever), from(weapon::shell)}},
			lesson{lesson_break, {from(weapon::break_open), from(weapon::break_load), from(weapon::break_close)}},
			lesson{lesson_revolver, {from(weapon::break_open), from(weapon::cylinder_empty),
				from(weapon::cylinder_load), from(weapon::cylinder_close)}},
			lesson{lesson_rocket, {from(weapon::rocket)}},
			lesson{lesson_lock, {from(help_lock)}},
			lesson{lesson_launcher, {from(weapon::launcher_open), from(weapon::launcher_load),
				from(weapon::launcher_close), from(weapon::module_fire)}},
			lesson{lesson_gp25, {from(weapon::gp25_load), from(weapon::gp25_fire)}},
			lesson{lesson_module, {from(weapon::module_shell), from(weapon::module_pump), from(weapon::module_shot)}},
		};
		inline constexpr std::array equipment{
			lesson{lesson_goggles, {from(nightvision_on), from(nightvision_off)}},
			lesson{lesson_claymore, {from(claymore_place)}},
			lesson{lesson_c4, {from(c4_draw), from(c4_detonate)}},
			lesson{lesson_sensor, {from(heartbeat_fold)}},
			lesson{lesson_notebook, {from(notebook_open), from(notebook_control)}},
			lesson{lesson_designator, {from(designator_draw), from(designator_target)}},
			lesson{lesson_flare, {from(signal_flare)}},
		};
		inline constexpr std::array missions{
			lesson{lesson_climb, {from(help_climb)}},
			lesson{lesson_leap, {step{trainer_sprint, gesture::leap, trainer_jump}}},
			lesson{lesson_rope, {from(rappel_attach), from(rappel_brake)}},
			lesson{lesson_snowmobile, {from(snowmobile_drive), from(snowmobile_fire)}},
			lesson{lesson_turret, {from(help_turret)}},
			lesson{lesson_sniper, {from(fixed_sniper_zoom)}},
		};
	}
	inline constexpr std::array categories{
		category{key::tutorials_basics, lists::basics},
		category{key::tutorials_weapons, lists::weapons},
		category{key::tutorials_equipment, lists::equipment},
		category{key::tutorials_missions, lists::missions},
	};
	constexpr const lesson* find(std::size_t group, std::size_t index) noexcept
	{
		return group < categories.size() && index < categories[group].lessons.size() ?
			&categories[group].lessons[index] : nullptr;
	}

	// Plays one lesson after the menu has closed. Opening a menu ends it.
	class replay
	{
	public:
		static constexpr std::uint64_t single_ms = 24000, step_ms = 11000, longest_frame_ms = 250;
		// A loading screen or a cut may stop the VR picture for a moment.
		static constexpr std::uint64_t absent_ms = 5000;
		struct view
		{
			const lesson* source{};
			std::size_t index{}, count{};
			const step& current() const noexcept { return source->steps[index]; }
			explicit operator bool() const noexcept { return source != nullptr; }
		};

		void choose(const lesson* value) noexcept
		{
			lesson_ = value && value->count() ? value : nullptr;
			started_ = false;
			played_ = absent_ = 0;
		}
		// `ready`: a mission is loaded and drawn in VR.
		view update(std::uint64_t now_ms, bool ready, bool menu) noexcept
		{
			const auto elapsed = now_ms > last_ms_ ? std::min(now_ms - last_ms_, longest_frame_ms) : 0;
			last_ms_ = now_ms;
			if (!lesson_) return {};
			absent_ = ready ? 0 : absent_ + elapsed;
			if (absent_ > absent_ms || (menu && started_))
			{
				lesson_ = nullptr;
				return {};
			}
			if (!ready || menu) return {}; // It was just chosen in the menu.
			if (started_) played_ += elapsed;
			started_ = true;
			const auto count = lesson_->count();
			const auto index = std::size_t(played_ / (count == 1 ? single_ms : step_ms));
			if (index >= count)
			{
				lesson_ = nullptr;
				return {};
			}
			return {lesson_, index, count};
		}

	private:
		const lesson* lesson_{};
		bool started_{};
		std::uint64_t last_ms_{}, played_{}, absent_{};
	};
}
