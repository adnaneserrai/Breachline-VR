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
		reload_button, press_button,
		// Belt-fed machine guns.
		cover_open, box_remove, box_insert, belt_lay, cover_close, handle_pull,
		// Weapons loaded or cycled by hand.
		charge, bolt_cycle, shell_load, pump, lever, break_load, break_close,
		cylinder_empty, cylinder_load, cylinder_close, rocket_load,
		// A second weapon under the barrel.
		module_fire, gp25_fire, launcher_open, launcher_load, launcher_close,
		gp25_load, module_shell, module_pump, module_shot,
		// Equipment.
		belly, use, flare, stow, vest_gun, mine, case_open, sensor_fold,
		// Vehicles, mounted guns and scripted scenes.
		steer, turret, zoom, aim, lock_on, crawl, pull_out, draw_back, count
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
		static constexpr std::size_t capsule_capacity = 48, model_capacity = 64, bone_capacity = 160;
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
		// Another part of the last model, moved by the same bones.
		void add_part(mesh shape, float glow) noexcept
		{
			if (!model_count || model_count == model_capacity) return;
			auto part = models[model_count - 1];
			part.shape = shape;
			part.glow = glow;
			models[model_count++] = part;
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
		bool keeps_grip{}; // Grip only stays held while something else is explained.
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
		// The finger lights up with its control: that is what the player copies.
		const auto finger = [](float pressed, bool shown) { return shown ? .20f + .75f * std::min(1.f, pressed) : 0.f; };
		const float thumb = std::max({state.button, state.click, std::abs(state.stick)});
		out.add_part(mesh::thumb, finger(thumb, state.shows_stick || state.shows_button));
		out.add_part(mesh::index_finger, finger(state.trigger, state.shows_trigger));
		out.add_part(mesh::grip_fingers, finger(state.grip, state.shows_grip) * (state.keeps_grip ? .5f : 1.f));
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
		if (state.shows_grip && !state.keeps_grip)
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
	namespace detail
	{
		inline constexpr vec old_grip{.078f, .030f, 0}; // From the wrist of a keyed pose to its fist.
		inline float pulse(float t, float from, float full, float release, float end) noexcept
		{
			return ramp(t, from, full) * (1 - ramp(t, release, end));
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
		// The same controller again, large and beside the scene, turned so its trigger
		// and grip face the player. `stage_yaw` is how far the stage itself is turned, see stage().
		inline constexpr float right_side = -62, left_side = 62;
		inline void add_close_up(figure& out, const models& source, bool left, const input& state, vec at, float size,
			float stage_yaw) noexcept
		{
			anchor grip{at, yaw_left(-stage_yaw + (left ? -72.f : 72.f)), size};
			// A button is on the face, so show it the way the player sees the controller.
			if (state.shows_button)
				grip.rotation = spatial_math::multiply(yaw_left(-stage_yaw + (left ? -12.f : 12.f)), pitch_up(34));
			add_controller(out, source, grip, left, state);
			add_cues(out, source, grip, left, state);
		}
		inline void add_close_up(figure& out, const models& source, bool left, const input& state, float shift = 0) noexcept
		{
			add_close_up(out, source, left, state, {.66f + shift, 0, -.56f}, 2.7f, right_side);
		}
	}
}
