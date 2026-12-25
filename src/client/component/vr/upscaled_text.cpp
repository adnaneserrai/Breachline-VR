#include <std_include.hpp>
#include "upscaled_text.hpp"
#include "component/console.hpp"
#include "eye_dlss_upscaler.hpp"
#include "render_tuning.hpp"
#include <atomic>
#include <mutex>

namespace vr::upscaled_text
{
	namespace
	{
		using Microsoft::WRL::ComPtr;

		struct entry
		{
			ID3D11Texture2D* scene{}; // identity only, never dereferenced
			pending text;
			std::uint64_t age{};
			bool ready{};
		};

		std::mutex mutex;
		std::array<std::array<entry, 4>, 2> entries;
		std::uint64_t clock{};
		std::atomic_bool broken{};

		ComPtr<ID3D11Texture2D> texture_of(ID3D11RenderTargetView* view)
		{
			ComPtr<ID3D11Resource> resource;
			ComPtr<ID3D11Texture2D> texture;
			if (view) view->GetResource(&resource);
			if (resource) (void)resource.As(&texture);
			return texture;
		}

		entry* find(ID3D11Texture2D* scene, const std::uint32_t eye)
		{
			for (auto& item : entries[eye])
				if (item.scene == scene) return &item;
			return nullptr;
		}

		void give_up(const char* why)
		{
			if (!broken.exchange(true)) console::warn("[VR text] full-size text turned off: %s\n", why);
		}
	}

	void cancel(ID3D11RenderTargetView* const target) noexcept
	{
		try
		{
			const auto scene = texture_of(target);
			const std::lock_guard lock(mutex);
			for (std::uint32_t eye = 0; eye < entries.size(); ++eye)
				if (auto* item = scene ? find(scene.Get(), eye) : nullptr)
				{
					item->ready = false;
					item->text.layers.clear();
				}
		}
		catch (...) { give_up("unexpected error"); }
	}

	bool capture_clean(ID3D11DeviceContext* const context, ID3D11RenderTargetView* const target,
		const std::uint32_t eye) noexcept
	{
		// The jitter flag is set only while an upscaler really runs.
		if (eye > 1 || !context || broken || !eye_dlss_upscaler::requested() ||
			!render_tuning::fsr3_jitter_active.load(std::memory_order_acquire)) return false;
		try
		{
			const auto scene = texture_of(target);
			if (!scene) return false;
			D3D11_TEXTURE2D_DESC desc{};
			scene->GetDesc(&desc);
			if (desc.SampleDesc.Count != 1 || desc.MipLevels != 1 || desc.ArraySize != 1) return false;

			const std::lock_guard lock(mutex);
			auto* item = find(scene.Get(), eye);
			if (!item)
			{
				item = &entries[eye][0];
				for (auto& other : entries[eye])
					if (other.age < item->age) item = &other;
				item->scene = scene.Get();
			}
			item->ready = false;
			item->text.layers.clear();
			item->age = ++clock;

			D3D11_TEXTURE2D_DESC have{};
			ComPtr<ID3D11Device> device, owner;
			context->GetDevice(&device);
			if (item->text.clean)
			{
				item->text.clean->GetDesc(&have);
				item->text.clean->GetDevice(&owner);
			}
			if (owner != device || have.Width != desc.Width || have.Height != desc.Height || have.Format != desc.Format)
			{
				desc.Usage = D3D11_USAGE_DEFAULT;
				desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
				desc.CPUAccessFlags = desc.MiscFlags = 0;
				item->text.clean.Reset();
				if (FAILED(device->CreateTexture2D(&desc, nullptr, &item->text.clean)))
				{
					give_up("scene copy creation failed");
					return false;
				}
			}
			context->CopyResource(item->text.clean.Get(), scene.Get());
			return true;
		}
		catch (...)
		{
			give_up("unexpected error");
			return false;
		}
	}

	void commit(ID3D11RenderTargetView* const target, const std::uint32_t eye, const std::uint64_t pair_id,
		std::vector<layer> layers) noexcept
	{
		if (eye > 1 || layers.empty()) return;
		try
		{
			// The upscaled image has no jitter, so the text must not have any either.
			const auto jitter = render_tuning::sample_fsr3_jitter(pair_id);
			for (auto& item : layers)
				for (auto& corner : item.canvas)
				{
					corner[0] -= jitter.ndc_x * corner[3];
					corner[1] -= jitter.ndc_y * corner[3];
				}
			const auto scene = texture_of(target);
			const std::lock_guard lock(mutex);
			if (auto* item = scene ? find(scene.Get(), eye) : nullptr; item && item->text.clean)
			{
				item->text.layers = std::move(layers);
				item->ready = true;
			}
		}
		catch (...) { give_up("unexpected error"); }
	}

	std::optional<pending> take(ID3D11Texture2D* const scene, const std::uint32_t eye) noexcept
	{
		if (eye > 1 || !scene || broken) return {};
		try
		{
			const std::lock_guard lock(mutex);
			auto* item = find(scene, eye);
			if (!item || !item->ready) return {};
			item->ready = false;
			pending result;
			result.clean = item->text.clean;
			result.layers = std::exchange(item->text.layers, {});
			return result;
		}
		catch (...)
		{
			give_up("unexpected error");
			return {};
		}
	}

	void draw(const pending& text, ID3D11DeviceContext* const context, ID3D11Texture2D* const upscaled,
		const std::uint32_t width, const std::uint32_t height) noexcept
	{
		try
		{
			ComPtr<ID3D11Device> device;
			context->GetDevice(&device);
			ComPtr<ID3D11RenderTargetView> target;
			if (FAILED(device->CreateRenderTargetView(upscaled, nullptr, &target)))
				return give_up("upscaled image cannot be drawn on");
			// Runs under the upscaler's lock. Left to the process so that no D3D
			// object is released after the device is gone.
			static auto& renderer = *new spatial_panel::renderer;
			for (const auto& item : text.layers)
				if (!renderer.draw_screen_layer(context, item.ink->view.Get(), target.Get(), item.canvas,
					width, height, item.ink->fade, {item.backdrops.data(), item.backdrop_count},
					item.ink->subtractive ? item.ink->subtractive->view.Get() : nullptr))
					return give_up("text composition failed");
		}
		catch (...) { give_up("unexpected error"); }
	}

	void reset() noexcept
	{
		const std::lock_guard lock(mutex);
		entries = {};
	}
}
