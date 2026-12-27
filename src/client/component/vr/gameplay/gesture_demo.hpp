#pragma once
#include "gesture_models.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

// Hands holding the player's controllers, to show a gesture beside its written
// instruction. This file knows nothing about the engine: it turns a gesture and
// a time into models and capsules, in meters, in a frame with x forward, y left
// and z up.
namespace vr::gameplay::gesture_demo
{
	enum class gesture
	{
		none, climb, leap, reload, grenade, knife, grab, squeeze,
		goggles_down, goggles_up, sprint, jump, crouch, stand, prone, fire,
		reload_button
	};
	enum class paint : std::uint8_t { body, hand, object, controller, active };
	// Layers are drawn in order, each over the previous one. A hand shares the
	// depth of its controller, so the fingers wrap around it.
	enum class layer : std::uint8_t { body, object, controller, hand, count };
	struct capsule
	{
		vec a{}, b{};
		float start_radius{}, end_radius{};
		paint color{};
		layer stage{};
	};
	struct model
	{
		mesh shape{};
		paint color{};
		layer stage{};
		float glow{}; // 1 is a pressed button.
		std::uint16_t first_bone{}, bones{};
	};
	struct figure
	{
		static constexpr std::size_t capsule_capacity = 32, model_capacity = 48, bone_capacity = 160;
		std::array<capsule, capsule_capacity> capsules{};
		std::array<model, model_capacity> models{};
		std::array<affine, bone_capacity> bones{};
		std::size_t capsule_count{}, model_count{}, bone_count{};
		void add(vec a, vec b, float start_radius, float end_radius, paint color, layer stage) noexcept
		{
			if (capsule_count < capsule_capacity) capsules[capsule_count++] = {a, b, start_radius, end_radius, color, stage};
		}
		void add(mesh shape, paint color, layer stage, float glow, std::span<const affine> transforms) noexcept
		{
			if (model_count == model_capacity || bone_count + transforms.size() > bone_capacity) return;
			models[model_count++] = {shape, color, stage, glow, std::uint16_t(bone_count), std::uint16_t(transforms.size())};
			std::copy(transforms.begin(), transforms.end(), bones.begin() + bone_count);
			bone_count += transforms.size();
		}
		void add(mesh shape, paint color, layer stage, float glow, const anchor& at) noexcept
		{
			const auto transform = to_affine(at);
			add(shape, color, stage, glow, {&transform, 1});
		}
	};

	inline constexpr float degree = .01745329252f;
	inline quat pitch_up(float degrees) noexcept
	{ return {0, -std::sin(degrees * degree * .5f), 0, std::cos(degrees * degree * .5f)}; }
	inline quat yaw_left(float degrees) noexcept
	{ return {0, 0, std::sin(degrees * degree * .5f), std::cos(degrees * degree * .5f)}; }
	inline quat roll_right(float degrees) noexcept
	{ return {std::sin(degrees * degree * .5f), 0, 0, std::cos(degrees * degree * .5f)}; }

	inline float ease(float t) noexcept
	{
		t = std::clamp(t, 0.f, 1.f);
		return t * t * (3 - 2 * t);
	}
	inline float ramp(float t, float from, float to) noexcept { return ease((t - from) / (to - from)); }
	inline vec mix(vec a, vec b, float t) noexcept
	{ return spatial_math::add(spatial_math::scale(a, 1 - t), spatial_math::scale(b, t)); }

	// A pose at a moment of the loop. Angles are degrees.
	struct key
	{
		float at{};
		vec position{};
		float pitch{}, yaw{}, roll{};
	};
	inline anchor sample(std::span<const key> keys, float t) noexcept
	{
		const auto pose = [](const key& a, const key& b, float x)
		{
			const auto between = [x](float from, float to) { return from + (to - from) * x; };
			return anchor{mix(a.position, b.position, x),
				spatial_math::multiply(spatial_math::multiply(yaw_left(between(a.yaw, b.yaw)),
					pitch_up(between(a.pitch, b.pitch))), roll_right(between(a.roll, b.roll)))};
		};
		if (keys.empty()) return {};
		for (std::size_t i = 1; i < keys.size(); ++i)
			if (t < keys[i].at) return pose(keys[i - 1], keys[i], ramp(t, keys[i - 1].at, keys[i].at));
		return pose(keys.back(), keys.back(), 0);
	}

	inline quat blend(const quat& a, const quat& b, float t) noexcept
	{
		const float sign = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3] < 0 ? -t : t;
		quat out;
		for (int i = 0; i < 4; ++i) out[i] = a[i] * (1 - t) + b[i] * sign;
		return spatial_math::normalize(out);
	}
	inline vec mirrored(vec v, bool left) noexcept
	{
		if (left) v[1] = -v[1];
		return v;
	}

	// What one hand does with its controller. Every value goes from 0 to 1,
	// except the stick, which goes from -1 (toward the player) to 1.
	struct input
	{
		float trigger{}, grip{}, stick{}, click{}, button{}; // The button is B, or Y on the left.
		// Marks the control before it is pressed, so the eye finds it.
		bool shows_trigger{}, shows_grip{}, shows_stick{}, shows_button{};
	};
	// Controller models use the WebXR grip space: -y forward, -x left, -z up.
	inline constexpr affine from_grip_space{{{{0, -1, 0, 0}, {-1, 0, 0, 0}, {0, 0, -1, 0}}}};
	inline constexpr affine across_x{{{{-1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}}};

	// The skinned right hand, posed on a right controller, in grip space.
	inline std::array<affine, joint_count> hand_bones(const models& source, const input& state) noexcept
	{
		const auto pose = [&](grasp value) -> const models::pose& { return source.poses[std::size_t(value)]; };
		const auto& hold = pose(grasp::hold);
		const float amount = state.button > 0 ? state.button : state.click > 0 ? state.click : std::abs(state.stick);
		const auto& thumb = pose(state.button > 0 ? grasp::button : state.click > 0 ? grasp::click : state.stick < 0 ? grasp::pull : grasp::push);
		std::array<affine, joint_count> out;
		for (std::size_t i = 0; i < joint_count; ++i)
		{
			auto turn = hold.rotations[i];
			if (i >= 1 && i < 5) turn = blend(turn, thumb.rotations[i], std::min(1.f, amount));
			else if (i >= 5 && i < 10) turn = blend(turn, pose(grasp::trigger).rotations[i], state.trigger);
			else if (i >= 10) turn = blend(pose(grasp::loose).rotations[i], turn, state.grip);
			const auto local = to_affine({i ? source.joint_offsets[i] : hold.wrist, turn});
			out[i] = i ? multiply(out[source.parents[i]], local) : local;
		}
		for (std::size_t i = 0; i < joint_count; ++i) out[i] = multiply(out[i], source.inverse_bind[i]);
		return out;
	}
	inline void add_controller(figure& out, const models& source, const anchor& grip, bool left, const input& state) noexcept
	{
		const auto base = multiply(to_affine(grip), from_grip_space);
		const auto part = [&](mesh right, const affine& motion, float pressed, bool shown)
		{
			const auto shape = left ? mesh(int(right) + int(mesh::left_shell)) : right;
			const auto transform = multiply(base, motion);
			out.add(shape, paint::controller, layer::controller, shown ? std::max(.35f, pressed) : 0.f, {&transform, 1});
		};
		const auto pressed = [&](mesh right, float amount)
		{
			const auto& full = source.meshes[int(right) + (left ? int(mesh::left_shell) : 0)].pressed;
			return to_affine({spatial_math::scale(full.position, amount), blend({0, 0, 0, 1}, full.rotation, amount)});
		};
		part(mesh::right_shell, {}, 0, false);
		part(mesh::right_lower, {}, 0, false);
		part(mesh::right_upper, pressed(mesh::right_upper, state.button), state.button, state.shows_button);
		part(mesh::right_trigger, pressed(mesh::right_trigger, state.trigger), state.trigger, state.shows_trigger);
		part(mesh::right_grip, pressed(mesh::right_grip, state.grip), state.grip, state.shows_grip);
		const auto& stick = source.sticks[left];
		const float tilt = -state.stick * 20 * degree * .5f;
		const auto motion = spatial_math::compose(spatial_math::compose(stick,
			{{0, -.002f * state.click, 0}, {std::sin(tilt), 0, 0, std::cos(tilt)}}), spatial_math::inverse(stick));
		part(mesh::right_stick, to_affine(motion), std::max(std::abs(state.stick), state.click), state.shows_stick);

		auto bones = hand_bones(source, state);
		const auto space = left ? multiply(base, across_x) : base;
		for (auto& bone : bones) bone = multiply(space, bone);
		out.add(mesh::hand, paint::hand, layer::hand, 0, bones);
	}
	inline vec wrist_of(const models& source, const anchor& grip, bool left) noexcept
	{
		return spatial_math::transform_point(grip, mirrored(transform(from_grip_space, source.poses[0].wrist), left));
	}
	// An arrow that points at a control and moves with the press.
	inline void add_arrow(figure& out, const anchor& grip, vec from, vec to, float size = 1) noexcept
	{
		const auto place = [&](vec v) { return spatial_math::transform_point(grip, v); };
		const auto line = spatial_math::unit(spatial_math::sub(to, from));
		const auto side = spatial_math::unit(spatial_math::cross(line, std::abs(line[1]) > .8f ? vec{1, 0, 0} : vec{0, 1, 0}));
		const float radius = .0022f * size * grip.scale;
		out.add(place(from), place(to), radius, radius, paint::active, layer::controller);
		for (const float s : {-1.f, 1.f})
			out.add(place(spatial_math::add(to, spatial_math::add(spatial_math::scale(line, -.010f * size),
				spatial_math::scale(side, s * .009f * size)))), place(to), radius, radius, paint::active, layer::controller);
	}
	// A ring around a control on the face of the controller, in the stick's frame.
	inline void add_ring(figure& out, const models& source, const anchor& grip, bool left, vec center, float radius,
		float width) noexcept
	{
		constexpr int sides = 12;
		const auto point = [&](int n)
		{
			const float angle = float(n) * 360 / sides * degree;
			const auto around = spatial_math::add(center, {std::cos(angle) * radius, 0, std::sin(angle) * radius});
			return spatial_math::transform_point(grip,
				transform(from_grip_space, spatial_math::transform_point(source.sticks[left], around)));
		};
		for (int n = 0; n < sides; ++n) out.add(point(n), point(n + 1), width, width, paint::active, layer::controller);
	}
	inline void add_cues(figure& out, const models& source, const anchor& grip, bool left, const input& state) noexcept
	{
		if (state.shows_button && state.button > .3f)
		{
			// The middle of the button, from its own model.
			const auto& part = source.meshes[int(left ? mesh::left_upper : mesh::right_upper)];
			vec middle{};
			for (std::uint32_t i = 0; i < part.vertices; ++i)
				middle = spatial_math::add(middle, source.vertices[part.first_vertex + i].position);
			middle = spatial_math::transform_point(spatial_math::inverse(source.sticks[left]),
				spatial_math::scale(middle, 1.f / float(part.vertices)));
			middle[1] += .004f;
			add_ring(out, source, grip, left, middle, .010f, .0018f * grip.scale);
		}
		if (state.shows_trigger)
		{
			const float gap = .022f - .010f * state.trigger;
			add_arrow(out, grip, mirrored({.075f + gap, .012f, .010f}, left), mirrored({.045f + gap, .012f, .018f}, left));
		}
		if (state.shows_grip)
		{
			const float gap = .024f - .010f * state.grip;
			add_arrow(out, grip, mirrored({-.001f, .050f + gap, -.016f}, left), mirrored({-.001f, .020f + gap, -.016f}, left));
		}
	}

	inline float phase(double seconds, double period) noexcept
	{
		if (!std::isfinite(seconds) || seconds < 0) return 0;
		return float(std::fmod(seconds, period) / period);
	}
	inline double period(gesture value) noexcept
	{
		switch (value)
		{
		case gesture::climb: return 4.4;
		case gesture::leap: return 3.6;
		case gesture::reload:
		case gesture::reload_button: return 5.0;
		case gesture::grenade: return 5.0;
		case gesture::prone: return 3.2;
		default: return 2.6;
		}
	}
	// Gestures that reach a pocket need the body for scale; the others are shown
	// in front of the player at life size, ready to copy.
	inline bool uses_mannequin(gesture value) noexcept
	{
		return value == gesture::reload || value == gesture::reload_button || value == gesture::grenade || value == gesture::knife ||
			value == gesture::goggles_down || value == gesture::goggles_up;
	}

	namespace detail
	{
		inline constexpr vec old_grip{.078f, .030f, 0}; // From the wrist of a keyed pose to its fist.
		inline float pulse(float t, float from, float full, float release, float end) noexcept
		{
			return ramp(t, from, full) * (1 - ramp(t, release, end));
		}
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

		inline void arm(figure& out, vec shoulder, vec wrist, bool left) noexcept
		{
			constexpr float upper = .29f, lower = .27f;
			auto line = spatial_math::sub(wrist, shoulder);
			const float distance = std::clamp(spatial_math::length(line), .06f, upper + lower - .005f);
			line = spatial_math::unit(line);
			const float along = (upper * upper - lower * lower + distance * distance) / (2 * distance);
			const float bend = std::sqrt(std::max(0.f, upper * upper - along * along));
			vec pole{-.25f, left ? .45f : -.45f, -1};
			pole = spatial_math::unit(spatial_math::sub(pole, spatial_math::scale(line, spatial_math::dot(pole, line))));
			const auto elbow = spatial_math::add(shoulder, spatial_math::add(spatial_math::scale(line, along),
				spatial_math::scale(pole, bend)));
			out.add(shoulder, elbow, .050f, .040f, paint::body, layer::body);
			out.add(elbow, wrist, .040f, .027f, paint::body, layer::body);
		}
		inline constexpr vec left_shoulder{-.02f, .19f, -.22f}, right_shoulder{-.02f, -.19f, -.22f};
		// Turns a keyed wrist into the controller it holds, with a straight forearm.
		inline anchor held_controller(const anchor& wrist, bool left) noexcept
		{
			return {spatial_math::transform_point(wrist, mirrored(old_grip, left)),
				spatial_math::multiply(wrist.rotation, pitch_up(-28)), 1};
		}
		inline void mannequin(figure& out, const models& source, const anchor& right, const input& right_state,
			const anchor& left, const input& left_state, float pouch = 0, float chest = 0) noexcept
		{
			constexpr anchor origin{};
			out.add(mesh::torso, paint::body, layer::body, 0, origin);
			out.add(mesh::vest, paint::body, layer::body, chest, origin);
			out.add(mesh::pouch, paint::body, layer::body, pouch, origin);
			const auto right_grip = held_controller(right, false), left_grip = held_controller(left, true);
			arm(out, right_shoulder, wrist_of(source, right_grip, false), false);
			arm(out, left_shoulder, wrist_of(source, left_grip, true), true);
			add_controller(out, source, right_grip, false, right_state);
			add_controller(out, source, left_grip, true, left_state);
		}
		// The same controller again, large and beside the mannequin, turned so its
		// trigger and grip face the player.
		inline anchor close_up(bool left, float shift = 0) noexcept
		{
			return {{.66f + shift, 0, -.56f}, yaw_left(62 + (left ? -72.f : 72.f)), 2.7f};
		}
		inline void add_close_up(figure& out, const models& source, bool left, const input& state, float shift = 0) noexcept
		{
			auto at = close_up(left, shift);
			// A button is on the face, so show it the way the player sees the controller.
			if (state.shows_button)
				at.rotation = spatial_math::multiply(yaw_left(62 + (left ? -12.f : 12.f)), pitch_up(34));
			add_controller(out, source, at, left, state);
			add_cues(out, source, at, left, state);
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
		inline void grab(figure& out, const models& source, float t, bool trigger) noexcept
		{
			const float closed = pulse(t, trigger ? .20f : .34f, trigger ? .32f : .46f, .84f, .94f);
			const auto at = trigger ? turned(1, 105) : turned(pulse(t, .02f, .30f, .92f, 1));
			input state{.shows_trigger = trigger, .shows_grip = !trigger};
			(trigger ? state.trigger : state.grip) = closed;
			if (trigger) state.grip = 1;
			auto rope = turned(1);
			rope.rotation = {0, 0, 0, 1};
			out.add(mesh::rope, paint::object, layer::object, trigger ? 0.f : .3f * closed, rope);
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

	inline figure pose(const models& source, gesture value, double seconds) noexcept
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
		}
		return out;
	}

	// Sticks keep their own hand; a reload, a throw and a shot follow the player's.
	inline bool follows_handedness(gesture value) noexcept
	{
		return uses_mannequin(value) || value == gesture::grab || value == gesture::squeeze || value == gesture::fire;
	}
	// Where the demonstration stands when it appears, relative to the eyes. It
	// then stays there, so the player can walk around it.
	inline anchor stage(gesture value, bool left_handed) noexcept
	{
		if (value == gesture::climb) return {{.30f, 0, -.10f}};
		if (value == gesture::leap) return {{.15f, 0, -.22f}};
		if (uses_mannequin(value))
		{
			// Side view: the pocket, the weapon and both hands stay visible.
			const float side = left_handed ? -1.f : 1.f;
			return {{1.15f, .50f * side, .04f}, yaw_left(-62 * side), .9f};
		}
		return {{.18f, .16f, -.16f}, yaw_left(8)};
	}
	// The middle of what is shown, relative to the eyes when it appears.
	inline vec focus(gesture value, bool left_handed) noexcept
	{
		return spatial_math::transform_point(stage(value, left_handed && uses_mannequin(value)),
			uses_mannequin(value) ? vec{.35f, 0, -.35f} : vec{.55f, 0, 0});
	}
	// Moves the figure to its stage. A left-handed player sees it mirrored, but
	// with the real left controller, so its buttons keep their letters.
	inline figure staged(const models& source, gesture value, double seconds, bool left_handed) noexcept
	{
		auto out = pose(source, value, seconds);
		const bool flip = left_handed && follows_handedness(value);
		const auto at = stage(value, flip && uses_mannequin(value));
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
