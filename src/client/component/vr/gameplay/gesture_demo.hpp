#pragma once
#include "gesture_figure.hpp"
#include "weapon_demo.hpp"

// The scenes of the gesture help, and where they stand in front of the player.
namespace vr::gameplay::gesture_demo
{
	inline double period(gesture value) noexcept
	{
		switch (value)
		{
		case gesture::climb: return 4.4;
		case gesture::leap: return 3.6;
		case gesture::reload:
		case gesture::reload_button: return 5.0;
		case gesture::grenade:
		case gesture::box_insert:
		case gesture::shell_load:
		case gesture::break_load:
		case gesture::cylinder_load:
		case gesture::rocket_load:
		case gesture::launcher_load:
		case gesture::gp25_load:
		case gesture::module_shell:
		case gesture::flare:
		case gesture::stow:
		case gesture::belly: return 5.0;
		case gesture::prone: return 3.2;
		case gesture::cover_open:
		case gesture::box_remove:
		case gesture::belt_lay:
		case gesture::cover_close:
		case gesture::handle_pull:
		case gesture::charge:
		case gesture::launcher_open:
		case gesture::launcher_close: return 3.6;
		case gesture::bolt_cycle:
		case gesture::module_fire:
		case gesture::module_shot:
		case gesture::gp25_fire: return 4.6;
		case gesture::pump:
		case gesture::module_pump:
		case gesture::lever:
		case gesture::break_close:
		case gesture::cylinder_empty:
		case gesture::cylinder_close: return 3.2;
		default: return 2.6;
		}
	}
	// What a scene shows, and from where.
	enum class scene
	{
		front, // Controllers in front of the player at life size, ready to copy.
		mannequin, // Reaches a pocket, so it needs the body for scale.
		loading, // The same from the other side, where the loading hand is.
		weapon, // A weapon on its own.
		weapon_right // The same from the other side.
	};
	inline scene scene_of(gesture value) noexcept
	{
		switch (value)
		{
		case gesture::reload:
		case gesture::reload_button:
		case gesture::grenade:
		case gesture::knife:
		case gesture::goggles_down:
		case gesture::goggles_up:
		case gesture::belly:
		case gesture::stow: return scene::mannequin;
		case gesture::box_insert:
		case gesture::shell_load:
		case gesture::break_load:
		case gesture::cylinder_load:
		case gesture::rocket_load:
		case gesture::launcher_load:
		case gesture::gp25_load:
		case gesture::module_shell: return scene::loading;
		case gesture::cover_open:
		case gesture::box_remove:
		case gesture::belt_lay:
		case gesture::cover_close:
		case gesture::handle_pull:
		case gesture::charge:
		case gesture::pump:
		case gesture::lever:
		case gesture::break_close:
		case gesture::cylinder_empty:
		case gesture::cylinder_close:
		case gesture::module_fire:
		case gesture::module_shot:
		case gesture::gp25_fire:
		case gesture::module_pump:
		case gesture::launcher_open:
		case gesture::launcher_close: return scene::weapon;
		case gesture::bolt_cycle: return scene::weapon_right;
		default: return scene::front;
		}
	}

	namespace detail
	{
		inline void climb(figure& out, const models& source, float t) noexcept
		{
			// The picks hide the trigger from behind, so a large controller shows it.
			const anchor detail{{.52f, 0, -.32f}, yaw_left(105), 2};
			const input press{.trigger = pulse(t, .13f, .20f, .70f, .76f), .grip = 1, .shows_trigger = true};
			add_controller(out, source, detail, false, press);
			add_cues(out, source, detail, false, press);
			for (const bool left : {false, true})
			{
				const float p = std::fmod(t + (left ? .5f : 0.f), 1.f), side = left ? .17f : -.17f;
				const std::array keys{key{0, {.42f, side, .10f}, 0}, key{.11f, {.38f, side, .16f}, 30},
					key{.19f, {.52f, side, .17f}, -4}, key{.72f, {.52f, side, -.16f}, -4},
					key{.80f, {.42f, side, -.14f}, 8}, key{1, {.42f, side, .10f}, 0}};
				const auto grip = sample(keys, p);
				const input state{.trigger = pulse(p, .13f, .20f, .70f, .76f), .grip = 1};
				add_controller(out, source, grip, left, state);
				out.add(mesh::pick, paint::object, layer::object, 0, grip);
				// A bead marks the point that holds while the trigger is pressed.
				const auto bite = spatial_math::transform_point(grip, {.145f, 0, .258f});
				if (state.trigger > .5f) out.add(bite, bite, .014f, .014f, paint::active, layer::object);
			}
		}
		// One controller, large, with its stick facing the player.
		inline void stick(figure& out, const models& source, bool left, const input& state, float size, vec at) noexcept
		{
			const anchor grip{at, spatial_math::multiply(yaw_left(left ? -10.f : 10.f), pitch_up(-14)), size};
			add_controller(out, source, grip, left, state);
			const auto& base = source.sticks[left];
			const auto place = [&](vec v)
			{
				return spatial_math::transform_point(grip, transform(from_grip_space, spatial_math::transform_point(base, v)));
			};
			const float line = .0022f * size;
			if (state.click > .3f)
			{
				// A ring around the stick means a click.
				add_ring(out, source, grip, left, {0, .013f, 0}, .021f, line);
			}
			else if (std::abs(state.stick) > .3f)
			{
				// An arrow beside the thumb means a push.
				const float d = state.stick > 0 ? -1.f : 1.f, x = left ? -.027f : .027f, reach = .010f + .008f * std::abs(state.stick);
				const vec end{x, .016f, d * reach}, start{x, .016f, -d * .014f};
				out.add(place(start), place(end), line, line, paint::active, layer::controller);
				for (const float w : {-1.f, 1.f})
					out.add(place({x + w * .008f, .016f, end[2] - d * .008f}), place(end), line, line, paint::active,
						layer::controller);
			}
		}
		inline void leap(figure& out, const models& source, float t) noexcept
		{
			// Run first: push and click the left stick. Then click the right one.
			stick(out, source, true, {.stick = pulse(t, .04f, .16f, .90f, .98f), .click = pulse(t, .22f, .27f, .36f, .41f),
				.shows_stick = true}, 2.f, {.60f, .17f, 0});
			stick(out, source, false, {.click = pulse(t, .58f, .63f, .74f, .79f), .shows_stick = true}, 2.f, {.60f, -.17f, 0});
		}

		// Some weapons drop the magazine at the press of a button. From the others
		// the free hand pulls it out.
		inline void reload(figure& out, const models& source, float t, bool button) noexcept
		{
			const anchor right{{.26f, -.12f, -.30f}, pitch_up(4)};
			const vec grip = spatial_math::transform_point(right, old_grip);
			const auto gun = [&](vec v) { return spatial_math::add(grip, v); };
			// Generic rifle: the instruction covers every magazine weapon.
			out.add(mesh::rifle, paint::object, layer::object, 0, {grip});
			// Magazine positions are its top end; the hand holds it from below.
			const vec seated = gun({.095f, 0, .020f}), pulled = gun({.11f, .03f, -.17f}), pocket{.12f, .085f, -.55f};
			const vec below = gun({.095f, 0, -.10f}), rest = gun({.21f, .02f, .035f});
			const bool old_magazine = t < .30f, carried = t >= .46f && t < .78f;
			vec hand = seated;
			if (button && t < .46f) hand = mix(rest, pocket, ramp(t, .22f, .42f));
			else if (t < .10f) hand = mix(rest, seated, ramp(t, 0, .10f));
			else if (t < .24f) hand = mix(seated, pulled, ramp(t, .10f, .24f));
			else if (t < .46f) hand = mix(pulled, pocket, ramp(t, .26f, .42f));
			else if (t < .68f) hand = mix(pocket, below, ramp(t, .48f, .66f));
			else if (t < .78f) hand = mix(below, seated, ramp(t, .68f, .76f));
			else hand = mix(seated, rest, ramp(t, .82f, .95f));
			vec magazine = seated;
			if (old_magazine)
			{
				magazine = hand;
				const float fall = t - .10f;
				if (button) magazine = fall > 0 ? spatial_math::add(seated, {.05f * fall, 0, -25 * fall * fall}) : seated;
				else if (t < .10f) magazine = seated;
				else if (t > .24f) magazine = spatial_math::add(pulled, {0, 0, -5.f * (t - .24f) * (t - .24f) * 25});
			}
			else if (carried) magazine = hand;
			if (old_magazine || t >= .46f)
				out.add(mesh::magazine, paint::object, layer::object, pulse(t, .06f, .10f, .78f, .82f), {magazine});
			const float pinching = std::max(button ? 0.f : pulse(t, .07f, .10f, .23f, .26f), pulse(t, .42f, .46f, .77f, .80f));
			const vec held = spatial_math::add(hand, {.018f, 0, -.085f});
			const quat turn = spatial_math::multiply(yaw_left(-28), pitch_up(14));
			const anchor left{spatial_math::sub(held, spatial_math::rotate(turn, mirrored(old_grip, true))), turn};
			const input state{.trigger = pinching, .shows_trigger = !button || (t > .20f && t < .84f)};
			const input holding{.grip = 1, .button = button ? pulse(t, .03f, .09f, .15f, .21f) : 0.f,
				.shows_button = button};
			mannequin(out, source, right, holding, left, state, pulse(t, .26f, .30f, .46f, .52f));
			if (button) add_close_up(out, source, false, holding);
			add_close_up(out, source, true, state, button ? .46f : .16f);
		}
		inline void grenade(figure& out, const models& source, float t) noexcept
		{
			// Take it from the chest, pull the pin with the other hand, throw.
			const vec chest{.12f, .035f, -.36f};
			const std::array right_keys{key{0, {.24f, -.16f, -.40f}, 0, 10}, key{.12f, {.055f, -.040f, -.36f}, 10, 40},
				key{.18f, {.055f, -.040f, -.36f}, 10, 40}, key{.32f, {.24f, -.07f, -.24f}, 15, 15},
				key{.50f, {.24f, -.07f, -.24f}, 15, 15}, key{.66f, {-.06f, -.27f, .06f}, 95, 0},
				key{.74f, {.36f, -.17f, .02f}, 10, 0}, key{.86f, {.38f, -.15f, -.12f}, -25, 0},
				key{1, {.24f, -.16f, -.40f}, 0, 10}};
			const std::array left_keys{key{0, {.20f, .18f, -.46f}, 0, -10}, key{.24f, {.20f, .18f, -.46f}, 0, -10},
				key{.36f, {.255f, .085f, -.185f}, 5, -62}, key{.40f, {.255f, .085f, -.185f}, 5, -62},
				key{.50f, {.20f, .24f, -.20f}, 5, -40}, key{.72f, {.20f, .18f, -.46f}, 0, -10}};
			const auto right = sample(right_keys, t), left = sample(left_keys, t);
			const input throwing{.grip = pulse(t, .12f, .16f, .72f, .75f), .shows_grip = true};
			const input pinning{.trigger = pulse(t, .34f, .39f, .54f, .58f), .shows_trigger = t > .22f && t < .62f};
			const bool held = t > .13f && t < .73f;
			const vec center = spatial_math::add(old_grip, {.030f, .004f, .040f});
			vec body = spatial_math::transform_point(right, center);
			if (!held && t >= .73f)
			{
				const float s = (t - .73f) * 5;
				const auto released = spatial_math::transform_point(sample(right_keys, .73f), center);
				body = spatial_math::add(released, {s * .75f, 0, s * .25f - s * s * .45f});
			}
			else if (!held) body = chest;
			if (t < .92f) out.add(mesh::grenade, paint::object, layer::object, t < .16f ? .5f : 0.f, {body});
			if (t > .13f && t < .56f)
				out.add(mesh::pin, paint::object, layer::object, 1,
					{pinning.trigger > .5f && t > .40f ? spatial_math::transform_point(left, mirrored({.120f, .035f, .026f}, true))
						: spatial_math::add(body, {0, .020f, .045f})});
			mannequin(out, source, right, throwing, left, pinning, 0, 1 - ramp(t, .12f, .20f));
			add_close_up(out, source, false, throwing);
			add_close_up(out, source, true, pinning, .46f);
		}
		inline void knife(figure& out, const models& source, float t) noexcept
		{
			const std::array right_keys{key{0, {.24f, -.16f, -.40f}, 0, 10}, key{.22f, {.055f, -.040f, -.36f}, 10, 40},
				key{.30f, {.055f, -.040f, -.36f}, 10, 40}, key{.52f, {.12f, -.22f, -.12f}, 25, 0},
				key{.64f, {.42f, -.10f, -.20f}, -50, 10}, key{.80f, {.42f, -.10f, -.20f}, -50, 10},
				key{1, {.24f, -.16f, -.40f}, 0, 10}};
			const auto right = sample(right_keys, t);
			const input state{.grip = pulse(t, .22f, .27f, .90f, .95f), .shows_grip = true};
			if (t > .23f && t < .94f)
				out.add(mesh::knife, paint::object, layer::object, .25f,
					{spatial_math::transform_point(right, old_grip), right.rotation});
			mannequin(out, source, right, state, {{.20f, .18f, -.46f}, yaw_left(-10)}, {}, 0, 1 - ramp(t, .24f, .32f));
			add_close_up(out, source, false, state);
		}
		inline void goggles(figure& out, const models& source, float t, bool lower) noexcept
		{
			const float travel = ramp(t, .34f, .60f), down = lower ? travel : 1 - travel;
			const vec raised{.125f, 0, .165f}, worn{.125f, 0, .040f};
			const vec at = mix(raised, worn, down);
			const anchor away{{.24f, -.17f, -.38f}, yaw_left(8)};
			const vec reach = spatial_math::add(at, {-.012f, -.125f, -.018f});
			const float held = pulse(t, .06f, .28f, .70f, .94f), gripping = pulse(t, .27f, .32f, .63f, .68f);
			out.add(mesh::goggles, paint::object, layer::object, .4f + .6f * gripping, {at, pitch_up(55 * (1 - down))});
			const anchor right{mix(away.position, reach, held),
				spatial_math::multiply(yaw_left(8 + 38 * held), pitch_up(20 * held))};
			const input state{.trigger = gripping, .grip = gripping, .shows_trigger = true, .shows_grip = true};
			mannequin(out, source, right, state, {{.20f, .18f, -.46f}, yaw_left(-10)}, {});
			add_close_up(out, source, false, state);
		}
		// One large controller, turned to show the control under the fingers.
		inline anchor turned(float reach, float turn = 62) noexcept
		{
			return {{.60f, -.10f - .10f * (1 - reach), 0}, spatial_math::multiply(yaw_left(turn), pitch_up(-10)), 2.2f};
		}
		// B on the right controller, Y on the left one.
		inline void press_button(figure& out, const models& source, float t) noexcept
		{
			const input state{.grip = 1, .button = pulse(t, .26f, .36f, .58f, .68f), .shows_button = true};
			const anchor at{{.60f, 0, 0}, spatial_math::multiply(yaw_left(12), pitch_up(28)), 2.2f};
			add_controller(out, source, at, false, state);
			add_cues(out, source, at, false, state);
		}
		inline void belly(figure& out, const models& source, float t) noexcept
		{
			// Take the device from the belt, bring it up, use its trigger.
			const vec pocket{.055f, -.020f, -.62f};
			const std::array right_keys{key{0, {.24f, -.16f, -.46f}, 0, 10}, key{.16f, pocket, 0, 30},
				key{.24f, pocket, 0, 30}, key{.50f, {.26f, -.10f, -.30f}, 8, 6}, key{.88f, {.26f, -.10f, -.30f}, 8, 6},
				key{1, {.24f, -.16f, -.46f}, 0, 10}};
			const auto right = sample(right_keys, t);
			const input state{.trigger = pulse(t, .60f, .66f, .74f, .80f), .grip = pulse(t, .16f, .22f, .88f, .93f),
				.shows_trigger = t > .54f && t < .84f, .shows_grip = t <= .54f || t >= .84f};
			const anchor kept{spatial_math::add(pocket, {.080f, .030f, .020f}), {0, 0, 0, 1}, .55f};
			auto item = kept;
			if (t > .20f && t < .90f)
				item = {spatial_math::transform_point(right, {.110f, .030f, .030f}), right.rotation, .55f};
			out.add(mesh::ammo_box, paint::object, layer::object, .5f, item);
			mannequin(out, source, right, state, {{.20f, .18f, -.46f}, yaw_left(-10)}, {});
			add_close_up(out, source, false, state);
		}
		inline void stow(figure& out, const models& source, float t) noexcept
		{
			// Over the shoulder, then open the hand.
			const std::array right_keys{key{0, {.26f, -.12f, -.30f}, 4}, key{.12f, {.26f, -.12f, -.30f}, 4},
				key{.34f, {.16f, -.27f, -.02f}, 70}, key{.52f, {-.08f, -.23f, -.02f}, 118}, key{.72f, {-.08f, -.23f, -.02f}, 118},
				key{.90f, {.24f, -.18f, -.38f}, 6}, key{1, {.26f, -.12f, -.30f}, 4}};
			const input state{.grip = 1 - pulse(t, .58f, .64f, .97f, 1), .shows_grip = true};
			const auto held = [&](float at)
			{
				const auto wrist = sample(right_keys, at);
				return anchor{spatial_math::transform_point(wrist, old_grip), wrist.rotation};
			};
			out.add(mesh::rifle, paint::object, layer::object, .25f, held(std::min(t, .60f)));
			mannequin(out, source, sample(right_keys, t), state, {{.20f, .18f, -.46f}, yaw_left(-10)}, {});
			add_close_up(out, source, false, state);
		}
		inline void flare(figure& out, const models& source, float t) noexcept
		{
			// One hand keeps the tube, the other pulls off the cap.
			const float pulled = ramp(t, .44f, .62f), held = pulse(t, .26f, .34f, .86f, .92f);
			const vec tube{.62f, .045f, 0};
			const quat across = yaw_left(-90);
			const auto place = [&](float x) { return spatial_math::add(tube, spatial_math::rotate(across, {x, 0, 0})); };
			out.add(mesh::flare, paint::object, layer::object, 0, {tube, across, 1.3f});
			out.add(mesh::flare_cap, paint::object, layer::object, .35f + .65f * held, {place(.128f + .11f * pulled), across, 1.3f});
			if (pulled > .9f) out.add(place(.135f), place(.150f), .012f, .024f, paint::active, layer::object);
			const input keeping{.grip = 1}, pulling{.grip = held, .shows_grip = true};
			add_controller(out, source, {place(-.045f), pitch_up(-10), 1.3f}, true, keeping);
			const float closing = pulse(t, .02f, .24f, .94f, 1);
			const anchor right{spatial_math::add(place(.140f + .11f * pulled), {-.03f * (1 - closing), -.12f * (1 - closing), 0}),
				pitch_up(-10), 1.3f};
			add_controller(out, source, right, false, pulling);
			add_cues(out, source, right, false, pulling);
		}
		inline void grab(figure& out, const models& source, float t, bool trigger, bool with_rope = true) noexcept
		{
			const float closed = pulse(t, trigger ? .20f : .34f, trigger ? .32f : .46f, .84f, .94f);
			const auto at = trigger ? turned(1, 105) : turned(pulse(t, .02f, .30f, .92f, 1));
			input state{.shows_trigger = trigger, .shows_grip = !trigger};
			(trigger ? state.trigger : state.grip) = closed;
			if (trigger) state.grip = 1;
			auto rope = turned(1);
			rope.rotation = {0, 0, 0, 1};
			if (with_rope) out.add(mesh::rope, paint::object, layer::object, trigger ? 0.f : .3f * closed, rope);
			add_controller(out, source, at, false, state);
			add_cues(out, source, at, false, state);
		}
		inline void fire(figure& out, const models& source, float t) noexcept
		{
			const input state{.trigger = pulse(t, .30f, .38f, .62f, .72f), .grip = 1, .shows_trigger = true};
			const auto at = turned(1, 105);
			add_controller(out, source, at, false, state);
			add_cues(out, source, at, false, state);
		}
	}

	inline figure pose(const models& source, gesture value, double seconds, bool left_handed = false) noexcept
	{
		figure out;
		const float t = phase(seconds, period(value));
		// A single push or click of one stick, held long enough to read.
		const float tap = detail::pulse(t, .24f, .34f, .60f, .70f), hold = detail::pulse(t, .14f, .24f, .84f, .92f);
		const auto stick = [&](bool left, float push, float click)
		{ detail::stick(out, source, left, {.stick = push, .click = click, .shows_stick = true}, 2.4f, {.60f, 0, 0}); };
		switch (value)
		{
		case gesture::none: break;
		case gesture::climb: detail::climb(out, source, t); break;
		case gesture::leap: detail::leap(out, source, t); break;
		case gesture::reload: detail::reload(out, source, t, false); break;
		case gesture::reload_button: detail::reload(out, source, t, true); break;
		case gesture::grenade: detail::grenade(out, source, t); break;
		case gesture::knife: detail::knife(out, source, t); break;
		case gesture::grab: detail::grab(out, source, t, false); break;
		case gesture::squeeze: detail::grab(out, source, t, true); break;
		case gesture::goggles_down: detail::goggles(out, source, t, true); break;
		case gesture::goggles_up: detail::goggles(out, source, t, false); break;
		case gesture::sprint: stick(true, hold, tap); break;
		case gesture::jump: stick(false, 0, tap); break;
		case gesture::crouch: stick(false, -tap, 0); break;
		case gesture::stand: stick(false, tap, 0); break;
		case gesture::prone: stick(false, -hold, 0); break;
		case gesture::fire: detail::fire(out, source, t); break;
		case gesture::press_button: detail::press_button(out, source, t); break;
		case gesture::cover_open: weapon_demo::cover(out, source, t, true); break;
		case gesture::box_remove: weapon_demo::remove_box(out, source, t); break;
		case gesture::box_insert:
			weapon_demo::load(out, source, t, {mesh::ammo_box, {{.050f, .052f, .008f}}, {0, .13f, -.04f}, {0, .050f, -.030f}},
				[&](const anchor& gun) { weapon_demo::add_machinegun(out, gun, {.cover = 1, .has_box = false}); });
			break;
		case gesture::belt_lay: weapon_demo::lay_belt(out, source, t); break;
		case gesture::cover_close: weapon_demo::cover(out, source, t, false); break;
		case gesture::handle_pull: weapon_demo::pull_handle(out, source, t, false); break;
		case gesture::charge: weapon_demo::pull_handle(out, source, t, true); break;
		case gesture::bolt_cycle: weapon_demo::cycle_bolt(out, source, t); break;
		case gesture::shell_load:
			weapon_demo::load(out, source, t, {mesh::shell, {{.085f, 0, .022f}}, {0, .02f, -.10f}, {-.030f, .012f, -.045f}},
				[&](const anchor& gun) { weapon_demo::add_shotgun(out, gun, 0, 0); });
			break;
		case gesture::pump: weapon_demo::slide(out, source, t, true, true); break;
		case gesture::lever: weapon_demo::cycle_lever(out, source, t); break;
		case gesture::break_load:
		{
			const auto barrel = weapon_demo::barrel_pose(1);
			const auto seat = spatial_math::compose(barrel, {{.030f, 0, .036f}});
			weapon_demo::load(out, source, t, {mesh::shell, {seat.position, seat.rotation, 1.3f},
				spatial_math::rotate(seat.rotation, {-.11f, .03f, .02f}), {-.040f, .030f, .020f}},
				[&](const anchor& gun) { weapon_demo::add_break_action(out, gun, 1, 0); });
			break;
		}
		case gesture::break_close: weapon_demo::close_break_action(out, source, t); break;
		case gesture::cylinder_empty: weapon_demo::empty_cylinder(out, source, t); break;
		case gesture::cylinder_load:
			weapon_demo::load(out, source, t, {mesh::speedloader, {spatial_math::add(weapon_demo::cylinder_place(1), {-.038f, 0, 0})},
				{-.070f, .05f, 0}, {-.050f, .040f, -.015f}},
				[&](const anchor& gun) { weapon_demo::add_revolver(out, gun, 1, 0); });
			break;
		case gesture::cylinder_close: weapon_demo::close_cylinder(out, source, t, left_handed); break;
		case gesture::rocket_load:
			weapon_demo::load(out, source, t, {mesh::rocket, {{.118f, 0, .075f}}, {.20f, .02f, 0}, {-.020f, .040f, -.050f},
				{.10f, -.12f, -.24f}},
				[&](const anchor& gun) { out.add(mesh::rpg, paint::object, layer::object, 0, gun); });
			break;
		case gesture::module_fire: weapon_demo::fire_module(out, source, t, true, false); break;
		case gesture::module_shot: weapon_demo::fire_module(out, source, t, true, true); break;
		case gesture::gp25_fire: weapon_demo::fire_module(out, source, t, false, false); break;
		case gesture::launcher_open: weapon_demo::slide(out, source, t, false, true); break;
		case gesture::launcher_load:
			weapon_demo::load(out, source, t, {mesh::launcher_round,
				{spatial_math::add(weapon_demo::tube_rest, {weapon_demo::tube_stroke + .030f, 0, 0})}, {-.075f, .06f, -.05f},
				{-.050f, .030f, -.030f}},
				[&](const anchor& gun) { weapon_demo::add_launcher_rifle(out, gun, 1, 0); });
			break;
		case gesture::gp25_load:
			weapon_demo::load(out, source, t, {mesh::launcher_round, {spatial_math::add(spatial_math::add(weapon_demo::tube_rest, weapon_demo::ak_launcher_offset), {.135f, 0, 0})},
				{.11f, .02f, 0}, {.010f, .030f, -.040f}},
				[&](const anchor& gun) { weapon_demo::add_launcher_rifle(out, gun, 0, 0, true); });
			break;
		case gesture::module_shell:
			weapon_demo::load(out, source, t, {mesh::shell, {{.372f, 0, -.020f}}, {0, .03f, -.09f}, {-.030f, .012f, -.045f}},
				[&](const anchor& gun) { weapon_demo::add_module_shotgun(out, gun, 0, 0); });
			break;
		case gesture::module_pump: weapon_demo::pump_module(out, source, t); break;
		case gesture::launcher_close: weapon_demo::slide(out, source, t, false, false); break;
		case gesture::belly: detail::belly(out, source, t); break;
		case gesture::use: detail::grab(out, source, t, false, false); break;
		case gesture::flare: detail::flare(out, source, t); break;
		case gesture::stow: detail::stow(out, source, t); break;
		case gesture::count: break;
		}
		return out;
	}

	// Sticks keep their own hand; everything that holds a weapon follows the player's.
	inline bool follows_handedness(gesture value) noexcept
	{
		return scene_of(value) != scene::front || value == gesture::grab || value == gesture::squeeze ||
			value == gesture::fire || value == gesture::press_button || value == gesture::use;
	}
	// Where the demonstration stands when it appears, relative to the eyes. It
	// then stays there, so the player can walk around it.
	inline anchor stage(gesture value, bool left_handed) noexcept
	{
		if (value == gesture::climb) return {{.30f, 0, -.10f}};
		if (value == gesture::leap) return {{.15f, 0, -.22f}};
		const auto view = scene_of(value);
		if (view == scene::front) return {{.18f, .16f, -.16f}, yaw_left(8)};
		// Seen from the side, so the pocket, the weapon and both hands stay visible.
		const float side = (view == scene::loading || view == scene::weapon) != left_handed ? -1.f : 1.f;
		const quat turn = yaw_left(detail::right_side * side);
		if (view == scene::mannequin || view == scene::loading) return {{1.15f, .50f * side, .04f}, turn, .9f};
		return {{.86f, .14f * side, -.12f}, turn};
	}
	// The middle of what is shown, relative to the eyes when it appears.
	inline vec focus(gesture value, bool left_handed) noexcept
	{
		const auto view = scene_of(value);
		return spatial_math::transform_point(stage(value, left_handed),
			view == scene::front ? vec{.55f, 0, 0} :
			view == scene::mannequin || view == scene::loading ? vec{.35f, 0, -.35f} : vec{.12f, 0, -.10f});
	}
	// Moves the figure to its stage. A left-handed player sees it mirrored, but
	// with the real left controller, so its buttons keep their letters.
	inline figure staged(const models& source, gesture value, double seconds, bool left_handed) noexcept
	{
		const bool flip = left_handed && follows_handedness(value);
		auto out = pose(source, value, seconds, flip);
		const auto at = stage(value, flip);
		const auto placed = to_affine(at);
		for (std::size_t i = 0; i < out.capsule_count; ++i)
		{
			auto& part = out.capsules[i];
			part.a = spatial_math::transform_point(at, mirrored(part.a, flip));
			part.b = spatial_math::transform_point(at, mirrored(part.b, flip));
			part.start_radius *= at.scale;
			part.end_radius *= at.scale;
		}
		constexpr affine across_y{{{{1, 0, 0, 0}, {0, -1, 0, 0}, {0, 0, 1, 0}}}};
		for (std::size_t i = 0; i < out.model_count; ++i)
		{
			auto& part = out.models[i];
			const bool controller = flip && part.shape < mesh::hand;
			if (controller)
				part.shape = mesh((int(part.shape) + int(mesh::left_shell)) % int(mesh::hand));
			for (std::size_t n = part.first_bone; n < std::size_t(part.first_bone) + part.bones; ++n)
			{
				auto& bone = out.bones[n];
				if (flip) bone = multiply(across_y, bone);
				if (controller) bone = multiply(bone, across_x);
				bone = multiply(placed, bone);
			}
		}
		return out;
	}
}
