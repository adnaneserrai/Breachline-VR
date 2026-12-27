#include "component/vr/gameplay/gesture_director.hpp"
#include "component/vr/gameplay/help_hints.hpp"
#include "component/vr/gameplay/tutorial_catalog.hpp"
#include "component/vr/gameplay/weapon_guide.hpp"
#include "component/vr/hud_prompts.hpp"
#include <fstream>
#include <iostream>
#include <iterator>

using namespace vr::gameplay::help_hints;

template <class Check> void tutorial_tests(Check check)
{
	namespace tutorials = vr::gameplay::tutorials;
	std::size_t total{};
	for (const auto& group : tutorials::categories)
	{
		check(!group.lessons.empty() && group.lessons.size() <= 12, "a category fits on one page");
		for (const auto& entry : group.lessons)
		{
			++total;
			check(entry.count() > 0, "every lesson has a demonstration");
			for (const auto& step : entry.steps)
			{
				const bool used = &step < entry.steps.data() + entry.count();
				check(used == (step.demo != vr::gameplay::gesture_demo::gesture::none), "a lesson has no empty step in the middle");
				if (!used) continue;
				for (int language = 0; language < int(game_text::locale::count); ++language)
				{
					const auto selected = game_text::locale(language);
					if (selected == game_text::locale::czech || selected == game_text::locale::turkish) continue;
					check(game_text::has_translation(entry.title, selected), "every language names every lesson");
					check(bool(vr::hud_prompts::compose(step.text, selected, {1, true, {}})), "every language explains every lesson");
					if (step.more != game_text::key{})
						check(bool(vr::hud_prompts::compose(step.more, selected, {1, true, {}})), "every language explains the second gesture");
				}
			}
		}
	}
	check(total == 33, "no lesson is lost");
	check(!tutorials::find(4, 0) && !tutorials::find(0, 99) && tutorials::find(3, 0), "only existing lessons can be chosen");

	tutorials::replay replay;
	std::uint64_t now = 1000;
	tutorials::replay::view view;
	const auto run = [&](std::uint64_t duration, bool menu, bool ready = true)
	{
		for (std::uint64_t end = now + duration; now < end; now += 10) view = replay.update(now, ready, menu);
		return bool(view);
	};
	check(!run(1000, false), "nothing plays before a choice");
	const auto* belt = tutorials::find(1, 0);
	replay.choose(belt);
	check(!run(9000, true), "the lesson waits for the menu to close");
	check(run(100, false) && view.index == 0 && view.count == 6, "it starts with the first step");
	check(run(tutorials::replay::step_ms, false) && view.index == 1, "the next step follows");
	check(run(tutorials::replay::step_ms * 4, false) && view.index == 5, "every step is shown");
	check(!run(tutorials::replay::step_ms, false), "the lesson ends by itself");
	replay.choose(belt);
	check(run(3000, false) && !run(100, true) && !run(1000, false), "opening a menu ends the lesson");
	replay.choose(tutorials::find(0, 0));
	check(!run(1000, false, false) && run(20000, false) && !run(5000, false), "a short interruption does not lose the lesson");
	replay.choose(belt);
	check(!run(6000, true, false) && !run(1000, false), "a choice does not survive the end of the mission");
}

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

	scene_policy scenes;
	now = 100;
	const auto stay = [&](scene place, bool acting, std::uint64_t time)
	{
		auto shown = scene::none;
		for (const auto end = now + time; now < end;) shown = scenes.update(place, acting, now += 100);
		return shown;
	};
	check(stay(scene::turret, false, 1000) == scene::none, "a scene starts without a text in the way");
	check(stay(scene::turret, false, 1000) == scene::turret, "a mounted gun is explained");
	check(stay(scene::turret, true, 3000) == scene::none, "the text leaves once the gun is held");
	check(stay(scene::none, false, 1000) == scene::none && stay(scene::turret, false, 5000) == scene::none,
		"a gesture the player knows is not explained again");
	check(stay(scene::crawl, false, 2000) == scene::crawl, "every scene is learned on its own");
	for (int n = 0; n < 3; ++n)
	{
		check(stay(scene::lock_on, false, 2000) == scene::lock_on, "a guided launcher is explained");
		stay(scene::none, false, 500);
	}
	check(stay(scene::lock_on, false, 2000) == scene::none, "a scene is explained a few times only");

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
			// Two gestures are about the arms alone.
			check(pressed > .95f || value == gesture::aim || value == gesture::draw_back, "every gesture lights the control to press");
		}
	check(demo::same_place(gesture::module_shell, gesture::module_pump, 700) &&
		!demo::same_place(gesture::module_shell, gesture::module_pump, 9000) &&
		!demo::same_place(gesture::reload, gesture::module_shell, 100), "a weapon keeps its place between its steps");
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

	{
		namespace guide = vr::gameplay::weapon_guide;
		namespace weapons = vr::gameplay::weapons;
		using guide::step;
		using weapons::action_state;

		// The machine gun of the airport mission, from empty to ready.
		const weapons::mechanics::rules belt{.magazine_capacity = 100, .release = weapons::mechanics::magazine_release::physical_pull,
			.feed = weapons::mechanics::feed_type::open_bolt, .belt_fed = true};
		weapons::mechanics::state gun{.weapon = 1, .instance_generation = 1, .revision = 1, .magazine_inserted = true, .reserve_rounds = 100};
		check(guide::next(belt, gun) == step::cover_open, "an empty machine gun is opened first");
		gun.belt.cover = 1;
		check(guide::next(belt, gun) == step::box_remove, "then the empty box is removed");
		gun.magazine_inserted = false;
		check(guide::next(belt, gun) == step::box_insert, "then a new box is inserted");
		gun.magazine_inserted = true;
		gun.magazine_rounds = 100;
		check(guide::next(belt, gun) == step::belt_lay, "then the belt is laid");
		gun.belt.laid = true;
		check(guide::next(belt, gun) == step::cover_close, "then the cover is closed");
		gun.belt.cover = 0;
		check(guide::next(belt, gun) == step::handle, "then the handle is pulled");
		gun.action = action_state::cocked_open;
		check(guide::next(belt, gun) == step::none, "a ready machine gun needs nothing");
		auto spent = gun;
		spent.belt.laid = false;
		spent.magazine_rounds = spent.reserve_rounds = 0;
		check(guide::next(belt, spent) == step::none, "without ammunition there is nothing to explain");
		auto bridged = belt;
		bridged.belt_bridge = true;
		weapons::mechanics::state rpd{.weapon = 1, .instance_generation = 1, .revision = 1, .magazine_inserted = true, .reserve_rounds = 100};
		check(guide::next(bridged, rpd) == step::bridge_open, "a sight over the cover is opened first");
		rpd.belt.bridge = 1;
		check(guide::next(bridged, rpd) == step::cover_open, "the cover follows the sight");

		weapons::mechanics::rules rifle{.magazine_capacity = 30, .last_round_lock = true, .release_control = true, .plus_one = true};
		weapons::mechanics::state m4{.weapon = 1, .instance_generation = 1, .revision = 1, .magazine_inserted = true, .magazine_rounds = 30,
			.action = action_state::locked_open};
		check(guide::next(rifle, m4) == step::bolt_release, "a locked rifle is closed with the button");
		m4.action = action_state::closed;
		check(guide::next(rifle, m4) == step::charge, "a closed rifle needs its handle");
		m4.chamber_loaded = true;
		check(guide::next(rifle, m4) == step::none, "a loaded rifle needs nothing");

		const weapons::tube::rules pump{.capacity = 7, .drive = weapons::tube::action_drive::pump};
		weapons::tube::state shotgun{.weapon = 1, .instance_generation = 1, .revision = 1, .reserve = 10};
		check(guide::next(pump, shotgun) == step::shell, "an empty shotgun needs a shell");
		shotgun.stored = 1;
		check(guide::next(pump, shotgun) == step::pump, "a shell in the tube needs the pump");
		shotgun.stored = 0;
		shotgun.chamber = true;
		check(guide::next(pump, shotgun) == step::none, "a chambered shotgun is ready");

		const weapons::break_action::rules thumper{.capacity = 1};
		weapons::break_action::state m79{.weapon = 1, .instance_generation = 1, .revision = 1, .spent = 1, .reserve = 5};
		check(guide::next(thumper, m79) == step::break_open, "a fired barrel is opened");
		m79.phase = weapons::break_action::action::open;
		m79.hinge = 1;
		m79.spent = 0;
		check(guide::next(thumper, m79) == step::break_load, "an open barrel is loaded");
		m79.live = 1;
		check(guide::next(thumper, m79) == step::break_close, "a loaded barrel is closed");

		const weapons::cylinder::rules six{.capacity = 6};
		weapons::cylinder::state magnum{.weapon = 1, .instance_generation = 1, .revision = 1, .spent = 6, .reserve = 12};
		check(guide::next(six, magnum) == step::break_open, "a fired revolver is opened");
		magnum.phase = weapons::cylinder::action::open;
		check(guide::next(six, magnum) == step::cylinder_empty, "the cases fall out first");
		magnum.spent = 0;
		check(guide::next(six, magnum) == step::cylinder_load, "an empty cylinder is loaded");
		magnum.live = 6;
		check(guide::next(six, magnum) == step::cylinder_close, "a loaded cylinder is closed");

		using weapons::underbarrel::kind;
		weapons::underbarrel::state tube;
		tube.id = {{1, 1}, 2, kind::m203};
		tube.reserve = 5;
		check(guide::next(tube) == step::launcher_open, "a fired launcher is opened");
		tube.open = true;
		check(guide::next(tube) == step::launcher_load, "an open launcher is loaded");
		tube.loaded = 1;
		tube.chamber = true;
		check(guide::next(tube) == step::launcher_close, "a loaded launcher is closed");
		tube.open = false;
		check(guide::next(tube) == step::module_fire, "a ready launcher is explained");
		tube.id.type = kind::shotgun;
		check(guide::next(tube) == step::module_shot, "the shotgun under a Kalashnikov is explained too");
		tube.chamber = false;
		check(guide::next(tube) == step::module_pump, "its next shell needs the pump");
		tube.loaded = 0;
		check(guide::next(tube) == step::module_shell, "an empty one needs a shell");
		tube.loaded = 1;
		tube.chamber = true;
		tube.id.type = kind::gp25;
		check(guide::next(tube) == step::gp25_fire, "the other launcher is fired another way");

		guide::policy teacher;
		now = 1000;
		guide::sample need{.weapon = 1};
		const auto wait_for = [&](std::uint64_t time)
		{
			auto out = step::none;
			for (const auto end = now + time; now < end;)
			{
				need.now_ms = now += 100;
				out = teacher.update(need);
			}
			return out;
		};
		wait_for(500);
		need.primary = step::cover_open;
		check(wait_for(1000) == step::none, "a player who knows the weapon is not interrupted");
		check(wait_for(500) == step::cover_open, "a player who waits gets the first step");
		need.primary = step::box_remove;
		check(wait_for(200) == step::box_remove, "the next step follows at once");
		check(wait_for(32000) == step::none, "a step does not stay forever");
		need.primary = step::none;
		check(wait_for(500) == step::none, "the guide leaves with the need");
		for (int i = 0; i < 3; ++i)
		{
			need.primary = step::pump;
			wait_for(500);
			need.primary = step::none;
			wait_for(500);
		}
		need.primary = step::pump;
		check(wait_for(5000) == step::none, "a learned step is not explained again");
		check(wait_for(6000) == step::pump, "a player who is stuck gets it again");
		need.paused = true;
		check(wait_for(500) == step::none, "another instruction has priority");
		need = {.module = step::module_fire, .weapon = 1, .module_loaded = 1};
		check(wait_for(3000) == step::none && wait_for(2000) == step::module_fire, "a second weapon is introduced");
		need.module_loaded = 0;
		need.module = step::launcher_open;
		check(wait_for(2000) == step::launcher_open, "the fired launcher is explained next");
		need.module_loaded = 1;
		need.module = step::module_fire;
		check(wait_for(20000) == step::none, "a player who fired it is left alone");

		for (int i = 1; i < int(step::count); ++i)
		{
			const auto entry = guide::describe(step(i));
			check(entry.text != game_text::key{}, "every step has a text");
			for (int language = 0; language < int(game_text::locale::count); ++language)
			{
				const auto selected = game_text::locale(language);
				if (selected == game_text::locale::czech || selected == game_text::locale::turkish) continue;
				for (const int side : {0, 1})
				{
					const auto message = vr::hud_prompts::compose(entry.text, selected, {side, false, {}});
					check(message && !message->parts.empty() && lines(message->parts).size() <= 2, "every language explains every step");
				}
			}
		}
		const auto spoken = [](int side, bool knuckles)
		{ return vr::hud_prompts::text(*vr::hud_prompts::compose(game_text::key::guide_break_open, game_text::locale::english, {side, false, {}}, knuckles)); };
		check(spoken(1, false) == "Press B to open the weapon" && spoken(0, false) == "Press Y to open the weapon" &&
			spoken(0, true) == "Press B to open the weapon", "the button matches the hand on the weapon");
	}

	tutorial_tests(check);
	{
		const auto measure = [](const std::string& text)
		{
			float out{};
			for (const unsigned char c : text) out += (c & 0xc0) != 0x80;
			return out;
		};
		const auto joined = [](const game_text::runs& row)
		{
			std::string out;
			for (const auto& run : row) out += run.value;
			return out;
		};
		const auto words = wrapped({{"Hold the ", false}, {"grip button", true}, {", then let go", false}}, 14, measure);
		check(words.size() == 3 && joined(words[0]) == "Hold the grip" && joined(words[1]) == "button, then" && joined(words[2]) == "let go",
			"long instructions break between words");
		check(words[0].size() == 2 && words[0][1].emphasized && words[1][0].emphasized && !words[1][1].emphasized, "a break keeps the highlight");
		const auto dense = wrapped({{"\xe6\x8c\x89\xe6\x8c\x89\xe6\x8c\x89\xef\xbc\x8c\xe6\x8c\x89", false}}, 3, measure);
		check(dense.size() == 2 && joined(dense[1]) == "\xe6\x8c\x89\xef\xbc\x8c\xe6\x8c\x89", "punctuation stays with its character");
		check(wrapped({{"short", false}}, 14, measure).size() == 1, "a short line stays whole");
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
