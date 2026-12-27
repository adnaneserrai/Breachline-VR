#include "component/vr/gameplay/gesture_director.hpp"
#include "component/vr/gameplay/help_hints.hpp"
#include <fstream>
#include <iostream>
#include <iterator>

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

	policy lesson;
	now = 100;
	const auto teach = [&](std::uint64_t time, bool empty)
	{
		auto shown = hint::none;
		for (const auto end = now + time; now < end;)
			shown = lesson.update({.now_ms = now += 100, .empty = empty, .weapon = 1, .lesson = true});
		return shown;
	};
	check(teach(2000, false) == hint::none, "the training camp waits for the first shots");
	check(teach(1000, true) == hint::reload, "the training camp teaches the reload at once");
	check(teach(35000, true) == hint::none, "the lesson leaves room for other instructions");
	check(teach(12000, true) == hint::reload, "the lesson returns until the weapon is loaded");
	check(teach(1000, false) == hint::none, "the lesson leaves with the reload");
	check(teach(1000, true) == hint::reload, "the lesson is repeated once");
	teach(1000, false);
	check(teach(5000, true) == hint::none, "a player who has learned it is left alone");
	check(needs_reload(20, 30, 90, true) && !needs_reload(21, 30, 90, true) && !needs_reload(20, 30, 90, false) &&
		needs_reload(0, 30, 90, false) && !needs_reload(0, 30, 0, true) && !needs_reload(-1, 30, 90, true),
		"only the training camp teaches the reload before the magazine is empty");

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
	// Run from the repository root, like the build does.
	std::ifstream file("src/client/resources/gesture_models.bin", std::ios::binary);
	std::vector<char> bytes(std::istreambuf_iterator<char>(file), {});
	demo::models source;
	const auto view = std::as_bytes(std::span(bytes));
	check(!bytes.empty() && demo::models::load(view, source), "the gesture models load");
	demo::models refused;
	check(!demo::models::load(view.first(view.size() / 2), refused) && !demo::models::load({}, refused) &&
		refused.vertices.empty(), "a damaged model file is refused");
	for (std::size_t i = 1; i < demo::gesture_count && !source.vertices.empty(); ++i)
		for (const bool left_handed : {false, true})
		{
			const auto value = gesture(i);
			bool shaped = true, close = true, smooth = true, upright = true;
			float pressed = 0;
			const auto length = demo::period(value);
			vr::spatial_math::vec before{};
			for (int frame = 0; frame <= 360; ++frame)
			{
				const auto shown = demo::staged(source, value, length * frame / 360, left_handed);
				shaped &= shown.model_count >= 7 && shown.model_count < demo::figure::model_capacity &&
					shown.bone_count < demo::figure::bone_capacity && shown.capsule_count < demo::figure::capsule_capacity;
				std::size_t shells = 0;
				vr::spatial_math::vec shell{};
				for (std::size_t n = 0; n < shown.model_count; ++n)
				{
					const auto& part = shown.models[n];
					const auto& bone = shown.bones[part.first_bone];
					const vr::spatial_math::vec point{bone.rows[0][3], bone.rows[1][3], bone.rows[2][3]};
					for (const float v : point) shaped &= std::isfinite(v) && std::abs(v) < 3;
					if (part.shape < demo::mesh::hand)
					{
						pressed = std::max(pressed, part.glow);
						const auto& r = bone.rows;
						const float turn = r[0][0] * (r[1][1] * r[2][2] - r[1][2] * r[2][1]) -
							r[0][1] * (r[1][0] * r[2][2] - r[1][2] * r[2][0]) + r[0][2] * (r[1][0] * r[2][1] - r[1][1] * r[2][0]);
						upright &= turn > 0; // A mirrored controller would show mirrored letters.
					}
					if (part.shape != demo::mesh::right_shell && part.shape != demo::mesh::left_shell) continue;
					if (!shells++) shell = point;
					close &= point[0] > .3f; // Nothing may touch the eyes.
				}
				shaped &= shells > 0;
				if (frame) smooth &= vr::spatial_math::length(vr::spatial_math::sub(shell, before)) < .08f;
				before = shell;
			}
			check(shaped, "every gesture stays a complete and finite shape");
			check(close, "every gesture stays in front of the eyes");
			check(smooth, "every gesture moves without jumps");
			check(upright, "a left-handed player sees a real left controller");
			check(pressed > .95f, "every gesture lights the control to press");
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

	for (int i = 0; i < 200; ++i)
	{
		now += 10;
		director.request(gesture::fire, false, now);
		director.request(gesture::reload, false, now, true);
		shown = director.update(now);
	}
	check(shown.value == gesture::reload && shown.opacity == 1, "the reload lesson takes the place of another gesture");
	watch(2000, gesture::fire, false);
	check(shown.value == gesture::fire, "the other gesture comes back after the lesson");

	{
		demo::placement place;
		const auto focus = demo::focus(gesture::fire, false);
		vr::spatial_math::vec eyes{10, 20, 1.6f};
		demo::placement::result at;
		const auto step = [&](float yaw, vr::spatial_math::vec move, int frames, bool restart = false)
		{
			for (int i = 0; i < frames; ++i)
			{
				eyes = vr::spatial_math::add(eyes, move);
				at = place.update(eyes, yaw, .01f, focus, demo::placement::reach, restart);
			}
		};
		step(.5f, {}, 1, true);
		const auto start = at.origin;
		check(at.opacity == 1 && at.yaw == .5f && start == eyes, "a gesture appears in front of the player");
		step(1.5f, {-.003f, .004f, 0}, 100);
		check(at.origin == start && at.yaw == .5f && at.opacity == 1, "looking and walking around leaves it in place");
		step(3.5f, {}, 100);
		check(at.origin == start, "a glance behind leaves it in place");
		step(3.5f, {}, 600);
		check(at.origin == eyes && at.yaw == 3.5f && at.opacity == 1, "a player who turned away finds it in front again");
		step(3.5f, {.03f, 0, 0}, 400);
		step(3.5f, {}, 300);
		check(at.opacity == 1 && vr::spatial_math::length(vr::spatial_math::sub(at.origin, eyes)) < demo::placement::reach,
			"a player who walked away finds it nearby");
		const auto rested = at.origin;
		step(3.5f, {.005f, 0, 0}, 100);
		check(at.origin == rested, "it stays in place again after the walk");
		step(0, {.15f, 0, 0}, 300);
		float lowest = 1;
		for (int i = 0; i < 500; ++i) step(0, {.15f, 0, 0}, 1), lowest = std::min(lowest, at.opacity);
		check(lowest == 1, "it travels with a moving vehicle without flashing");
	}

	const auto rows = lines({{"Hold ", false}, {"Trigger", true}, {" now\nthen", false}, {" Grip", true}});
	check(rows.size() == 2 && rows[0].size() == 3 && rows[1].size() == 2 && rows[1][0].value == "then" &&
		rows[1][1].emphasized, "line breaks keep the highlighted words");

	using namespace game_text;
	for (int language = 0; language < int(locale::count); ++language)
		for (const auto id : {key::help_climb, key::help_reload, key::help_reload_button})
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
