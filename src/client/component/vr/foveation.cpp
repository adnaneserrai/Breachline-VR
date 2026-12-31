#include <std_include.hpp>

#include "foveation.hpp"
#include "foveation_map.hpp"
#include "engine_scene_resolution.hpp"
#include "engine_stereo_eye_resources.hpp"
#include "engine_stereo_owner_pass.hpp"
#include "native_render_contract.hpp"
#include "nvidia_shading_rate.hpp"
#include "settings.hpp"
#include "component/command.hpp"
#include "component/console.hpp"
#include "component/dxvk_runtime.hpp"
#include "game/dvars.hpp"
#include "game/game.hpp"
#include "loader/component_loader.hpp"

#include <wrl/client.h>

#include <atomic>
#include <mutex>

namespace vr::foveation
{
	namespace
	{
		namespace nv = nvidia_shading_rate;
		using Microsoft::WRL::ComPtr;

		game::dvar_t* level_dvar{};
		std::atomic_bool alive{false};
		std::atomic_bool broken{false};
		std::atomic<ID3D11DeviceContext*> applied{};
		std::atomic_uint64_t passes{0};
		std::atomic<float> remaining{1.f};
		std::atomic<const char*> reason{"off"};

		// The calls run driver code. A fault turns the feature off instead of
		// closing the game.
		constexpr int fault = -0xFFFF;

		int guarded_initialize(const nv::entry_points& api) noexcept
		{
			__try { return api.initialize(); }
			__except (EXCEPTION_EXECUTE_HANDLER) { return fault; }
		}

		int guarded_capabilities(const nv::entry_points& api, IUnknown* device, nv::capabilities* out) noexcept
		{
			__try { return api.get_capabilities(device, nv::version_of<nv::capabilities>(2), out); }
			__except (EXCEPTION_EXECUTE_HANDLER) { return fault; }
		}

		int guarded_create(const nv::entry_points& api, ID3D11Device* device, ID3D11Resource* resource,
			nv::view_description* description, IUnknown** out) noexcept
		{
			__try { return api.create_view(device, resource, description, out); }
			__except (EXCEPTION_EXECUTE_HANDLER) { return fault; }
		}

		int guarded_set_rates(const nv::entry_points& api, IUnknown* context,
			nv::viewports_rates* rates) noexcept
		{
			__try { return api.set_rates(context, rates); }
			__except (EXCEPTION_EXECUTE_HANDLER) { return fault; }
		}

		int guarded_set_view(const nv::entry_points& api, IUnknown* context, IUnknown* view) noexcept
		{
			__try { return api.set_view(context, view); }
			__except (EXCEPTION_EXECUTE_HANDLER) { return fault; }
		}

		struct eye_map
		{
			ComPtr<ID3D11Texture2D> texture;
			ComPtr<IUnknown> view;
			std::uint32_t width{}, height{};
			engine_stereo_bridge::eye_projection projection{};
			level value{level::off};
		};

		class driver
		{
		public:
			void reset() noexcept
			{
				maps_ = {};
				device_.Reset();
				applied_eye_ = 2;
				applied.store(nullptr, std::memory_order_release);
			}

			void clear(ID3D11DeviceContext* context) noexcept
			{
				if (applied.load(std::memory_order_acquire) != context) return;
				nv::viewports_rates rates{nv::version_of<nv::viewports_rates>(1), 0, nullptr};
				const auto rates_result = guarded_set_rates(api_, context, &rates);
				const auto view_result = guarded_set_view(api_, context, nullptr);
				applied.store(nullptr, std::memory_order_release);
				applied_eye_ = 2;
				const auto result = rates_result ? rates_result : view_result;
				if (result) stop("the driver refused to restore full detail", result);
			}

			void apply(ID3D11DeviceContext* context, const std::uint32_t eye, const level value)
			{
				const auto extent = engine_scene_resolution::requested_extent();
				if (!extent.width || !extent.height) return clear(context);
				if (!ensure_device(context)) return;

				auto& map = maps_[eye];
				engine_stereo_bridge::eye_projection projection;
				if (!engine_stereo_owner_pass::current_eye_projection(context, eye, projection))
				{
					reason.store("waiting for the current eye projection", std::memory_order_relaxed);
					return clear(context);
				}
				const bool current = map.view && map.width == extent.width && map.height == extent.height &&
					map.value == value && map.projection.tan_left == projection.tan_left &&
					map.projection.tan_right == projection.tan_right &&
					map.projection.tan_down == projection.tan_down && map.projection.tan_up == projection.tan_up;
				if (current && applied_eye_ == eye && applied.load(std::memory_order_acquire) == context) return;
				if (!current && !build(map, projection, extent.width, extent.height, value))
					return clear(context);

				nv::viewport_rates viewport{true, {}};
				viewport.table.fill(nv::pixel_rate::full);
				viewport.table[std::size_t(rate::wide)] = nv::pixel_rate::wide;
				viewport.table[std::size_t(rate::tall)] = nv::pixel_rate::tall;
				viewport.table[std::size_t(rate::quarter)] = nv::pixel_rate::quarter;
				viewport.table[std::size_t(rate::sixteenth)] = nv::pixel_rate::sixteenth;
				nv::viewports_rates rates{nv::version_of<nv::viewports_rates>(1), 1, &viewport};
				auto result = guarded_set_rates(api_, context, &rates);
				if (!result) result = guarded_set_view(api_, context, map.view.Get());
				// Remember even a failed call, so that clear() undoes half of it.
				applied.store(context, std::memory_order_release);
				applied_eye_ = eye;
				if (result)
				{
					clear(context);
					return stop("the driver refused the detail map", result);
				}
				passes.fetch_add(1, std::memory_order_relaxed);
				reason.store("ok", std::memory_order_relaxed);
			}

		private:
			static void stop(const char* why, const int result) noexcept
			{
				if (broken.exchange(true, std::memory_order_acq_rel)) return;
				reason.store(why, std::memory_order_relaxed);
				console::warn("[VR] lighter edges turned off for this session: %s (%d)\n", why, result);
			}

			bool ensure_device(ID3D11DeviceContext* context)
			{
				ComPtr<ID3D11Device> device;
				context->GetDevice(&device);
				if (!device) return false;
				if (device == device_) return true;
				clear(context);
				reset();
				if (dxvk_runtime::active()) return stop("not available with the Vulkan renderer", 0), false;
				if (!loaded_)
				{
					const auto library = LoadLibraryExW(L"nvapi64.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
					if (!library) return stop("it needs an NVIDIA card", 0), false;
					if (!api_.load(reinterpret_cast<nv::entry_points::query_fn>(
						GetProcAddress(library, "nvapi_QueryInterface"))))
						return stop("the NVIDIA driver is too old", 0), false;
					if (const auto result = guarded_initialize(api_)) return stop("the NVIDIA driver did not start", result), false;
					loaded_ = true;
				}
				nv::capabilities found{};
				const auto result = guarded_capabilities(api_, device.Get(), &found);
				if (result || !(found.flags & nv::variable_rate_flag))
					return stop("it needs a GTX 16 or RTX card", result), false;
				device_ = std::move(device);
				return true;
			}

			bool build(eye_map& map, const engine_stereo_bridge::eye_projection& projection,
				const std::uint32_t width, const std::uint32_t height, const level value)
			{
				const auto data = build_map(width, height, projection, value);
				if (data.empty()) return false;
				if (!map.view || map.width != width || map.height != height)
				{
					map = {};
					D3D11_TEXTURE2D_DESC desc{};
					desc.Width = tiles(width);
					desc.Height = tiles(height);
					desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
					desc.Format = DXGI_FORMAT_R8_UINT;
					desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
					nv::view_description view{};
					view.version = nv::version_of<nv::view_description>(1);
					view.format = desc.Format;
					view.dimension = 4;
					if (FAILED(device_->CreateTexture2D(&desc, nullptr, &map.texture)))
						return stop("the detail map could not be created", 0), false;
					if (const auto result = guarded_create(api_, device_.Get(), map.texture.Get(), &view, &map.view);
						result || !map.view)
						return stop("the driver refused the detail map", result), false;
				}
				ComPtr<ID3D11DeviceContext> context;
				device_->GetImmediateContext(&context);
				context->UpdateSubresource(map.texture.Get(), 0, nullptr, data.data(), tiles(width), 0);
				map.width = width;
				map.height = height;
				map.projection = projection;
				map.value = value;
				remaining.store(remaining_work(data), std::memory_order_relaxed);
				return true;
			}

			nv::entry_points api_{};
			bool loaded_{};
			ComPtr<ID3D11Device> device_;
			std::array<eye_map, 2> maps_{};
			std::uint32_t applied_eye_{2};
		};

		std::mutex mutex;
		// Left to the process: nothing here may be destroyed after the device is gone.
		driver& shading = *new driver;

		level requested() noexcept
		{
			if (!alive.load(std::memory_order_acquire) || broken.load(std::memory_order_acquire) || !level_dvar)
				return level::off;
			const auto value = level_dvar->current.integer;
			return value == 1 ? level::light : value == 2 ? level::strong : level::off;
		}

		// Only the pass that draws the world. Shadows, the depth copy and the
		// full-screen effects that follow keep their own rate.
		bool world_target(ID3D11DepthStencilView* depth, ID3D11RenderTargetView* color) noexcept
		{
			if (!depth || !color) return false;
			ID3D11RenderTargetView* scene{};
			std::memcpy(&scene, reinterpret_cast<const void*>(native_render_contract::target_registry_base +
				4 * native_render_contract::target_registry_stride + sizeof(void*)), sizeof(scene));
			return color == scene;
		}
	}

	void on_targets_bound(ID3D11DeviceContext* const context, ID3D11DepthStencilView* const depth,
		ID3D11RenderTargetView* const color) noexcept
	{
		const auto value = requested();
		if (value == level::off && !applied.load(std::memory_order_acquire)) return;
		try
		{
			const auto eye = value != level::off && world_target(depth, color) ?
				engine_stereo_eye_resources::current_isolated_eye(context) : 2u;
			if (eye >= 2 && applied.load(std::memory_order_acquire) != context) return;
			const std::lock_guard lock(mutex);
			if (eye < 2) shading.apply(context, eye, value);
			else shading.clear(context);
		}
		catch (...)
		{
			broken.store(true, std::memory_order_release);
			reason.store("unexpected error", std::memory_order_relaxed);
		}
	}

	void invalidate_device() noexcept
	{
		const std::lock_guard lock(mutex);
		shading.reset();
	}

	void append_status(std::ostream& output)
	{
		output << "  foveation: level=" << static_cast<int>(requested()) << " passes="
			<< passes.load(std::memory_order_relaxed) << " remaining_work="
			<< remaining.load(std::memory_order_relaxed) << " reason=" << reason.load(std::memory_order_relaxed) << '\n';
	}

	class component final : public component_interface
	{
	public:
		void post_unpack() override
		{
			static auto levels = settings::foveation.values;
			level_dvar = dvars::register_enum(settings::foveation.name, levels.data(), settings::foveation.default_index,
				game::DVAR_FLAG_SAVED,
				"Less detail at the edges of the view for a higher frame rate; GTX 16 and RTX cards, applies immediately");
			alive.store(true, std::memory_order_release);
			command::add("vr_foveation_status", []
			{
				console::info("[VR] lighter edges: level=%d passes=%llu work=%.0f%% reason=%s\n",
					static_cast<int>(requested()), static_cast<unsigned long long>(passes.load()),
					remaining.load() * 100.f, reason.load());
			});
		}

		void pre_destroy() override
		{
			alive.store(false, std::memory_order_release);
		}
	};
}

REGISTER_COMPONENT(vr::foveation::component)
