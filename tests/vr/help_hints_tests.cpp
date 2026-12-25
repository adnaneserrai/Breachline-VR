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
	check(reload.update({100, false, 0, true}) == hint::none, "a normal reload is not interrupted");
	check(reload.update({3100, false, 0, true}) == hint::reload, "a stuck player gets help");
	check(reload.update({15100, false, 0, true}) == hint::none, "the hint does not stay on screen");
	for (int i = 0; i < policy::reloads; ++i)
	{
		reload.update({20000, false, 0, false});
		reload.update({20001, false, 0, true});
	}
	check(reload.update({24000, false, 0, true}) == hint::none, "an experienced player is left alone");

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
