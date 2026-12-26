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
