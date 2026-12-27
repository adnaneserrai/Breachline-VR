#pragma once
#include "gesture_figure.hpp"

// Demonstrations of the weapons that are loaded or worked by hand. Each scene
// shows one step only; weapon_guide.hpp decides which step the player needs.
// Weapons share the frame of their models: the pistol grip at the origin.
namespace vr::gameplay::gesture_demo::weapon_demo
{
	using namespace detail;

	inline vec add(vec a, vec b) noexcept { return spatial_math::add(a, b); }
	inline const quat hold_angle = pitch_up(-24);
	// Palm up, as under a handguard. The untouched controller has its palm inward.
	inline quat palm_up(bool left) noexcept { return roll_right(left ? -70.f : 70.f); }

	// Moving parts of a weapon. Zero is the state in which it fires.
	struct machinegun
	{
		float cover{}, belt{1}, handle{};
		anchor box{{.050f, .052f, .008f}};
		bool has_box{true};
		float cover_glow{}, box_glow{}, belt_glow{}, handle_glow{};
	};
	inline constexpr vec cover_hinge{.145f, 0, .078f}, belt_root{.055f, .052f, .078f}, handle_rest{.015f, .030f, .045f};
	inline anchor cover_pose(float open) noexcept { return {cover_hinge, pitch_up(-88 * open)}; }
	inline anchor belt_pose(float laid) noexcept { return {belt_root, roll_right(-115 * (1 - laid))}; }
	inline void add_machinegun(figure& out, const anchor& at, const machinegun& state) noexcept
	{
		out.add(mesh::machinegun, paint::object, layer::object, 0, at);
		out.add(mesh::cover, paint::object, layer::object, state.cover_glow, compose(at, cover_pose(state.cover)));
		out.add(mesh::charging_handle, paint::object, layer::object, state.handle_glow,
			compose(at, {add(handle_rest, {-.090f * state.handle, 0, 0})}));
		if (!state.has_box) return;
		out.add(mesh::ammo_box, paint::object, layer::object, state.box_glow, compose(at, state.box));
		out.add(mesh::belt, paint::object, layer::object, state.belt_glow, compose(at, belt_pose(state.belt)));
	}
	inline constexpr vec tube_rest{.165f, 0, .012f};
	inline constexpr float tube_stroke = .092f;
	inline constexpr vec ak_magazine_rest{.150f, 0, .062f}, ak_launcher_offset{.100f, 0, .030f};
	inline void add_rifle(figure& out, const anchor& at, bool ak, float magazine_glow = 0) noexcept
	{
		out.add(ak ? mesh::ak : mesh::rifle, paint::object, layer::object, 0, at);
		out.add(ak ? mesh::ak_magazine : mesh::magazine, paint::object, layer::object, magazine_glow,
			compose(at, {ak ? ak_magazine_rest : vec{.095f, 0, .020f}}));
	}
	inline void add_launcher_rifle(figure& out, const anchor& at, float open, float glow, bool ak = false,
		float magazine_glow = 0) noexcept
	{
		add_rifle(out, at, ak, magazine_glow);
		const anchor under = ak ? compose(at, {ak_launcher_offset}) : at;
		out.add(mesh::launcher, paint::object, layer::object, 0, under);
		out.add(mesh::launcher_tube, paint::object, layer::object, glow,
			compose(under, {add(tube_rest, {tube_stroke * open, 0, 0})}));
	}
	inline constexpr vec pump_rest{.34f, 0, .027f};
	inline constexpr float pump_stroke = .095f;
	inline void add_shotgun(figure& out, const anchor& at, float open, float glow) noexcept
	{
		out.add(mesh::shotgun, paint::object, layer::object, 0, at);
		out.add(mesh::pump, paint::object, layer::object, glow, compose(at, {add(pump_rest, {-pump_stroke * open, 0, 0})}));
	}
	inline anchor barrel_pose(float open) noexcept { return {{.100f, 0, .006f}, pitch_up(-38 * open)}; }
	inline void add_break_action(figure& out, const anchor& at, float open, float glow) noexcept
	{
		out.add(mesh::break_stock, paint::object, layer::object, 0, at);
		out.add(mesh::break_barrel, paint::object, layer::object, glow, compose(at, barrel_pose(open)));
	}
	inline vec cylinder_place(float open) noexcept { return mix({.045f, 0, .036f}, {.045f, .046f, .018f}, open); }
	inline void add_revolver(figure& out, const anchor& at, float open, float glow) noexcept
	{
		out.add(mesh::revolver, paint::object, layer::object, 0, at);
		out.add(mesh::cylinder, paint::object, layer::object, glow, compose(at, {cylinder_place(open)}));
	}

	// Shows the way a part or the wrist moves. `across` spreads the arrow head.
	inline void motion_arrow(figure& out, vec from, vec to, vec across) noexcept
	{
		out.add(from, to, .0035f, .0035f, paint::active, layer::controller);
		const auto shaft = spatial_math::sub(from, to);
		const auto back = spatial_math::scale(shaft, .020f / std::hypot(shaft[0], shaft[1], shaft[2]));
		for (const float side : {-.017f, .017f})
			out.add(add(add(to, back), spatial_math::scale(across, side)), to, .0035f, .0035f, paint::active, layer::controller);
	}
	inline constexpr vec upward{0, 0, 1}, forward{1, 0, 0};
	// The large controller stands under a weapon shown on its own.
	inline void add_large(figure& out, const models& source, bool left, const input& state, float stage_yaw) noexcept
	{
		add_close_up(out, source, left, state, {.22f, 0, -.39f}, 2.7f, stage_yaw);
	}
	// The same, with a line from the small hand that it enlarges.
	inline void add_large(figure& out, const models& source, bool left, const input& state, float stage_yaw, vec hand) noexcept
	{
		out.add(add(hand, {0, 0, -.055f}), {.22f, 0, -.27f}, .0012f, .0012f, paint::hand, layer::controller);
		add_large(out, source, left, state, stage_yaw);
	}
	// The other hand keeps the weapon by its grip.
	inline void add_holder(figure& out, const models& source, const anchor& gun, const input& state = {.grip = 1}) noexcept
	{
		add_controller(out, source, compose(gun, {{}, hold_angle}), false, state);
	}
	// Places a controller so that the tip of its trigger finger is at `point`.
	inline anchor pinching(vec point, const quat& turn, bool left) noexcept
	{
		return {spatial_math::sub(point, spatial_math::rotate(turn, mirrored({.062f, .012f, .012f}, left))), turn};
	}
	inline anchor between(const anchor& a, const anchor& b, float t) noexcept
	{
		return {mix(a.position, b.position, t), blend(a.rotation, b.rotation, t), a.scale + (b.scale - a.scale) * t};
	}

	// Takes a hand to a part, presses, moves with it, lets go and leaves again.
	struct stroke
	{
		float amount{}; // How far the part has moved, 0 to 1.
		input state{};
		anchor hand{};
		float glow{};
	};
	template <class Place>
	inline stroke work(float t, bool trigger, bool left, Place&& hand_at) noexcept
	{
		stroke out;
		out.amount = ramp(t, .28f, .62f);
		const float held = pulse(t, .16f, .23f, .72f, .78f);
		(trigger ? out.state.trigger : out.state.grip) = held;
		(trigger ? out.state.shows_trigger : out.state.shows_grip) = true;
		out.glow = .35f + .65f * held;
		const auto away = [&](anchor from)
		{
			from.position = add(from.position, mirrored({-.03f, .10f, -.05f}, left));
			return from;
		};
		if (t < .72f) out.hand = between(away(hand_at(0.f)), hand_at(out.amount), ramp(t, 0, .14f));
		else out.hand = between(hand_at(1.f), away(hand_at(1.f)), ramp(t, .80f, .94f));
		return out;
	}

	inline void cover(figure& out, const models& source, float t, bool open) noexcept
	{
		const auto amount = [&](float moved) { return open ? moved : 1 - moved; };
		const auto done = work(t, true, true, [&](float moved)
		{
			const auto at = cover_pose(amount(moved));
			return pinching(spatial_math::transform_point(at, {-.150f, .024f, .010f}),
				spatial_math::multiply(yaw_left(-50), pitch_up(-10)), true);
		});
		machinegun gun{.cover = amount(done.amount)};
		gun.cover_glow = done.glow;
		add_machinegun(out, {}, gun);
		motion_arrow(out, {-.10f, 0, open ? .13f : .24f}, {-.10f, 0, open ? .24f : .13f}, forward);
		add_holder(out, source, {});
		add_controller(out, source, done.hand, true, done.state);
		add_large(out, source, true, done.state, left_side, done.hand.position);
	}
	inline void remove_box(figure& out, const models& source, float t) noexcept
	{
		const machinegun closed;
		const vec pulled{.050f, .20f, -.02f};
		const auto done = work(t, true, true, [&](float moved)
		{
			return pinching(add(mix(closed.box.position, pulled, moved), {0, .034f, 0}), yaw_left(-60), true);
		});
		const float fall = std::max(0.f, t - .76f) * 2.6f;
		machinegun gun{.cover = 1, .belt = 0};
		gun.box = {add(mix(closed.box.position, pulled, done.amount), {0, 0, -2.4f * fall * fall})};
		gun.box_glow = done.glow;
		// The belt leaves with its box.
		gun.has_box = false;
		add_machinegun(out, {}, gun);
		out.add(mesh::ammo_box, paint::object, layer::object, gun.box_glow, gun.box);
		auto belt = belt_pose(0);
		belt.position = add(belt.position, spatial_math::sub(gun.box.position, closed.box.position));
		out.add(mesh::belt, paint::object, layer::object, 0, belt);
		add_holder(out, source, {});
		add_controller(out, source, done.hand, true, done.state);
		add_large(out, source, true, done.state, left_side, done.hand.position);
	}
	inline void lay_belt(figure& out, const models& source, float t) noexcept
	{
		const auto done = work(t, true, true, [&](float moved)
		{
			return pinching(spatial_math::transform_point(belt_pose(moved), {0, -.075f, .004f}),
				spatial_math::multiply(yaw_left(-60), pitch_up(-22)), true);
		});
		machinegun gun{.cover = 1, .belt = done.amount};
		gun.belt_glow = done.glow;
		add_machinegun(out, {}, gun);
		add_holder(out, source, {});
		add_controller(out, source, done.hand, true, done.state);
		add_large(out, source, true, done.state, left_side, done.hand.position);
	}
	// A folding sensor on the side of a rifle.
	inline void fold_sensor(figure& out, const models& source, float t) noexcept
	{
		const auto pose = [](float open) { return anchor{{.215f, .030f, .055f}, yaw_left(-95 * open), .42f}; };
		const auto done = work(t, true, true, [&](float moved)
		{
			const auto at = pose(moved);
			return pinching(spatial_math::transform_point(at, {-.215f, .02f, .010f}), yaw_left(-60 - 30 * moved), true);
		});
		add_rifle(out, {}, false);
		auto screen = pose(done.amount);
		screen.rotation = spatial_math::multiply(screen.rotation, roll_right(-90));
		out.add(mesh::case_lid, paint::object, layer::object, done.glow, screen);
		add_holder(out, source, {});
		add_controller(out, source, done.hand, true, done.state);
		add_large(out, source, true, done.state, left_side, done.hand.position);
	}
	inline void pull_handle(figure& out, const models& source, float t, bool rifle) noexcept
	{
		const auto done = work(t, true, true, [&](float moved)
		{
			return pinching(add(handle_rest, {-.090f * moved, .014f, 0}), yaw_left(-50), true);
		});
		machinegun gun;
		// Let go: the handle returns by itself.
		gun.handle = done.amount * (1 - ramp(t, .75f, .79f));
		gun.handle_glow = done.glow;
		if (rifle)
		{
			out.add(mesh::rifle, paint::object, layer::object, 0, anchor{});
			out.add(mesh::magazine, paint::object, layer::object, 0, {{.095f, 0, .020f}});
			out.add(mesh::charging_handle, paint::object, layer::object, gun.handle_glow,
				{add(handle_rest, {-.090f * gun.handle, 0, 0})});
		}
		else add_machinegun(out, {}, gun);
		motion_arrow(out, {.03f, 0, .135f}, {-.10f, 0, .135f}, upward);
		add_holder(out, source, {});
		add_controller(out, source, done.hand, true, done.state);
		add_large(out, source, true, done.state, left_side, done.hand.position);
	}

	// A part that slides under the barrel, held with Grip from below.
	inline void slide(figure& out, const models& source, float t, bool shotgun, bool open) noexcept
	{
		if (shotgun)
		{
			const float travel = pulse(t, .26f, .44f, .54f, .72f), held = pulse(t, .10f, .17f, .88f, .95f);
			const input state{.grip = held, .shows_grip = true};
			const vec at = add(pump_rest, {-pump_stroke * travel, 0, -.022f});
			add_shotgun(out, {}, travel, .35f + .65f * held);
			const float middle = pump_rest[0] - pump_stroke * .5f, way = t < .49f ? -.065f : .065f;
			motion_arrow(out, {middle - way, 0, .11f}, {middle + way, 0, .11f}, upward);
			add_holder(out, source, {});
			add_controller(out, source, {at, palm_up(true)}, true, state);
			add_large(out, source, true, state, left_side);
			return;
		}
		const auto amount = [&](float moved) { return open ? moved : 1 - moved; };
		const auto done = work(t, false, true, [&](float moved)
		{
			return anchor{add(tube_rest, {.085f + tube_stroke * amount(moved), 0, -.028f}), palm_up(true)};
		});
		add_launcher_rifle(out, {}, amount(done.amount), done.glow);
		const float middle = tube_rest[0] + .085f + tube_stroke * .5f, way = open ? .065f : -.065f;
		motion_arrow(out, {middle - way, 0, .12f}, {middle + way, 0, .12f}, upward);
		if (!open) out.add(mesh::launcher_round, paint::object, layer::object, 0,
			{add(tube_rest, {.050f + tube_stroke * amount(done.amount), 0, 0})});
		add_holder(out, source, {});
		add_controller(out, source, done.hand, true, done.state);
		add_large(out, source, true, done.state, left_side, done.hand.position);
	}
	// The shotgun under the barrel, on the Kalashnikov where players meet it first.
	inline constexpr vec module_pump_rest{.518f, 0, .006f};
	inline constexpr float module_stroke = .066f;
	inline void add_module_shotgun(figure& out, const anchor& at, float open, float glow,
		float magazine_glow = 0) noexcept
	{
		add_rifle(out, at, true, magazine_glow);
		out.add(mesh::module_shotgun, paint::object, layer::object, 0, at);
		out.add(mesh::module_pump, paint::object, layer::object, glow,
			compose(at, {add(module_pump_rest, {-module_stroke * open, 0, 0})}));
	}
	inline void pump_module(figure& out, const models& source, float t) noexcept
	{
		const float travel = pulse(t, .26f, .44f, .54f, .72f), held = pulse(t, .10f, .17f, .88f, .95f);
		const input state{.grip = held, .shows_grip = true};
		add_module_shotgun(out, {}, travel, .35f + .65f * held);
		const float middle = module_pump_rest[0] - module_stroke * .5f, way = t < .49f ? -.065f : .065f;
		motion_arrow(out, {middle - way, 0, .23f}, {middle + way, 0, .23f}, upward);
		add_holder(out, source, {});
		add_controller(out, source, {add(module_pump_rest, {-module_stroke * travel, 0, -.030f}), palm_up(true)}, true, state);
		add_large(out, source, true, state, left_side);
	}
	// Firing the second weapon. A launcher with a trigger is fired with the hand
	// around the magazine; the other kind with the hand that supports it.
	inline void fire_module(figure& out, const models& source, float t, bool magazine, bool shotgun) noexcept
	{
		// First hold, and keep holding. Then the finger shoots, twice.
		constexpr std::array shots{.42f, .66f};
		const float held = pulse(t, .14f, .22f, .90f, .95f);
		float finger{}, kick{};
		for (const float at : shots)
		{
			finger = std::max(finger, pulse(t, at - .05f, at, at + .07f, at + .12f));
			kick = std::max(kick, pulse(t, at, at + .015f, at + .03f, at + .10f));
		}
		const input state{.trigger = finger, .grip = held, .shows_trigger = t > .30f && t < .88f, .shows_grip = true,
			.keeps_grip = t > .30f && t < .88f};
		const vec tube = magazine ? tube_rest : add(tube_rest, ak_launcher_offset);
		const anchor gun{{-.018f * kick, 0, 0}, pitch_up(2.5f * kick)};
		const anchor place = magazine ? anchor{shotgun ? vec{.150f, .020f, -.045f} : vec{.082f, .020f, -.050f}, pitch_up(-14)} :
			anchor{add(tube, {.080f, 0, -.028f}), palm_up(true)};
		const auto target = compose(gun, place);
		auto away = place;
		away.position = add(away.position, {-.02f, .11f, -.05f});
		// The part to hold stays lit, the weapon that shoots lights up with its shot.
		const float grasped = magazine ? .30f + .40f * held : 0;
		if (shotgun) add_module_shotgun(out, gun, 0, finger * .6f, grasped);
		else add_launcher_rifle(out, gun, 0, magazine ? finger * .6f : .30f + .40f * held, !magazine, grasped);
		for (const float at : shots)
		{
			const float flight = (t - at) * 7;
			if (flight <= 0 || flight >= 1) continue;
			if (shotgun)
				for (const vec spread : {vec{0, 0, 0}, vec{0, .10f, .04f}, vec{0, -.09f, .06f}, vec{0, .05f, -.09f}, vec{0, -.06f, -.08f}})
				{
					const vec from = add({.61f + flight * .35f, 0, .038f}, spatial_math::scale(spread, flight));
					out.add(from, add(from, {.022f, 0, 0}), .0045f, .0045f, paint::active, layer::object);
				}
			else out.add(mesh::launcher_round, paint::object, layer::object, 1,
				{add(tube, {.18f + flight * .55f, 0, -.05f * flight * flight})});
		}
		add_holder(out, source, gun);
		add_controller(out, source, between(away, target, pulse(t, 0, .12f, .95f, 1)), true, state);
		add_large(out, source, true, state, left_side, target.position);
	}
	inline void cycle_lever(figure& out, const models& source, float t) noexcept
	{
		const float open = pulse(t, .18f, .42f, .54f, .78f);
		const input state{.grip = 1};
		add_shotgun(out, {}, 0, 0);
		const anchor turned{{.030f, 0, .004f}, pitch_up(48 * open)};
		out.add(mesh::lever, paint::object, layer::object, .35f + .65f * open, turned);
		add_controller(out, source, compose(turned, {{-.030f, 0, -.004f}, hold_angle}), false, state);
		add_controller(out, source, {add(pump_rest, {0, 0, -.022f}), palm_up(true)}, true, state);
		// The arrow shows the way the wrist turns.
		if (t > .10f && t < .84f)
		{
			const float d = t < .48f ? 1.f : -1.f, x = -.17f;
			const vec from{x, 0, -.050f - .045f * d}, to{x, 0, -.050f + .045f * d};
			motion_arrow(out, from, to, forward);
		}
		add_large(out, source, false, {.grip = 1, .shows_grip = true}, left_side);
	}
	inline void cycle_bolt(figure& out, const models& source, float t) noexcept
	{
		// Lift, pull back, push forward, lower. The other hand supports the weapon.
		const float lift = pulse(t, .20f, .32f, .74f, .84f), pull = pulse(t, .34f, .48f, .56f, .72f);
		const float held = pulse(t, .12f, .18f, .86f, .91f);
		const anchor bolt{{-.005f - .085f * pull, 0, .050f}, roll_right(-62 * lift)};
		const input state{.trigger = held, .shows_trigger = true};
		out.add(mesh::sniper, paint::object, layer::object, 0, anchor{});
		out.add(mesh::bolt, paint::object, layer::object, .35f + .65f * held, bolt);
		const auto hand = pinching(spatial_math::transform_point(bolt, {0, -.060f, -.040f}), yaw_left(42), false);
		auto away = hand;
		away.position = add(away.position, {-.04f, -.09f, -.05f});
		add_controller(out, source, between(away, hand, pulse(t, 0, .11f, .91f, 1)), false, state);
		add_controller(out, source, {{.27f, 0, .010f}, palm_up(true)}, true, {.grip = 1});
		add_large(out, source, false, state, right_side, hand.position);
	}
	inline void close_break_action(figure& out, const models& source, float t) noexcept
	{
		// A short upward flick of the wrist closes the barrel.
		const float dip = pulse(t, .06f, .26f, .34f, .44f), up = pulse(t, .34f, .44f, .62f, .84f);
		const anchor gun{{}, pitch_up(-20 * dip + 32 * up)};
		add_break_action(out, gun, 1 - ramp(t, .38f, .48f) + ramp(t, .97f, 1), .35f + .65f * up);
		add_holder(out, source, gun);
		if (t > .20f && t < .66f)
		{
			motion_arrow(out, {.43f, 0, -.10f}, {.43f, 0, .06f}, forward);
		}
		add_large(out, source, false, {.grip = 1, .shows_grip = true}, left_side);
	}
	inline void empty_cylinder(figure& out, const models& source, float t) noexcept
	{
		const float up = pulse(t, .08f, .36f, .82f, .98f);
		const anchor gun{{}, pitch_up(72 * up)};
		add_revolver(out, gun, 1, .5f);
		const auto mouth = compose(gun, {add(cylinder_place(1), {-.030f, 0, 0})});
		for (int n = 0; n < 3; ++n)
		{
			const float fall = t * 2.6f - 1.05f - .10f * float(n);
			if (fall <= 0 || fall > .75f) continue;
			out.add(mesh::shell, paint::object, layer::object, 1,
				{add(mouth.position, {.010f * float(n - 1), .008f * float(n - 1), -1.1f * fall * fall}), gun.rotation, .55f});
		}
		add_holder(out, source, gun);
		add_large(out, source, false, {.grip = 1, .shows_grip = true}, left_side);
	}
	inline void close_cylinder(figure& out, const models& source, float t, bool left_handed) noexcept
	{
		// Always to the player's right, so the mirrored scene turns the other way.
		const float flick = pulse(t, .30f, .42f, .62f, .84f), way = left_handed ? -1.f : 1.f;
		const anchor gun{{}, roll_right(78 * flick * way)};
		add_revolver(out, gun, 1 - ramp(t, .38f, .47f) + ramp(t, .97f, 1), .35f + .65f * flick);
		add_holder(out, source, gun);
		if (t > .16f && t < .66f)
		{
			// Around the barrel, toward the right.
			vec before{};
			for (int n = 0; n <= 6; ++n)
			{
				const float angle = (-50.f + 100.f * float(n) / 6) * degree;
				const vec point{.30f, -std::sin(angle) * .085f * way, .046f + std::cos(angle) * .085f};
				if (n) out.add(before, point, .0035f, .0035f, paint::active, layer::controller);
				before = point;
			}
			for (const vec back : {vec{0, .026f * way, -.004f}, vec{0, -.004f * way, .028f}})
				out.add(add(before, back), before, .0035f, .0035f, paint::active, layer::controller);
		}
		add_large(out, source, false, {.grip = 1, .shows_grip = true}, left_side);
	}

	// Takes ammunition at the waist and brings it to the weapon. The weapon keeps
	// its place from the other steps, and the waist appears where the player has it.
	struct supply
	{
		mesh item{};
		anchor seat{}; // The item in place, in the weapon.
		vec approach{}; // From the seat to where the item waits before it goes in.
		vec hand{}; // From the item to the fist.
		vec body{-.338f, .09f, .30f}; // From the grip of the weapon to the neck of its owner.
	};
	template <typename Weapon>
	inline void load(figure& out, const models& source, float t, const supply& what, Weapon&& weapon) noexcept
	{
		weapon(anchor{});
		const vec pocket = add(what.body, {.12f, .085f, -.62f}), rest = add(what.body, {.24f, .22f, -.44f});
		const vec seated = what.seat.position, waiting = add(seated, what.approach);
		vec item = seated;
		if (t < .34f) item = pocket;
		else if (t < .74f) item = t < .60f ? mix(pocket, waiting, ramp(t, .34f, .58f)) : mix(waiting, seated, ramp(t, .60f, .74f));
		vec hand = add(item, what.hand);
		if (t < .24f) hand = mix(rest, hand, ramp(t, .02f, .20f));
		else if (t > .82f) hand = mix(hand, rest, ramp(t, .82f, .98f));
		const input state{.trigger = pulse(t, .23f, .28f, .76f, .81f), .shows_trigger = true};
		if (t > .25f)
			out.add(what.item, paint::object, layer::object, .35f + .65f * state.trigger, {item, what.seat.rotation, what.seat.scale});
		const float reaching = pulse(t, .06f, .14f, .30f, .40f);
		out.add(mesh::waist, paint::body, layer::body, 0, {what.body});
		out.add(mesh::pouch, paint::body, layer::body, .35f + .65f * reaching, {what.body});
		add_holder(out, source, {});
		add_controller(out, source, {hand, spatial_math::multiply(yaw_left(-28), pitch_up(-14))}, true, state);
		add_large(out, source, true, state, left_side, hand);
	}
}
