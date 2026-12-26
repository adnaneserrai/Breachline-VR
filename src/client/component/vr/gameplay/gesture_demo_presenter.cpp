#include <std_include.hpp>
#include "gesture_demo_presenter.hpp"
#include "gesture_director.hpp"
#include "../capsule_renderer.hpp"
#include "../engine_stereo_bridge.hpp"
#include "../eye_composition.hpp"
#include "../head_pose_bridge.hpp"
#include "../settings.hpp"
#include "component/scheduler.hpp"
#include "game/game.hpp"
#include "loader/component_loader.hpp"

namespace vr::gameplay::gesture_demo
{
	namespace
	{
		std::mutex mutex;
		director stage_director;
		std::atomic_bool alive{true}, allowed{}, training{}, left_handed{};

		// Dvars and the console state belong to the frontend; the eye callback
		// runs on the render thread and only reads these copies.
		void refresh()
		{
			const auto* enabled = game::Dvar_FindVar(settings::help_hints.name);
			const auto* hand = game::Dvar_FindVar(settings::handedness.name);
			const auto* map = game::Dvar_FindVar("mapname");
			left_handed = hand && hand->current.integer == 1;
			training = map && map->current.string && std::string_view(map->current.string) == "trainer";
			allowed = enabled && enabled->current.enabled && game::CL_IsCgameInitialized() && !*game::keyCatchers;
		}
		void request(gesture value, bool from_mission) noexcept
		{
			if (!alive || !allowed || value == gesture::none || !engine_stereo_bridge::is_active()) return;
			const std::lock_guard lock(mutex);
			stage_director.request(value, from_mission && !training, GetTickCount64());
		}

		struct eye_pair
		{
			std::uint64_t id{}, device{};
			std::array<std::array<capsules::instance, capsules::capacity>, 2> back{}, front{};
			std::array<capsules::matrix, 2> view_projection{};
			std::size_t back_count{}, front_count{};
			float opacity{};
			bool ready{}, left_drawn{};
		};
		thread_local std::unique_ptr<eye_pair> storage;
		thread_local capsules::renderer renderer;
		thread_local follower facing;
		thread_local gesture previous{};
		thread_local std::uint64_t previous_at{};

		spatial_panel::vec4 color_of(paint value) noexcept
		{
			switch (value)
			{
			case paint::body: return {.10f, .20f, .32f, .30f};
			case paint::hand: return {.10f, .42f, .85f, .82f};
			case paint::object: return {.30f, .33f, .38f, .82f};
			case paint::active: break;
			}
			return {1.f, .56f, .03f, .95f};
		}
		bool prepare(eye_pair& pair, const eye_composition::event& event)
		{
			const auto now = GetTickCount64();
			playback current;
			{
				const std::lock_guard lock(mutex);
				current = stage_director.update(now);
			}
			if (!allowed || current.value == gesture::none || current.opacity <= 0)
			{
				previous = gesture::none;
				return false;
			}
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
			const auto& forward = frame.head_yaw_axis[0];
			const float yaw = facing.update(std::atan2(forward[1], forward[0]), float(now - previous_at) * .001f,
				current.value != previous);
			previous = current.value;
			previous_at = now;
			// The eyes of this image place the figure, so it cannot lag behind them.
			const auto& eyes = event.model_origins.eyes;
			const anchor player{spatial_math::scale(spatial_math::add(eyes[0], eyes[1]), .5f), yaw_left(yaw / degree),
				frame.units_per_meter};
			const auto shown = staged(current.value, current.seconds, left_handed);
			pair.back_count = pair.front_count = 0;
			for (const auto& shape : shown.shapes())
			{
				const auto start = spatial_math::transform_point(player, shape.a);
				const auto end = spatial_math::transform_point(player, shape.b);
				const bool body = shape.color == paint::body;
				const auto slot = body ? pair.back_count++ : pair.front_count++;
				for (unsigned eye = 0; eye < 2; ++eye)
				{
					const auto a = spatial_math::sub(start, eyes[eye]), b = spatial_math::sub(end, eyes[eye]);
					(body ? pair.back : pair.front)[eye][slot] = {
						{a[0], a[1], a[2], shape.start_radius * player.scale},
						{b[0], b[1], b[2], shape.end_radius * player.scale}, color_of(shape.color)};
				}
			}
			pair.opacity = current.opacity;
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
			const bool drawn = renderer.render(context, output, {pair.back[event.eye].data(), pair.back_count},
				{pair.front[event.eye].data(), pair.front_count}, pair.view_projection[event.eye], event.width,
				event.height, pair.opacity);
			if (!event.eye) pair.left_drawn = drawn;
		}
	}
	void instruction_shown(game_text::key message, bool from_mission) noexcept
	{
		request(demonstration(message), from_mission);
	}
	void leap_shown() noexcept { request(gesture::leap, false); }

	class component final : public component_interface
	{
		eye_composition::consumer_registration registration;
		void post_unpack() override
		{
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
