#pragma once
#include "../spatial_math.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

// Animated hands that show a gesture beside its written instruction. Every
// shape is built from capsules in code, so no game model is copied or needed.
// This file knows nothing about the engine: it turns a gesture and a time into
// capsules, in meters, in a frame with x forward, y left and z up.
namespace vr::gameplay::gesture_demo
{
	using spatial_math::anchor;
	using spatial_math::quat;
	using spatial_math::vec;

	enum class gesture
	{
		none, climb, leap, reload, grenade, knife, grab, squeeze,
		goggles_down, goggles_up, sprint, jump, crouch, stand, prone, fire
	};
	enum class paint : std::uint8_t { body, hand, object, active };
	struct capsule
	{
		vec a{}, b{};
		float start_radius{}, end_radius{};
		paint color{};
	};
	struct figure
	{
		static constexpr std::size_t capacity = 96;
		std::array<capsule, capacity> parts{};
		std::size_t count{};
		void add(vec a, vec b, float start_radius, float end_radius, paint color) noexcept
		{
			if (count < capacity) parts[count++] = {a, b, start_radius, end_radius, color};
		}
		std::span<const capsule> shapes() const noexcept { return {parts.data(), count}; }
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

	// The hand frame has x along the fingers, z toward the thumb and the palm
	// facing the other hand. Its origin is the wrist.
	struct hand_state
	{
		bool left{};
		float curl{}; // 0 is open, 1 is a closed fist.
		float index{-1}; // Curl of the index finger when it differs.
		bool trigger{}, grip{}; // Which fingers press a button.
	};
	inline constexpr vec grip_center{.078f, .030f, 0};
	inline vec mirrored(vec v, bool left) noexcept
	{
		if (left) v[1] = -v[1];
		return v;
	}
	inline void add_hand(figure& out, const anchor& wrist, const hand_state& state) noexcept
	{
		const auto place = [&](vec v) { return spatial_math::transform_point(wrist, mirrored(v, state.left)); };
		struct finger { float height, reach; vec lengths; };
		constexpr std::array fingers{finger{.029f, .092f, {.040f, .025f, .019f}}, finger{.010f, .096f, {.045f, .028f, .020f}},
			finger{-.010f, .092f, {.041f, .026f, .019f}}, finger{-.028f, .084f, {.032f, .020f, .017f}}};
		for (std::size_t i = 0; i < fingers.size(); ++i)
		{
			const auto& f = fingers[i];
			const float curl = i == 0 && state.index >= 0 ? state.index : state.curl;
			const auto color = (i == 0 ? state.trigger : state.grip) ? paint::active : paint::hand;
			vec joint{f.reach, 0, f.height};
			out.add(place({.012f, 0, f.height * .65f}), place(joint), .0145f, .0125f, paint::hand);
			float angle = 4 * degree;
			constexpr std::array bends{78.f, 98.f, 62.f};
			float radius = .0105f;
			for (int segment = 0; segment < 3; ++segment)
			{
				angle += bends[segment] * curl * degree;
				const vec next{joint[0] + std::cos(angle) * f.lengths[segment],
					joint[1] + std::sin(angle) * f.lengths[segment], joint[2]};
				out.add(place(joint), place(next), radius, radius - .001f, color);
				joint = next;
				radius -= .001f;
			}
		}
		const vec root{.022f, .010f, .024f};
		const vec knuckle = spatial_math::add(root, mix({.030f, .012f, .034f}, {.028f, .032f, .014f}, state.curl));
		const vec middle = spatial_math::add(knuckle, mix({.026f, .004f, .022f}, {.030f, .012f, .004f}, state.curl));
		const vec tip = spatial_math::add(middle, mix({.022f, .000f, .014f}, {.024f, -.004f, -.004f}, state.curl));
		out.add(place(root), place(knuckle), .0145f, .0125f, paint::hand);
		out.add(place(knuckle), place(middle), .0120f, .0110f, paint::hand);
		out.add(place(middle), place(tip), .0110f, .0095f, paint::hand);
		out.add(place({-.010f, 0, 0}), place({-.15f, 0, 0}), .025f, .034f, paint::body);
	}
	inline void add_object(figure& out, const anchor& wrist, bool left, vec a, vec b, float start, float end,
		paint color = paint::object) noexcept
	{
		out.add(spatial_math::transform_point(wrist, mirrored(a, left)),
			spatial_math::transform_point(wrist, mirrored(b, left)), start, end, color);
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
		case gesture::reload: return 5.0;
		case gesture::grenade: return 5.0;
		case gesture::prone: return 3.2;
		default: return 2.6;
		}
	}
	// Gestures that reach a pocket need the body for scale; the others are shown
	// in front of the player at life size, ready to copy.
	inline bool uses_mannequin(gesture value) noexcept
	{
		return value == gesture::reload || value == gesture::grenade || value == gesture::knife ||
			value == gesture::goggles_down || value == gesture::goggles_up;
	}

	namespace detail
	{
		inline void climb(figure& out, float t) noexcept
		{
			for (const bool left : {false, true})
			{
				const float p = std::fmod(t + (left ? .5f : 0.f), 1.f), side = left ? .17f : -.17f;
				const std::array keys{key{0, {.36f, side, .10f}, 0}, key{.11f, {.28f, side, .19f}, 48},
					key{.19f, {.46f, side, .17f}, -4}, key{.72f, {.46f, side, -.16f}, -4},
					key{.80f, {.38f, side, -.14f}, 8}, key{1, {.36f, side, .10f}, 0}};
				const auto wrist = sample(keys, p);
				const bool holds = p > .06f && p < .73f;
				add_hand(out, wrist, {left, 1, holds ? .8f : .25f, holds, false});
				const float y = grip_center[1], x = grip_center[0];
				add_object(out, wrist, left, {x, y, -.07f}, {x, y, .27f}, .011f, .011f);
				add_object(out, wrist, left, {x, y, .27f}, {x + .15f, y, .235f}, .011f, .004f);
				add_object(out, wrist, left, {x, y, .27f}, {x - .07f, y, .265f}, .011f, .014f);
				// A bead marks the point that holds while the trigger is pressed.
				if (p > .18f && p < .73f)
					add_object(out, wrist, left, {x + .15f, y, .235f}, {x + .152f, y, .235f}, .014f, .014f, paint::active);
			}
		}
		// Controller with a thumb stick. Tilt follows the push, press lowers it.
		inline void stick(figure& out, bool left, float forward, float press, bool active) noexcept
		{
			const float side = left ? .13f : -.13f;
			const anchor wrist{{.36f, side, -.02f}, spatial_math::multiply(yaw_left(left ? -8.f : 8.f), pitch_up(22))};
			const float y = grip_center[1], x = grip_center[0];
			add_object(out, wrist, left, {x - .012f, y, -.055f}, {x, y, .030f}, .017f, .019f);
			add_object(out, wrist, left, {x + .002f, y, .042f}, {x + .010f, y, .044f}, .030f, .030f);
			const vec base{x + .004f, y, .066f};
			const vec cap{base[0] + forward * .020f, y, base[2] + .022f - press * .010f};
			const auto color = active ? paint::active : paint::object;
			add_object(out, wrist, left, base, cap, .006f, .006f, color);
			add_object(out, wrist, left, {cap[0] - .003f, cap[1], cap[2]}, {cap[0] + .003f, cap[1], cap[2]}, .012f, .012f, color);
			add_hand(out, wrist, {left, .82f, .55f});
			// The posed thumb lies on the grip; replace it with one on the stick.
			out.count -= 4;
			const auto place = [&](vec v) { return spatial_math::transform_point(wrist, mirrored(v, left)); };
			const vec tip{cap[0] + .004f, cap[1], cap[2] + .017f}, knuckle{.036f, .012f, .062f}, middle{.058f, .022f, .092f};
			out.add(place({.022f, .010f, .024f}), place(knuckle), .0145f, .0125f, paint::hand);
			out.add(place(knuckle), place(middle), .0120f, .0110f, paint::hand);
			out.add(place(middle), place(tip), .0110f, .0095f, active ? paint::active : paint::hand);
			out.add(place({-.010f, 0, 0}), place({-.15f, 0, 0}), .025f, .034f, paint::body);
			if (!active) return;
			const auto world = [&](vec v) { return spatial_math::add(place(cap), v); };
			if (press > .5f)
			{
				// A ring around the stick means a click.
				constexpr int sides = 12;
				const auto point = [&](int n)
				{
					const float angle = float(n) * 360 / sides * degree;
					return world({std::cos(angle) * .042f, std::sin(angle) * .042f, .012f});
				};
				for (int n = 0; n < sides; ++n) out.add(point(n), point(n + 1), .0042f, .0042f, paint::active);
			}
			else if (std::abs(forward) > .3f)
			{
				// An arrow beside the thumb means a push. Pointing up reads as forward.
				const float d = forward > 0 ? 1.f : -1.f, y_offset = left ? -.062f : .062f;
				const vec end{d * .030f, y_offset, d * .040f}, start{d * -.030f, y_offset, d * -.040f};
				out.add(world(start), world(end), .0048f, .0048f, paint::active);
				for (const float w : {-1.f, 1.f})
					out.add(world({end[0] - d * .015f, y_offset + w * .022f, end[2] - d * .020f}), world(end), .0048f,
						.0048f, paint::active);
			}
		}
		inline void leap(figure& out, float t) noexcept
		{
			// Run first: push and click the left stick. Then click the right one.
			const float push = ramp(t, .04f, .16f) * (1 - ramp(t, .90f, .98f));
			const float run = ramp(t, .22f, .27f) * (1 - ramp(t, .36f, .41f));
			const float hop = ramp(t, .58f, .63f) * (1 - ramp(t, .74f, .79f));
			stick(out, true, push, run, push > .3f);
			stick(out, false, 0, hop, hop > .3f);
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
			out.add(shoulder, elbow, .046f, .040f, paint::body);
			out.add(elbow, wrist, .040f, .028f, paint::body);
		}
		// Hands and objects first: the renderer draws the body behind them.
		inline void torso(figure& out, bool waist, bool chest) noexcept
		{
			out.add({.015f, 0, .01f}, {-.01f, 0, .07f}, .080f, .092f, paint::body);
			out.add({-.02f, 0, -.09f}, {-.02f, 0, -.16f}, .045f, .050f, paint::body);
			out.add({-.02f, .15f, -.21f}, {-.02f, -.15f, -.21f}, .062f, .062f, paint::body);
			out.add({-.01f, .075f, -.29f}, {-.01f, .065f, -.52f}, .100f, .085f, paint::body);
			out.add({-.01f, -.075f, -.29f}, {-.01f, -.065f, -.52f}, .100f, .085f, paint::body);
			out.add({-.01f, .080f, -.62f}, {-.01f, -.080f, -.62f}, .095f, .095f, paint::body);
			if (waist) out.add({.10f, .075f, -.60f}, {.10f, .075f, -.66f}, .034f, .034f, paint::active);
			if (chest) out.add({.105f, .055f, -.34f}, {.105f, .055f, -.39f}, .032f, .032f, paint::active);
		}
		inline constexpr vec left_shoulder{-.02f, .19f, -.22f}, right_shoulder{-.02f, -.19f, -.22f};

		inline void add_pair(figure& out, const anchor& right, hand_state right_state, const anchor& left,
			hand_state left_state) noexcept
		{
			right_state.left = false;
			left_state.left = true;
			add_hand(out, right, right_state);
			--out.count; // The full arm replaces the forearm stub.
			add_hand(out, left, left_state);
			--out.count;
			arm(out, right_shoulder, right.position, false);
			arm(out, left_shoulder, left.position, true);
		}

		inline void reload(figure& out, float t) noexcept
		{
			const anchor right{{.26f, -.12f, -.30f}, pitch_up(4)};
			const vec grip = spatial_math::transform_point(right, grip_center);
			const auto gun = [&](vec v) { return spatial_math::add(grip, v); };
			// Generic rifle: the instruction covers every magazine weapon.
			out.add(gun({0, 0, -.05f}), gun({.02f, 0, .035f}), .015f, .017f, paint::object);
			out.add(gun({-.24f, 0, .040f}), gun({.10f, 0, .055f}), .030f, .026f, paint::object);
			out.add(gun({.10f, 0, .055f}), gun({.30f, 0, .055f}), .024f, .020f, paint::object);
			out.add(gun({.30f, 0, .058f}), gun({.46f, 0, .058f}), .009f, .009f, paint::object);
			// Magazine positions are its top end; the hand holds it from below.
			const vec seated = gun({.115f, 0, .020f}), pulled = gun({.13f, .03f, -.17f}), pocket{.13f, .085f, -.55f};
			const vec below = gun({.115f, 0, -.10f});
			const bool old_magazine = t < .30f, carried = t >= .46f && t < .78f;
			vec hand = seated;
			if (t < .10f) hand = mix(gun({.21f, .02f, .035f}), seated, ramp(t, 0, .10f));
			else if (t < .24f) hand = mix(seated, pulled, ramp(t, .10f, .24f));
			else if (t < .46f) hand = mix(pulled, pocket, ramp(t, .26f, .42f));
			else if (t < .68f) hand = mix(pocket, below, ramp(t, .48f, .66f));
			else if (t < .78f) hand = mix(below, seated, ramp(t, .68f, .76f));
			else hand = mix(seated, gun({.21f, .02f, .035f}), ramp(t, .82f, .95f));
			vec magazine = seated;
			if (old_magazine)
			{
				magazine = hand;
				if (t < .10f) magazine = seated;
				if (t > .24f) magazine = spatial_math::add(pulled, {0, 0, -5.f * (t - .24f) * (t - .24f) * 25});
			}
			else if (carried) magazine = hand;
			if (old_magazine || t >= .46f)
				out.add(magazine, spatial_math::add(magazine, {.025f, 0, -.13f}), .017f, .017f,
					t > .08f && t < .80f ? paint::active : paint::object);
			const bool gripping = (t > .08f && t < .24f) || (t > .44f && t < .78f);
			const vec held = spatial_math::add(hand, {.018f, 0, -.085f});
			const quat turn = spatial_math::multiply(yaw_left(-28), pitch_up(14));
			const anchor left{spatial_math::sub(held, spatial_math::rotate(turn, mirrored(grip_center, true))), turn};
			add_pair(out, right, {false, .9f, .5f}, left, {true, gripping ? .85f : .35f, -1, false, gripping});
			torso(out, t > .28f && t < .50f, false);
		}
		inline void grenade(figure& out, float t) noexcept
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
			const bool held = t > .13f && t < .73f, pinning = t > .35f && t < .56f;
			vec body = spatial_math::transform_point(right, spatial_math::add(grip_center, {.004f, .004f, .010f}));
			if (!held && t >= .73f)
			{
				const float s = (t - .73f) * 5;
				const auto released = spatial_math::transform_point(sample(right_keys, .73f), grip_center);
				body = spatial_math::add(released, {s * .75f, 0, s * .25f - s * s * .45f});
			}
			else if (!held) body = chest;
			if (t < .92f)
			{
				out.add(body, spatial_math::add(body, {0, 0, .022f}), .030f, .027f, paint::object);
				out.add(spatial_math::add(body, {0, 0, .045f}), spatial_math::add(body, {0, 0, .058f}), .012f, .010f,
					paint::object);
			}
			if (t > .13f && t < .56f)
			{
				const auto ring = pinning && t > .40f
					? spatial_math::transform_point(left, mirrored({.120f, .035f, .026f}, true))
					: spatial_math::add(body, {0, .020f, .055f});
				for (int i = 0; i < 6; ++i)
				{
					const auto point = [&](int n)
					{
						const float angle = float(n) * 60 * degree;
						return spatial_math::add(ring, {std::cos(angle) * .014f, 0, std::sin(angle) * .014f});
					};
					out.add(point(i), point(i + 1), .0032f, .0032f, paint::active);
				}
			}
			add_pair(out, right, {false, held ? .72f : .1f, -1, false, held}, left,
				{true, .8f, pinning ? .62f : .2f, pinning, false});
			torso(out, false, t < .15f);
		}
		inline void knife(figure& out, float t) noexcept
		{
			const std::array right_keys{key{0, {.24f, -.16f, -.40f}, 0, 10}, key{.22f, {.055f, -.040f, -.36f}, 10, 40},
				key{.30f, {.055f, -.040f, -.36f}, 10, 40}, key{.52f, {.12f, -.22f, -.12f}, 25, 0},
				key{.64f, {.42f, -.10f, -.20f}, -50, 10}, key{.80f, {.42f, -.10f, -.20f}, -50, 10},
				key{1, {.24f, -.16f, -.40f}, 0, 10}};
			const auto right = sample(right_keys, t);
			const bool held = t > .23f && t < .92f;
			if (held)
			{
				add_object(out, right, false, {.078f, .03f, -.05f}, {.078f, .03f, .05f}, .012f, .012f);
				add_object(out, right, false, {.078f, .03f, .06f}, {.10f, .03f, .22f}, .012f, .003f, paint::active);
			}
			const anchor left{{.20f, .18f, -.46f}, yaw_left(-10)};
			add_pair(out, right, {false, held ? .95f : .1f, -1, false, held}, left, {true, .35f});
			torso(out, false, t < .26f);
		}
		inline void goggles(figure& out, float t, bool lower) noexcept
		{
			const float travel = ramp(t, .34f, .60f), down = lower ? travel : 1 - travel;
			const vec raised{.115f, 0, .145f}, worn{.125f, 0, .015f};
			const vec at = mix(raised, worn, down);
			for (const float side : {-.034f, .034f})
				out.add(spatial_math::add(at, {-.01f, side, 0}), spatial_math::add(at, {.045f, side, 0}), .024f, .022f,
					paint::active);
			const anchor away{{.24f, -.17f, -.38f}, yaw_left(8)};
			const vec reach = spatial_math::add(at, {-.012f, -.115f, -.018f});
			const float held = ramp(t, .06f, .28f) * (1 - ramp(t, .70f, .94f));
			const anchor right{mix(away.position, reach, held),
				spatial_math::multiply(yaw_left(8 + 38 * held), pitch_up(20 * held))};
			const bool gripping = t > .29f && t < .66f;
			add_pair(out, right, {false, gripping ? .75f : .25f, -1, gripping, gripping},
				{{.20f, .18f, -.46f}, yaw_left(-10)}, {true, .35f});
			torso(out, false, false);
		}
		// One life-size hand that closes on a rope, or squeezes the trigger.
		inline void grab(figure& out, float t, bool trigger) noexcept
		{
			const float closed = ramp(t, trigger ? .20f : .34f, trigger ? .32f : .46f) * (1 - ramp(t, .84f, .94f));
			const float reach = trigger ? 1.f : ramp(t, .02f, .30f);
			const anchor right{{.24f + .14f * reach, -.12f, -.04f}, pitch_up(6)};
			const vec rope{.38f + .078f, -.09f, -.04f};
			out.add(spatial_math::add(rope, {0, 0, -.26f}), spatial_math::add(rope, {0, 0, .30f}), .011f, .011f, paint::object);
			const bool active = closed > .6f;
			add_hand(out, right, {false, trigger ? .92f : .12f + .80f * closed, trigger ? .2f + .6f * closed : -1,
				active && trigger, active && !trigger});
		}
		inline void fire(figure& out, float t) noexcept
		{
			const float squeeze = ramp(t, .30f, .38f) * (1 - ramp(t, .62f, .72f));
			const anchor right{{.34f, -.12f, -.06f}, pitch_up(3)};
			add_object(out, right, false, {.072f, .03f, -.06f}, {.082f, .03f, .035f}, .015f, .017f);
			add_object(out, right, false, {.02f, .03f, .058f}, {.21f, .03f, .058f}, .018f, .018f);
			add_hand(out, right, {false, .92f, .22f + .5f * squeeze, squeeze > .4f});
			if (squeeze > .7f)
				for (const float angle : {-35.f, 0.f, 35.f})
				{
					const vec tip{.245f + .05f * std::cos(angle * degree), .03f, .058f + .05f * std::sin(angle * degree)};
					add_object(out, right, false, {.235f, .03f, .058f}, tip, .005f, .002f, paint::active);
				}
		}
	}

	inline figure pose(gesture value, double seconds) noexcept
	{
		figure out;
		const float t = phase(seconds, period(value));
		// A single push or click of one stick, held long enough to read.
		const float tap = ramp(t, .24f, .34f) * (1 - ramp(t, .60f, .70f));
		const float hold = ramp(t, .14f, .24f) * (1 - ramp(t, .84f, .92f));
		switch (value)
		{
		case gesture::none: break;
		case gesture::climb: detail::climb(out, t); break;
		case gesture::leap: detail::leap(out, t); break;
		case gesture::reload: detail::reload(out, t); break;
		case gesture::grenade: detail::grenade(out, t); break;
		case gesture::knife: detail::knife(out, t); break;
		case gesture::grab: detail::grab(out, t, false); break;
		case gesture::squeeze: detail::grab(out, t, true); break;
		case gesture::goggles_down: detail::goggles(out, t, true); break;
		case gesture::goggles_up: detail::goggles(out, t, false); break;
		case gesture::sprint: detail::stick(out, true, hold, tap, hold > .3f); break;
		case gesture::jump: detail::stick(out, false, 0, tap, tap > .3f); break;
		case gesture::crouch: detail::stick(out, false, -tap, 0, tap > .3f); break;
		case gesture::stand: detail::stick(out, false, tap, 0, tap > .3f); break;
		case gesture::prone: detail::stick(out, false, -hold, 0, hold > .3f); break;
		case gesture::fire: detail::fire(out, t); break;
		}
		return out;
	}

	// Sticks keep their own hand; a reload, a throw and a shot follow the player's.
	inline bool follows_handedness(gesture value) noexcept
	{
		return uses_mannequin(value) || value == gesture::grab || value == gesture::squeeze || value == gesture::fire;
	}
	// Where the demonstration stands relative to the eyes: beside the aim, except
	// for climbing, where the player is meant to copy it directly.
	inline anchor stage(gesture value, bool left_handed) noexcept
	{
		if (value == gesture::climb) return {{.34f, 0, -.16f}, {0, 0, 0, 1}, .75f};
		if (uses_mannequin(value))
		{
			// Side view: the pocket, the weapon and both hands stay visible.
			const float side = left_handed ? -1.f : 1.f;
			return {{.95f, .42f * side, .02f}, yaw_left(-62 * side), .75f};
		}
		return {{.22f, .20f, -.17f}, yaw_left(14), 1};
	}
	// Moves the figure to its stage, as seen from the player's eyes.
	inline figure staged(gesture value, double seconds, bool left_handed) noexcept
	{
		auto out = pose(value, seconds);
		const auto at = stage(value, left_handed && uses_mannequin(value));
		const bool flip = left_handed && follows_handedness(value);
		for (std::size_t i = 0; i < out.count; ++i)
		{
			auto& part = out.parts[i];
			part.a = spatial_math::transform_point(at, mirrored(part.a, flip));
			part.b = spatial_math::transform_point(at, mirrored(part.b, flip));
			part.start_radius *= at.scale;
			part.end_radius *= at.scale;
		}
		return out;
	}
}
