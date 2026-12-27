#include <std_include.hpp>
#include "help_hints.hpp"
#include "campaign/cliffhanger/physical.hpp"
#include "campaign/cliffhanger/runtime.hpp"
#include "campaign/ending/runtime.hpp"
#include "break_action_runtime.hpp"
#include "cylinder_runtime.hpp"
#include "gesture_demo_presenter.hpp"
#include "launcher_runtime.hpp"
#include "mounted_turret.hpp"
#include "physical_reload_runtime.hpp"
#include "tube_runtime.hpp"
#include "tutorial_catalog.hpp"
#include "tutorial_menu.hpp"
#include "underbarrel_runtime.hpp"
#include "weapon_guide.hpp"
#include "weapon_hud_source.hpp"
#include "../engine_stereo_bridge.hpp"
#include "../hud_controller.hpp"
#include "../hud_prompts.hpp"
#include "../native_waypoints.hpp"
#include "../presentation_options.hpp"
#include "../settings.hpp"
#include "component/console.hpp"
#include "component/scheduler.hpp"
#include "game/dvars.hpp"
#include "game/game.hpp"
#include "loader/component_loader.hpp"

namespace vr::gameplay::help_hints
{
	namespace
	{
		game::dvar_t* enabled{};
		// Used only by the LUI pipeline.
		policy state;
		weapon_guide::policy guide;
		scene_policy scenes;
		tutorials::replay chosen;

		sample observe()
		{
			sample out;
			out.now_ms = GetTickCount64();
			const auto climb = cliffhanger_physical::latest();
			using phase = cliffhanger_physical::phase;
			out.climbing = climb.stage == phase::authored_entry || climb.stage == phase::climbing;
			if (climb.stage == phase::climbing) out.latched = climb.latched;
			out.gap = equipment::special::cliffhanger::latest().gap;
			const auto* map = game::Dvar_FindVar("mapname");
			out.lesson = map && map->current.string && std::string_view(map->current.string) == "trainer";
			for (const auto& source : weapon_hud::source_owners())
				if (source.owner.weapon && source.definition && source.channel == weapon_hud::feed::primary &&
					!source.disposable && !source.quick_loading)
				{
					const bool empty = needs_reload(source.loaded, source.capacity, source.reserve, out.lesson);
					if (!empty && (out.empty || source.loaded <= 0)) continue;
					out.empty = empty;
					out.weapon = source.owner.weapon;
				}
			return out;
		}

		scene observe_scene(std::uint64_t now_ms)
		{
			if (mounted::active()) return scenes.update(scene::turret, mounted::handles_held(), now_ms);
			const auto finale = ending::latest();
			if (finale.active && finale.phase == ending::stage::crawl)
				return scenes.update(scene::crawl, finale.crawl_held != 0, now_ms);
			if (finale.active && finale.phase == ending::stage::throw_ready)
				return scenes.update(scene::draw_back, false, now_ms);
			for (const auto& source : weapon_hud::source_owners())
			{
				if (!source.owner.weapon || source.channel != weapon_hud::feed::primary) continue;
				const auto id = source.owner.id();
				const auto view = weapons::launcher::current(id);
				if (view.active && !view.fault && view.definition && view.owner.id() == id && view.definition->guided && view.loaded > 0)
					return scenes.update(scene::lock_on, false, now_ms);
			}
			return scenes.update(scene::none, false, now_ms);
		}
		game_text::key text_of(scene value)
		{
			switch (value)
			{
			case scene::turret: return game_text::key::help_turret;
			case scene::crawl: return game_text::key::help_crawl;
			case scene::draw_back: return game_text::key::help_throw;
			case scene::lock_on: return game_text::key::help_lock;
			default: return {};
			}
		}

		enum class magazine { none, pulled, dropped }; // `dropped`: a button lets it fall.
		magazine magazine_of(std::uint64_t weapon)
		{
			for (const auto& source : weapon_hud::source_owners())
				if (source.owner.weapon && source.owner.weapon == weapon && source.channel == weapon_hud::feed::primary)
				{
					const auto reload = weapons::physical_reload::current(source.owner.id());
					if (reload.active && !reload.fault && reload.definition && !reload.definition->ammunition.belt_fed)
						return reload.definition->ammunition.release == weapons::mechanics::magazine_release::button ?
							magazine::dropped : magazine::pulled;
				}
			return magazine::none;
		}

		struct held_weapon
		{
			weapon_guide::sample need{};
			int hand{1}; // The hand on the grip decides between B and Y.
		};
		held_weapon examine(std::uint64_t now_ms, bool paused)
		{
			using weapon_guide::step;
			held_weapon out;
			out.need.now_ms = now_ms;
			out.need.paused = paused;
			for (const auto& source : weapon_hud::source_owners())
			{
				const auto id = source.owner.id();
				if (!source.owner.weapon || source.disposable || source.quick_loading) continue;
				step primary{}, module{};
				int loaded{};
				const auto usable = [&](const auto& view)
				{ return view.active && !view.fault && view.definition && view.owner.id() == id; };
				if (source.channel == weapon_hud::feed::primary)
				{
					if (const auto magazine = weapons::physical_reload::current(id); usable(magazine))
						primary = weapon_guide::next(magazine.definition->ammunition, magazine.ammo);
					else if (const auto tube = weapons::tube::current(id); usable(tube))
						primary = weapon_guide::next(tube.definition->ammunition, tube.ammo);
					else if (const auto hinge = weapons::break_action::current(id); usable(hinge))
						primary = weapon_guide::next(hinge.definition->ammunition, hinge.ammo);
					else if (const auto cylinder = weapons::cylinder::current(id); usable(cylinder))
						primary = weapon_guide::next(cylinder.definition->ammunition, cylinder.ammo);
					else if (const auto launcher = weapons::launcher::current(id); usable(launcher))
						primary = launcher.definition->manual_loading() && launcher.loaded <= 0 && source.reserve > 0 ?
							step::rocket : step::none;
				}
				else if (const auto view = weapons::underbarrel::current(id); view.active && !view.fault && view.owner.id() == id)
				{
					module = weapon_guide::next(view.ammo);
					loaded = view.ammo.loaded;
				}
				// Two weapons may be held; the first one in need is explained. The
				// second weapon under a barrel never comes before its own rifle.
				const auto weapon = id.generation << 16 | id.weapon;
				const bool same = out.need.weapon == weapon;
				if (out.need.weapon && !same && (out.need.primary != step::none ||
					(primary == step::none && (module == step::none || out.need.module != step::none)))) continue;
				if (!same)
				{
					const auto now = out.need.now_ms;
					out.need = {.now_ms = now, .weapon = weapon, .paused = paused};
					out.hand = int(source.owner.holding_hand());
				}
				if (source.channel == weapon_hud::feed::primary) out.need.primary = primary;
				else
				{
					out.need.module = module;
					out.need.module_loaded = loaded;
				}
			}
			return out;
		}

		void draw_line(const game_text::runs& line, game::Font_s* font, float center, float y, float scale)
		{
			// Native text width drops outer blanks, so restore them explicitly.
			const auto gap = float(game::R_TextWidth("x x", 3, font) - game::R_TextWidth("xx", 2, font));
			struct piece { std::string ink; float leading{}, advance{}; };
			std::vector<piece> pieces;
			float width{};
			for (const auto& run : line)
			{
				const auto first = run.value.find_first_not_of(' '), last = run.value.find_last_not_of(' ');
				piece part;
				if (first == std::string::npos) part.advance = float(run.value.size()) * gap;
				else
				{
					part.ink = run.value.substr(first, last - first + 1);
					part.leading = float(first) * gap;
					part.advance = float(game::R_TextWidth(part.ink.c_str(), int(part.ink.size()), font)) +
						float(first + run.value.size() - last - 1) * gap;
				}
				width += part.advance;
				pieces.push_back(std::move(part));
			}
			float white[]{1, 1, 1, 1}, yellow[]{1, .85f, 0, 1};
			auto pen = center - width * scale * .5f;
			for (std::size_t i = 0; i < pieces.size(); ++i)
			{
				const auto& part = pieces[i];
				if (!part.ink.empty())
					game::R_AddCmdDrawText(part.ink.c_str(), int(part.ink.size()), font, pen + part.leading * scale,
						y, scale, scale, 0, line[i].emphasized ? yellow : white, 4);
				pen += part.advance * scale;
			}
		}

		float width_of(const std::string& text, game::Font_s* font)
		{ return float(game::R_TextWidth(text.c_str(), int(text.size()), font)); }
		// Fits the rows in the comfortable middle of the view.
		void draw_rows(const std::vector<game_text::runs>& rows, game::Font_s* font, float width, float height)
		{
			float widest = 1;
			for (const auto& row : rows)
			{
				std::string text;
				for (const auto& run : row) text += run.value;
				widest = std::max(widest, width_of(text, font));
			}
			const float scale = std::min(height / 1080.f, width * .55f / widest);
			native_waypoints::draw_narrative_text([&]
			{
				float y = height * .66f;
				for (const auto& row : rows)
				{
					draw_line(row, font, width * .5f, y, scale);
					y += 36.f * scale;
				}
			});
		}

		// A tutorial chosen in the pause menu.
		void draw_tutorial(const tutorials::replay::view& view)
		{
			const auto& step = view.current();
			gesture_demo::replay_shown(step.demo);
			const auto* placement = game::ScrPlace_GetViewPlacement();
			auto* font = game::R_RegisterFont("fonts/defaultBold.otf", 27);
			if (!placement || !font) return;
			const float width = placement->realViewportSize[0], height = placement->realViewportSize[1];
			if (!(width > 16) || !(height > 16)) return;

			const auto language = game_text::current();
			const auto* side = game::Dvar_FindVar(settings::handedness.name);
			const hud_prompts::arguments hand{side && side->current.integer == 1 ? 0 : 1, true, {}};
			const bool knuckles = hud_controller::knuckles(controller_input::latest().source.backend);
			std::string title(game_text::text(view.source->title, language));
			if (view.count > 1) title += "  " + std::to_string(view.index + 1) + "/" + std::to_string(view.count);
			std::vector<game_text::runs> rows{{{std::move(title), true}}};
			for (const auto id : {step.text, step.more})
			{
				if (id == game_text::key{}) continue;
				auto message = hud_prompts::compose(id, language, hand, knuckles);
				if (!message) message = hud_prompts::compose(id, game_text::locale::english, hand, knuckles);
				if (!message) continue;
				// At least the size of the other instructions of this view.
				for (const auto& line : lines(message->parts))
					for (auto& row : wrapped(line, width * .55f * 1080.f / height, [&](const std::string& text) { return width_of(text, font); }))
						rows.push_back(std::move(row));
			}
			draw_rows(rows, font, width, height);
		}

		void draw()
		{
			const bool ready = game::CL_IsCgameInitialized() && engine_stereo_bridge::is_active();
			if (const auto view = chosen.update(GetTickCount64(), ready, *game::keyCatchers != 0))
			{
				draw_tutorial(view);
				return;
			}
			if (!enabled || !enabled->current.enabled || !presentation_options::show_hud() || !ready || *game::keyCatchers) return;
			const auto now = observe();
			const auto held = magazine_of(now.weapon);
			gesture_demo::magazine_button(held == magazine::dropped);
			auto current = state.update(now);
			// This text is about a magazine. The guide explains every other weapon.
			if (current == hint::reload && held == magazine::none) current = hint::none;
			const auto place = observe_scene(now.now_ms);
			if (place != scene::none) current = hint::none;
			const auto weapon = examine(now.now_ms, current != hint::none || place != scene::none);
			const auto advice = weapon_guide::describe(guide.update(weapon.need));
			if (current == hint::none && place == scene::none && advice.text == game_text::key{}) return;
			const auto id = place != scene::none ? text_of(place) : current == hint::none ? advice.text : current == hint::climb ? game_text::key::help_climb :
				current == hint::leap ? game_text::key::trainer_sprint :
				held == magazine::dropped ? game_text::key::help_reload_button : game_text::key::help_reload;
			auto message = hud_prompts::compose(id, game_text::current(), {weapon.hand, false, {}},
				hud_controller::knuckles(controller_input::latest().source.backend));
			if (place != scene::none) gesture_demo::instruction_shown(id, false);
			else if (current == hint::none)
			{
				gesture_demo::guide_shown(advice.demo);
				// The mission shows its own text for the grenade launcher.
				if (gesture_demo::launcher_explained() && weapon.need.primary == weapon_guide::step::none) return;
			}
			else if (current == hint::leap)
			{
				const auto jump = hud_prompts::compose(game_text::key::trainer_jump, game_text::current());
				if (message && jump) message->parts = stacked(std::move(message->parts), jump->parts);
				gesture_demo::leap_shown();
			}
			// The hands change a magazine, so a shell or a belt keeps the text only.
			else if (current == hint::climb) gesture_demo::instruction_shown(id, false);
			else if (held != magazine::none) gesture_demo::reload_shown(now.lesson);
			const auto* placement = game::ScrPlace_GetViewPlacement();
			auto* font = game::R_RegisterFont("fonts/defaultBold.otf", 27);
			if (!message || !placement || !font) return;
			const float width = placement->realViewportSize[0], height = placement->realViewportSize[1];
			if (!(width > 16) || !(height > 16)) return;
			draw_rows(lines(message->parts), font, width, height);
		}
	}

	void replay_tutorial(const tutorials::lesson* value) noexcept { chosen.choose(value); }

	class component final : public component_interface
	{
		void post_unpack() override
		{
			enabled = dvars::register_bool(settings::help_hints.name, settings::help_hints.default_value,
				game::DVAR_FLAG_SAVED, "Explain VR gestures during the campaign");
			// LUI runs while the frontend command list is still open.
			scheduler::loop(draw, scheduler::pipeline::lui);
		}
	};
}
namespace vr::gameplay::tutorials::menu
{
	namespace
	{
		std::string caption(game_text::key id) { return std::string(game_text::text(id, game_text::current())); }
	}
	bool available() noexcept
	{
		const auto* vr = game::Dvar_FindVar("vr_enable");
		return vr && vr->current.enabled;
	}
	std::string title() { return caption(game_text::key::tutorials_title); }
	std::vector<std::string> categories()
	{
		std::vector<std::string> out;
		for (const auto& entry : tutorials::categories) out.push_back(caption(entry.title));
		return out;
	}
	std::vector<std::string> lessons(std::size_t category)
	{
		std::vector<std::string> out;
		if (category < tutorials::categories.size())
			for (const auto& entry : tutorials::categories[category].lessons) out.push_back(caption(entry.title));
		return out;
	}
	bool play(std::size_t category, std::size_t lesson) noexcept
	{
		const auto* value = find(category, lesson);
		if (value)
		{
			console::info("VR tutorials: lesson %d of category %d chosen%s\n", int(lesson) + 1, int(category) + 1,
				engine_stereo_bridge::is_active() ? "" : ", waiting for the VR picture");
			help_hints::replay_tutorial(value);
		}
		return value != nullptr;
	}
}
REGISTER_COMPONENT(vr::gameplay::help_hints::component)
