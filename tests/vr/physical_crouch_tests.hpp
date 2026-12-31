#pragma once
#include "component/vr/gameplay/physical_crouch.hpp"
#include "component/vr/gameplay/controller_stance.hpp"

template<class Check> void physical_crouch_tests(Check check)
{
	using namespace vr::controller_input;
	using namespace std::chrono_literals;
	struct fixture
	{
		physical_crouch control;
		clock::time_point at{1s};
		std::uint64_t reference{1};
		float height{};
		posture actual{posture::stand};
		std::optional<posture> pending;
		bool valid{true}, allowed{true}, enabled{true}, manual{}, native_accepts{true};
		int requests{}, transitions{};

		explicit fixture(float start = 1.65f) : height(start) {}

		void sample()
		{
			at += 50ms;
			const auto target = control.consume(height, valid, actual, allowed, at, reference, manual, enabled);
			if (target) ++transitions;
			if (target && stance_binding(*target, int(pending.value_or(actual))))
			{
				++requests;
				if (pending) pending = *target;
				if (native_accepts) actual = *target;
			}
		}
		void hold(int samples = 20)
		{
			for (int i = 0; i < samples; ++i) sample();
		}
		void move(float target)
		{
			const float step = (target - height) / 4;
			for (int i = 0; i < 3; ++i) {height += step; sample();}
			height = target;
			sample();
		}
	};
	{
		fixture f;
		f.hold();
		check(f.requests == 0 && f.control.standing_height().has_value(), "standing reference learns silently");
		f.move(1.30f);
		f.hold(3);
		f.move(1.65f);
		f.hold();
		check(f.requests == 0, "a quick bend below the crouch threshold does not change stance");
		f.move(1.30f);
		f.hold();
		check(f.actual == posture::crouch && f.requests == 1, "a held physical crouch issues one crouch");
		for (int i = 0; i < 20; ++i)
		{
			f.height = i % 2 ? 1.48f : 1.51f;
			f.sample();
		}
		check(f.actual == posture::crouch && f.requests == 1, "the middle height band does not flicker");
		f.move(1.65f);
		f.hold();
		check(f.actual == posture::stand && f.requests == 2, "standing back up issues one stand");
	}
	{
		fixture seated(1.02f);
		seated.hold();
		seated.move(.86f);
		seated.hold();
		check(seated.actual == posture::stand && seated.requests == 0, "seated start and small leaning never issue crouch");
		seated.move(1.66f);
		seated.hold();
		seated.move(1.31f);
		seated.hold();
		check(seated.actual == posture::crouch && seated.requests == 1, "an upward settled height replaces the initial baseline");
	}
	for (int interruption = 0; interruption < 3; ++interruption)
	{
		fixture f;
		f.hold();
		f.move(1.30f);
		f.hold(2);
		if (interruption == 0) ++f.reference;
		if (interruption == 1) f.valid = false;
		if (interruption == 2) f.at += 200ms;
		f.sample();
		check(!f.control.standing_height(), "a tracking interruption forgets the standing height");
		f.valid = true;
		f.hold();
		check(f.requests == 0, "recenter, tracking loss and stale samples cancel a pending crouch");
		f.move(1.65f);
		f.hold();
		f.move(1.30f);
		f.hold();
		check(f.actual == posture::crouch && f.requests == 1, "a fresh movement works after tracking and stance rearm");
	}
	{
		fixture f;
		f.hold();
		const auto standing = f.control.standing_height();
		f.move(1.30f);
		f.hold();
		f.allowed = false;
		f.hold();
		check(f.control.standing_height() == standing && f.transitions == 1,
			"closing the gate keeps the standing height and suspends stance changes");
		f.allowed = true;
		f.hold();
		check(f.actual == posture::crouch && f.transitions == 1, "reopening the gate while low issues nothing");
		f.move(1.65f);
		f.hold();
		check(f.actual == posture::stand && f.requests == 2 && f.transitions == 2,
			"standing after reopening the gate issues exactly one stand");
	}
	{
		fixture f;
		f.hold();
		f.move(1.30f);
		f.hold();
		f.allowed = false;
		f.move(1.47f);
		f.allowed = true;
		f.hold();
		f.move(1.65f);
		f.hold();
		check(f.actual == posture::crouch && f.transitions == 1,
			"reopening in the middle band waits for a new movement from either outer band");
		f.move(1.30f);
		f.hold();
		f.move(1.65f);
		f.hold();
		check(f.actual == posture::stand && f.requests == 2 && f.transitions == 3,
			"fresh crouch and stand work after rearming from the middle band");
	}
	{
		fixture f;
		f.hold();
		f.move(1.30f);
		const auto at = f.at;
		bool repeated_command = false;
		for (int i = 0; i < 40; ++i)
			repeated_command |= f.control.consume(f.height, true, f.actual, true, at, f.reference, false, true).has_value();
		check(!repeated_command, "repeated reads of one tracking sample do not satisfy the hold");
		f.height = .80f;
		f.hold();
		check(f.requests == 0, "a large tracking jump cancels a pending crouch");
	}
	{
		fixture f;
		f.hold();
		f.move(1.30f);
		f.hold();
		f.actual = posture::stand;
		f.manual = true;
		f.sample();
		f.manual = false;
		f.hold();
		check(f.actual == posture::stand && f.requests == 1, "the stick can stand while the head stays low");
		f.move(1.65f);
		f.hold();
		f.move(1.30f);
		f.hold();
		check(f.actual == posture::crouch && f.requests == 2, "head control returns on new physical movement");
		f.move(1.47f);
		f.manual = true;
		f.sample();
		f.manual = false;
		f.move(1.65f);
		f.hold();
		check(f.actual == posture::crouch && f.requests == 2, "manual input wins during an unfinished physical stand");
		f.move(1.30f);
		f.hold();
		f.move(1.65f);
		f.hold();
		check(f.actual == posture::stand && f.requests == 3, "a new crouch and stand can override the stick");
	}
	{
		fixture f;
		f.hold();
		const auto standing = f.control.standing_height();
		f.actual = posture::prone;
		f.move(1.30f);
		f.hold();
		f.move(1.65f);
		f.hold();
		f.move(1.30f);
		f.hold();
		check(f.actual == posture::prone && f.transitions == 0 && f.control.standing_height() == standing,
			"prone suppresses requests and retains the standing height");
		f.actual = posture::crouch;
		f.hold();
		check(f.transitions == 0, "leaving prone while low issues nothing");
		f.move(1.65f);
		f.hold();
		check(f.actual == posture::stand && f.requests == 1 && f.transitions == 1,
			"standing physically after leaving prone issues exactly one stand");
	}
	{
		fixture f;
		f.hold();
		f.move(1.30f);
		f.hold();
		f.native_accepts = false;
		f.move(1.65f);
		f.hold(100);
		check(f.actual == posture::crouch && f.requests == 2, "blocked standing is requested once for a physical stand");
		f.native_accepts = true;
		f.move(1.30f);
		f.hold();
		f.move(1.65f);
		f.hold();
		check(f.actual == posture::stand && f.requests == 3, "new movement retries after blocked standing");
	}
	{
		fixture f;
		f.hold();
		f.move(1.30f);
		f.hold();
		f.pending = posture::crouch;
		f.native_accepts = false;
		f.move(1.65f);
		f.hold();
		check(f.pending == posture::stand && f.actual == posture::crouch, "native stand can remain pending under a ceiling");
		f.move(1.30f);
		f.hold();
		check(f.pending == posture::crouch && f.requests == 3, "a new crouch cancels a pending stand even while already crouched");
	}
	{
		fixture f;
		f.enabled = vr::settings::physical_crouch.default_value;
		f.hold();
		f.move(1.30f);
		f.hold();
		f.move(1.65f);
		f.hold();
		check(!f.control.standing_height() && f.requests == 0, "the setting is off by default and discards head input");
		f.enabled = true;
		f.hold();
		check(f.control.standing_height().has_value(), "enabling physical crouch starts calibration");
		f.enabled = false;
		f.sample();
		check(!f.control.standing_height(), "turning off physical crouch discards its calibration");
	}
	check(overlapping_crouch_drop(14.f, 20.f) == 14.f &&
		overlapping_crouch_drop(25.f, 20.f) == 20.f &&
		overlapping_crouch_drop(-1.f, 20.f) == 0.f &&
		overlapping_crouch_drop(14.f, 0.f) == 0.f,
		"camera keeps the greater drop and preserves native stance at upright head height");
}
