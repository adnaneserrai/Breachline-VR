#include <std_include.hpp>
#include "help_hints.hpp"
#include "campaign/cliffhanger/physical.hpp"
#include "campaign/cliffhanger/runtime.hpp"
#include "gesture_demo_presenter.hpp"
#include "physical_reload_runtime.hpp"
#include "weapon_hud_source.hpp"
#include "../engine_stereo_bridge.hpp"
#include "../hud_prompts.hpp"
#include "../native_waypoints.hpp"
#include "../presentation_options.hpp"
#include "../settings.hpp"
#include "component/scheduler.hpp"
#include "game/dvars.hpp"
#include "game/game.hpp"
#include "loader/component_loader.hpp"

namespace vr::gameplay::help_hints
{
	namespace
	{
		game::dvar_t* enabled{};
		policy state; // Used only by the LUI pipeline.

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

		void draw()
		{
			if (!enabled || !enabled->current.enabled || !presentation_options::show_hud() ||
				!game::CL_IsCgameInitialized() || !engine_stereo_bridge::is_active() || *game::keyCatchers) return;
			const auto now = observe();
			const auto held = magazine_of(now.weapon);
			gesture_demo::magazine_button(held == magazine::dropped);
			const auto current = state.update(now);
			if (current == hint::none) return;
			const auto id = current == hint::climb ? game_text::key::help_climb :
				current == hint::leap ? game_text::key::trainer_sprint :
				held == magazine::dropped ? game_text::key::help_reload_button : game_text::key::help_reload;
			auto message = hud_prompts::compose(id, game_text::current());
			if (current == hint::leap)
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
			const auto rows = lines(message->parts);
			// Fit the longest translation in the comfortable middle of the view.
			float widest = 1;
			for (const auto& row : rows)
			{
				std::string text;
				for (const auto& run : row) text += run.value;
				widest = std::max(widest, float(game::R_TextWidth(text.c_str(), int(text.size()), font)));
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
	}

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
REGISTER_COMPONENT(vr::gameplay::help_hints::component)
