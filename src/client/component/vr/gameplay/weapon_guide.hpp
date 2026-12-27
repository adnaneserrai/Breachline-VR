#pragma once
#include "break_action_feed.hpp"
#include "cylinder_feed.hpp"
#include "detachable_magazine.hpp"
#include "gesture_figure.hpp"
#include "tube_feed.hpp"
#include "underbarrel_feed.hpp"
#include "component/game_text.hpp"

// Explains how to load and work each weapon, one step at a time. The state of
// the weapon decides the step, so the guide follows a player who does things
// in another order. Nothing here reads the engine.
namespace vr::gameplay::weapon_guide
{
	enum class step
	{
		none, bridge_open, cover_open, box_remove, box_insert, belt_lay, cover_close, bridge_close,
		handle, charge, slap, bolt_release, bolt, shell, pump, lever, break_open, break_load, break_close,
		cylinder_empty, cylinder_load, cylinder_close, rocket,
		launcher_open, launcher_load, launcher_close, gp25_load, module_shell, module_pump,
		module_fire, module_shot, gp25_fire, count
	};
	struct instruction
	{
		game_text::key text{};
		gesture_demo::gesture demo{};
	};
	constexpr instruction describe(step value) noexcept
	{
		using enum game_text::key;
		using gesture_demo::gesture;
		switch (value)
		{
		case step::bridge_open: return {guide_bridge_open, gesture::press_button};
		case step::cover_open: return {guide_cover_open, gesture::cover_open};
		case step::box_remove: return {guide_box_remove, gesture::box_remove};
		case step::box_insert: return {guide_box_insert, gesture::box_insert};
		case step::belt_lay: return {guide_belt_lay, gesture::belt_lay};
		case step::cover_close: return {guide_cover_close, gesture::cover_close};
		case step::bridge_close: return {guide_bridge_close, gesture::none};
		case step::handle: return {guide_handle, gesture::handle_pull};
		case step::charge: return {guide_handle, gesture::charge};
		case step::slap: return {guide_slap, gesture::none};
		case step::bolt_release: return {guide_bolt_release, gesture::press_button};
		case step::bolt: return {guide_bolt, gesture::bolt_cycle};
		case step::shell: return {guide_shell, gesture::shell_load};
		case step::pump: return {guide_pump, gesture::pump};
		case step::lever: return {guide_lever, gesture::lever};
		case step::break_open: return {guide_break_open, gesture::press_button};
		case step::break_load: return {guide_break_load, gesture::break_load};
		case step::break_close: return {guide_break_close, gesture::break_close};
		case step::cylinder_empty: return {guide_cylinder_empty, gesture::cylinder_empty};
		case step::cylinder_load: return {guide_cylinder_load, gesture::cylinder_load};
		case step::cylinder_close: return {guide_cylinder_close, gesture::cylinder_close};
		case step::rocket: return {guide_rocket, gesture::rocket_load};
		case step::launcher_open: return {guide_launcher_open, gesture::launcher_open};
		case step::launcher_load: return {guide_launcher_load, gesture::launcher_load};
		case step::launcher_close: return {guide_launcher_close, gesture::launcher_close};
		case step::gp25_load: return {guide_gp25_load, gesture::gp25_load};
		case step::module_shell: return {guide_module_shell, gesture::module_shell};
		case step::module_pump: return {guide_module_pump, gesture::module_pump};
		case step::module_fire: return {guide_module_fire, gesture::module_fire};
		case step::module_shot: return {guide_module_shot, gesture::module_shot};
		case step::gp25_fire: return {guide_gp25_fire, gesture::gp25_fire};
		case step::none:
		case step::count: break;
		}
		return {};
	}
	constexpr bool fires_module(step value) noexcept 
	{ return value == step::module_fire || value == step::module_shot || value == step::gp25_fire; }

	inline step next(const weapons::mechanics::rules& rules, const weapons::mechanics::state& s) noexcept
	{
		using namespace weapons;
		if (!mechanics::valid(rules, s)) return step::none;
		const bool rounds = s.magazine_inserted && s.magazine_rounds > 0;
		if (rules.belt_fed)
		{
			const auto reach_tray = [&](step then)
			{
				if (belt_feed::accessible(s.belt)) return then;
				return belt_feed::cover_available(s.belt, rules.belt_bridge) ? step::cover_open : step::bridge_open;
			};
			if (!rounds)
			{
				if (s.reserve_rounds <= 0 && s.magazine_hand == hand::none) return step::none;
				return reach_tray(s.magazine_inserted ? step::box_remove : step::box_insert);
			}
			if (!s.belt.laid) return reach_tray(step::belt_lay);
			if (s.belt.cover > 0) return step::cover_close;
			if (s.belt.bridge > 0) return step::bridge_close;
			return mechanics::ready(rules, s) ? step::none : step::handle;
		}
		if (mechanics::ready(rules, s)) return step::none;
		if (rules.feed == mechanics::feed_type::manual_bolt)
			return rounds || s.chamber_loaded || s.bolt.feeding ? step::bolt : step::none;
		// A chambered round only waits for the hand on the action.
		if (!rounds || s.chamber_loaded) return step::none;
		switch (s.action)
		{
		case action_state::closed: return step::charge;
		case action_state::locked_open: return rules.release_control ? step::bolt_release : step::charge;
		case action_state::latched_open: return step::slap;
		default: return step::none;
		}
	}
	inline step next(weapons::tube::rules rules, const weapons::tube::state& s) noexcept
	{
		using namespace weapons::tube;
		if (!valid(rules, s) || ready(rules, s)) return step::none;
		const step work = pumped(rules) ? step::pump : levered(rules) ? step::lever : step::charge;
		if (s.chamber) return work;
		if (s.stored > 0) return rotary(rules) ? step::none : work;
		if (s.reserve <= 0 && s.held_rounds <= 0) return step::none;
		// A lever weapon only takes a shell while it is open.
		return levered(rules) && s.phase == action::closed ? step::lever : step::shell;
	}
	inline step next(weapons::break_action::rules rules, const weapons::break_action::state& s) noexcept
	{
		using namespace weapons::break_action;
		if (!valid(rules, s) || ready(rules, s)) return step::none;
		const bool supply = s.reserve > 0 || s.held_rounds > 0;
		if (s.phase == action::closed) return supply ? step::break_open : step::none;
		if (s.phase != action::open) return step::none;
		return s.live ? step::break_close : supply ? step::break_load : step::none;
	}
	inline step next(weapons::cylinder::rules rules, const weapons::cylinder::state& s) noexcept
	{
		using namespace weapons::cylinder;
		if (!valid(rules, s) || ready(rules, s)) return step::none;
		const bool supply = s.reserve > 0 || s.held_rounds > 0;
		if (s.phase == action::closed) return supply ? step::break_open : step::none;
		if (s.phase != action::open) return step::none;
		if (s.live) return step::cylinder_close;
		if (s.spent) return step::cylinder_empty;
		return supply ? step::cylinder_load : step::none;
	}
	// The weapon under the barrel. When it is ready, the step explains how to fire it.
	inline step next(const weapons::underbarrel::state& s) noexcept
	{
		using namespace weapons::underbarrel;
		if (!valid(s)) return step::none;
		const bool supply = s.reserve > 0 || s.held > 0;
		if (ready(s)) return s.id.type == kind::gp25 ? step::gp25_fire : s.id.type == kind::shotgun ? step::module_shot : step::module_fire;
		switch (s.id.type)
		{
		case kind::m203:
			if (s.chamber) return step::launcher_close;
			if (!supply) return step::none;
			return s.open ? step::launcher_load : step::launcher_open;
		case kind::gp25: return supply ? step::gp25_load : step::none;
		case kind::shotgun:
			if (s.loaded > 0) return step::module_pump;
			return supply ? step::module_shell : step::none;
		default: return step::none;
		}
	}

	struct sample
	{
		std::uint64_t now_ms{};
		step primary{}, module{};
		std::uint64_t weapon{};
		int module_loaded{}; // Rounds in the second weapon, to see it fire.
		bool paused{}; // Another instruction has the stage.
	};
	class policy
	{
	public:
		static constexpr std::uint64_t longest_step_ms = 250;
		// Long enough that a player who knows the weapon sees nothing.
		static constexpr std::uint64_t delay_ms = 1200, stuck_ms = 10000;
		static constexpr std::uint64_t visible_ms = 30000, rest_ms = 15000;
		static constexpr int learned = 2;
		// How to fire the second weapon is an offer, not a need.
		static constexpr std::uint64_t offer_delay_ms = 4000, offer_visible_ms = 12000, offer_rest_ms = 45000;
		static constexpr int offers = 3;

		step update(const sample& value) noexcept
		{
			const auto elapsed = value.now_ms > last_ms_ ? std::min(value.now_ms - last_ms_, longest_step_ms) : 0;
			last_ms_ = value.now_ms;
			const bool same_weapon = value.weapon == weapon_;
			if (same_weapon && value.module_loaded < module_loaded_ && fires_module(module_)) fired_ = true;
			module_loaded_ = value.module_loaded;
			module_ = value.module;
			weapon_ = value.weapon;

			auto wanted = value.primary != step::none ? value.primary : value.module;
			if (fires_module(wanted) && (fired_ || offered_ >= offers * offer_visible_ms)) wanted = step::none;
			if (!same_weapon || wanted != current_)
			{
				// The next step of the same reload follows without a pause.
				const bool follows = same_weapon && shown_ && wanted != step::none && !fires_module(wanted);
				if (same_weapon && current_ != step::none && !fires_module(current_) && done_[index(current_)] < learned)
					++done_[index(current_)];
				current_ = wanted;
				waited_ = follows && done_[index(wanted)] < learned ? delay_ms : 0;
				shown_ = false;
			}
			else if (!value.paused) waited_ += elapsed;
			if (current_ == step::none || value.paused) return step::none;
			if (fires_module(current_))
			{
				const bool visible = waited_ >= offer_delay_ms &&
					(waited_ - offer_delay_ms) % (offer_visible_ms + offer_rest_ms) < offer_visible_ms;
				if (visible) offered_ += elapsed;
				return visible ? current_ : step::none;
			}
			const auto delay = done_[index(current_)] < learned ? delay_ms : stuck_ms;
			shown_ = waited_ >= delay && (waited_ - delay) % (visible_ms + rest_ms) < visible_ms;
			return shown_ ? current_ : step::none;
		}

	private:
		static constexpr std::size_t index(step value) noexcept { return std::size_t(value); }
		std::array<int, std::size_t(step::count)> done_{};
		step current_{}, module_{};
		std::uint64_t last_ms_{}, waited_{}, weapon_{}, offered_{};
		int module_loaded_{};
		bool shown_{}, fired_{};
	};
}
