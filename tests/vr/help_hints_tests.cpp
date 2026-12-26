#include "component/vr/gameplay/gesture_director.hpp"
#include "component/vr/gameplay/help_hints.hpp"
#include <iostream>

using namespace vr::gameplay::help_hints;

int main()
{
	int failures = 0;
	const auto check = [&](bool ok, const char* what)
	{
		if (!ok) { ++failures; std::cerr << "FAILED: " << what << '\n'; }
	};

	policy climb;
	check(climb.update({0, true, 0}) == hint::climb, "the climb is explained before the first swing");
	check(climb.update({1, true, 2}) == hint::climb, "one pick is not enough");
	check(climb.update({2, true, 3}) == hint::climb, "both picks once is not enough");
	climb.update({3, true, 1});
	climb.update({4, true, 3});
	climb.update({5, true, 2});
	check(climb.update({6, true, 3}) == hint::none, "the hint leaves once the player climbs");
	check(climb.update({7, false, 0}) == hint::none, "nothing is shown after the climb");
	check(climb.update({8, true, 0}) == hint::climb, "a new attempt is explained again");

	policy reload;
	std::uint64_t now = 100;
	// Runs the policy at ten updates per second, as the game does.
	const auto play = [&](std::uint64_t time, bool empty, std::uint64_t weapon)
	{
		auto shown = reload.update({now, false, 0, empty, weapon});
		for (const auto end = now + time; now < end;)
			shown = reload.update({now += 100, false, 0, empty, weapon});
		return shown;
	};
	check(play(2000, true, 1) == hint::none, "a normal reload is not interrupted");
	now += 60000;
	check(play(100, true, 1) == hint::none, "time spent in a menu does not count");
	check(play(1000, true, 1) == hint::reload, "a stuck player gets help");
	check(play(12000, true, 1) == hint::none, "the hint does not stay on screen");
	for (int i = 0; i < policy::reloads + 1; ++i)
	{
		play(100, false, 2);
		play(100, true, 1);
	}
	check(play(4000, true, 1) == hint::reload, "changing weapons does not count as a reload");
	for (int i = 0; i < policy::reloads; ++i)
	{
		play(100, false, 1);
		play(100, true, 1);
	}
	check(play(4000, true, 1) == hint::none, "an experienced player is left alone");

	policy gap;
	now = 100;
	const auto wait = [&](std::uint64_t time, bool waiting)
	{
		auto shown = hint::none;
		for (const auto end = now + time; now < end;)
			shown = gap.update({.now_ms = now += 100, .gap = waiting});
		return shown;
	};
	check(wait(1500, true) == hint::none, "the jump is not explained while the climb still ends");
	check(wait(2000, true) == hint::leap, "the running jump is explained");
	check(wait(12000, true) == hint::none, "the jump instruction rests");
	check(wait(8000, true) == hint::leap, "the jump instruction returns for a stuck player");
	check(wait(100, false) == hint::none, "the jump instruction leaves once the player jumps");
	const auto both = lines(stacked({{"Sprint", true}}, {{"Jump", true}}));
	check(both.size() == 2 && both[0][0].value == "Sprint" && both[1][0].value == "Jump", "two instructions use two lines");

	namespace demo = vr::gameplay::gesture_demo;
	using demo::gesture;
	for (std::size_t i = 1; i < demo::gesture_count; ++i)
		for (const bool left_handed : {false, true})
		{
			const auto value = gesture(i);
			bool shaped = true, close = true, smooth = true, highlighted = false;
			const auto length = demo::period(value);
			demo::figure before;
			for (int frame = 0; frame <= 360; ++frame)
			{
				const auto shown = demo::staged(value, length * frame / 360, left_handed);
				shaped &= shown.count > 10 && shown.count < demo::figure::capacity;
				for (const auto& part : shown.shapes())
				{
					highlighted |= part.color == demo::paint::active;
					for (const auto& point : {part.a, part.b})
						for (const float v : point) shaped &= std::isfinite(v) && std::abs(v) < 3;
					shaped &= part.start_radius > 0 && part.end_radius > 0;
					// Nothing may touch the eyes.
					close &= part.a[0] > .1f && part.b[0] > .1f;
				}
				// The first shape is a palm or an object that never teleports.
				if (frame && before.count == shown.count)
					smooth &= vr::spatial_math::length(vr::spatial_math::sub(shown.parts[0].a, before.parts[0].a)) < .12f;
				before = shown;
			}
			check(shaped, "every gesture stays a complete and finite shape");
			check(close, "every gesture stays in front of the eyes");
			check(smooth, "every gesture moves without jumps");
			check(highlighted, "every gesture highlights what matters");
		}
	check(demo::demonstration(game_text::key::help_climb) == gesture::climb &&
		demo::demonstration(game_text::key::cinematic_skip) == gesture::none, "only gestures get a demonstration");

	demo::director director;
	now = 1000;
	demo::playback shown;
	const auto watch = [&](std::uint64_t time, gesture value, bool limited)
	{
		for (const auto end = now + time; now < end;)
		{
			now += 10;
			director.request(value, limited, now);
			shown = director.update(now);
		}
	};
	watch(1000, gesture::reload, false);
	check(shown.value == gesture::reload && shown.opacity == 1 && shown.seconds > .5, "a requested gesture appears");
	director.request(gesture::grab, true, now);
	shown = director.update(now + 10);
	check(shown.value == gesture::reload, "a second instruction does not cut the first one");
	watch(2000, gesture::none, false);
	check(shown.value == gesture::none && shown.opacity == 0, "the hands leave with the instruction");
	watch(demo::director::mission_budget_ms - 2000, gesture::grab, true);
	check(shown.value == gesture::grab, "a mission instruction is demonstrated");
	watch(5000, gesture::grab, true);
	check(shown.value == gesture::none, "a mission does not repeat the hands forever");
	watch(1000, gesture::grab, false);
	check(shown.value == gesture::grab, "the training camp always shows the hands");

	demo::follower follower;
	follower.update(0, 0, true);
	check(follower.update(.3f, .02f, false) == 0, "a glance leaves the hands in place");
	float yaw{};
	for (int i = 0; i < 200; ++i) yaw = follower.update(3.1f, .02f, false);
	for (int i = 0; i < 200; ++i) yaw = follower.update(-3.1f, .02f, false);
	check(std::abs(std::remainder(yaw + 3.1f, 6.2831853f)) < demo::follower::dead_zone + .01f, "a full turn is followed");

	const auto rows = lines({{"Hold ", false}, {"Trigger", true}, {" now\nthen", false}, {" Grip", true}});
	check(rows.size() == 2 && rows[0].size() == 3 && rows[1].size() == 2 && rows[1][0].value == "then" &&
		rows[1][1].emphasized, "line breaks keep the highlighted words");

	using namespace game_text;
	for (int language = 0; language < int(locale::count); ++language)
		for (const auto id : {key::help_climb, key::help_reload})
		{
			const auto selected = locale(language);
			if (selected != locale::czech && selected != locale::turkish)
				check(has_translation(id, selected), "every game language has the instruction");
			const auto parts = format_runs(id, selected);
			check(!parts.empty() && lines(parts).size() == 2, "every instruction has two lines");
		}
	std::cout << (failures ? "help hints: failed\n" : "help hints: ok\n");
	return failures != 0;
}
