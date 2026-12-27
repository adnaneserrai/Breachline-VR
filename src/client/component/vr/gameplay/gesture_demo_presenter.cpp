#include <std_include.hpp>
#include "gesture_demo_presenter.hpp"
#include "gesture_director.hpp"
#include "../engine_stereo_bridge.hpp"
#include "../eye_composition.hpp"
#include "../gesture_renderer.hpp"
#include "../head_pose_bridge.hpp"
#include "../settings.hpp"
#include "component/console.hpp"
#include "component/scheduler.hpp"
#include "game/game.hpp"
#include "loader/component_loader.hpp"
#include "resource.hpp"
#include <utils/nt.hpp>

namespace vr::gameplay::gesture_demo
{
	namespace
	{
		std::mutex mutex;
		director stage_director;
		std::atomic_bool alive{true}, allowed{}, help_on{}, training{}, left_handed{}, draw_failed{}, button_drops{};
		// One bit for each gesture, for the log only.
		std::atomic_uint64_t asked{}, drawn_once{};
		static_assert(gesture_count <= 64);
		std::atomic_uint64_t launcher_text_at{}, replay_at{};
		constexpr std::uint64_t replay_keep_ms = 1000;

		// Dvars and the console state belong to the frontend; the eye callback
		// runs on the render thread and only reads these copies.
		void refresh()
		{
			static bool reported = false;
			static std::uint64_t asked_logged = 0, drawn_logged = 0;
			const auto log_new = [](const char* what, std::uint64_t now, std::uint64_t& logged)
			{
				for (std::size_t i = 0; i < gesture_count; ++i)
					if ((now & ~logged) >> i & 1) console::info("Gesture help: gesture %d %s\n", int(i), what);
				logged |= now;
			};
			log_new("asked", asked, asked_logged);
			log_new("drawn", drawn_once, drawn_logged);
			if (draw_failed && !reported)
			{
				reported = true;
				console::error("Gesture help: a demonstration could not be drawn\n");
			}
			const auto* enabled = game::Dvar_FindVar(settings::help_hints.name);
			const auto* hand = game::Dvar_FindVar(settings::handedness.name);
			const auto* map = game::Dvar_FindVar("mapname");
			left_handed = hand && hand->current.integer == 1;
			training = map && map->current.string && std::string_view(map->current.string) == "trainer";
			help_on = enabled && enabled->current.enabled;
			const auto replayed = replay_at.load();
			const bool replaying = replayed && GetTickCount64() - replayed < replay_keep_ms;
			allowed = (help_on || replaying) && game::CL_IsCgameInitialized() && !*game::keyCatchers;
		}
		void request(gesture value, bool from_mission, bool first = false) noexcept
		{
			if (!help_on) return;
			if (value == gesture::reload && button_drops) value = gesture::reload_button;
			if (value != gesture::none) asked |= std::uint64_t{1} << unsigned(value);
			if (!alive || !allowed || value == gesture::none || !engine_stereo_bridge::is_active()) return;
			const std::lock_guard lock(mutex);
			stage_director.request(value, from_mission && !training, GetTickCount64(), first);
		}

		struct eye_pair
		{
			std::uint64_t id{}, device{};
			figure shown{};
			std::array<anchor, 2> placement{};
			std::array<gesture_renderer::matrix, 2> view_projection{};
			float opacity{};
			bool ready{}, left_drawn{};
		};
		models library; // Written once before the first frame.
		thread_local std::unique_ptr<eye_pair> storage;
		thread_local gesture_renderer::renderer renderer;
		thread_local placement place;
		thread_local gesture previous{}; // Also kept for a while after it has faded out.
		thread_local std::uint64_t previous_at{};

		bool prepare(eye_pair& pair, const eye_composition::event& event)
		{
			const auto now = GetTickCount64();
			playback current;
			{
				const std::lock_guard lock(mutex);
				current = stage_director.update(now);
			}
			if (!allowed || current.value == gesture::none || current.opacity <= 0)
				return false;
			head_pose_bridge::spatial_frame frame;
			if (!event.model_origins.valid || !head_pose_bridge::get_spatial_frame(frame) || !(frame.units_per_meter > 0))
				return false;
			for (unsigned eye = 0; eye < 2; ++eye)
			{
				const auto& view = event.views.eyes[eye];
				if (view.pair_id != event.pair_id || view.output_eye != eye) return false;
				std::memcpy(pair.view_projection[eye].data(),
					view.bytes.data() + engine_stereo_view::h2_current_view_projection_offset,
					sizeof(pair.view_projection[eye]));
			}
			const auto& eyes = event.model_origins.eyes;
			const auto& forward = frame.head_yaw_axis[0];
			const auto middle = spatial_math::scale(spatial_math::add(eyes[0], eyes[1]), .5f / frame.units_per_meter);
			const auto where = place.update(middle, std::atan2(forward[1], forward[0]), float(now - previous_at) * .001f,
				focus(current.value, left_handed),
				current.value == gesture::climb ? placement::climbing_reach : placement::reach,
				!same_place(previous, current.value, now - previous_at));
			previous = current.value;
			previous_at = now;
			pair.shown = staged(library, current.value, current.seconds, left_handed);
			for (unsigned eye = 0; eye < 2; ++eye)
				pair.placement[eye] = {spatial_math::sub(spatial_math::scale(where.origin, frame.units_per_meter), eyes[eye]),
					yaw_left(where.yaw / degree), frame.units_per_meter};
			pair.opacity = current.opacity * where.opacity;
			return true;
		}
		void present(const eye_composition::event& event, ID3D11DeviceContext* context, ID3D11ShaderResourceView*,
			ID3D11RenderTargetView* output) noexcept
		{
			if (event.eye > 1 || !alive) return;
			if (!storage)
			{
				if (event.eye || !allowed) return;
				storage = std::make_unique<eye_pair>();
			}
			auto& pair = *storage;
			if (!event.eye)
			{
				pair.id = event.pair_id;
				pair.device = event.device_generation;
				pair.left_drawn = false;
				pair.ready = prepare(pair, event);
			}
			if (!pair.ready || pair.id != event.pair_id || pair.device != event.device_generation ||
				(event.eye && !pair.left_drawn)) return;
			const bool drawn = renderer.render(context, output, library, pair.shown, pair.placement[event.eye],
				pair.view_projection[event.eye], event.width, event.height, pair.opacity);
			if (!drawn) draw_failed = true;
			else if (pair.opacity > 0) drawn_once |= std::uint64_t{1} << unsigned(previous);
			if (!event.eye) pair.left_drawn = drawn;
		}
	}
	void instruction_shown(game_text::key message, bool from_mission) noexcept
	{
		if (message == game_text::key::m203_reload) launcher_text_at = GetTickCount64();
		request(demonstration(message), from_mission);
	}
	void leap_shown() noexcept { request(gesture::leap, false); }
	void reload_shown(bool first) noexcept { request(gesture::reload, false, first); }
	void guide_shown(gesture value) noexcept { request(value, false); }
	void replay_shown(gesture value) noexcept
	{
		replay_at = GetTickCount64();
		if (value != gesture::none) asked |= std::uint64_t{1} << unsigned(value);
		if (!alive || !allowed || !engine_stereo_bridge::is_active()) return;
		const std::lock_guard lock(mutex);
		stage_director.request(value, false, replay_at, true);
	}
	bool launcher_explained() noexcept { return GetTickCount64() - launcher_text_at < director::keep_ms; }
	void magazine_button(bool drops) noexcept { button_drops = drops; }

	class component final : public component_interface
	{
		eye_composition::consumer_registration registration;
		bool loaded{};
		void post_start() override
		{
			// The loader replaces the headers of this module with those of the game, so
			// its resources can only be found before that.
			const auto file = utils::nt::load_resource(GESTURE_MODELS);
			loaded = models::load(std::as_bytes(std::span(file)), library);
		}
		void post_unpack() override
		{
			if (!loaded)
			{
				console::error("Gesture help: the models could not be loaded (resource %d)\n", GESTURE_MODELS);
				return;
			}
			registration = eye_composition::register_consumer(present, eye_composition::layer::gesture_demo);
			scheduler::loop(refresh, scheduler::pipeline::lui);
		}
		void pre_destroy() override
		{
			alive = false;
			registration.reset();
		}
	};
}
REGISTER_COMPONENT(vr::gameplay::gesture_demo::component)
