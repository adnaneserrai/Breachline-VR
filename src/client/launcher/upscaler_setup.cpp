#include <std_include.hpp>
#include "upscaler_setup.hpp"
#include "vr_settings.hpp"
#include "vr_settings_config.hpp"
#include "component/game_data.hpp"
#include "component/vr/upscaler_files.hpp"

#include <utils/compression.hpp>
#include <utils/cryptography.hpp>
#include <utils/http.hpp>
#include <utils/io.hpp>

#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <chrono>
#include <fstream>

namespace launcher_upscaler
{
	namespace
	{
		using Microsoft::WRL::ComPtr;
		using nlohmann::json;
		namespace files = vr::upscaler_files;

		constexpr auto download_failed = "error.upscalerDownload";
		constexpr auto save_failed = "error.upscalerSave";

		bool supports_d3d12(IDXGIAdapter1* adapter)
		{
			static const auto library = LoadLibraryExW(L"d3d12.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
			const auto create = library
				? reinterpret_cast<PFN_D3D12_CREATE_DEVICE>(GetProcAddress(library, "D3D12CreateDevice")) : nullptr;
			// Without an output pointer this only tests for support.
			return create && SUCCEEDED(create(adapter, D3D_FEATURE_LEVEL_12_0, __uuidof(ID3D12Device), nullptr));
		}

		// DLSS needs a GeForce RTX card. FSR runs on any recent card.
		std::string detect(bool& old_driver)
		{
			ComPtr<IDXGIFactory1> factory;
			if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return {};
			std::string result;
			ComPtr<IDXGIAdapter1> adapter;
			for (UINT index = 0; factory->EnumAdapters1(index, &adapter) == S_OK; ++index)
			{
				DXGI_ADAPTER_DESC1 desc{};
				if (FAILED(adapter->GetDesc1(&desc)) || desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) continue;
				if (desc.VendorId == 0x10DE && std::wstring_view(desc.Description).find(L"RTX") != std::wstring_view::npos)
				{
					LARGE_INTEGER version{};
					old_driver = SUCCEEDED(adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &version)) &&
						files::nvidia_driver(static_cast<std::uint64_t>(version.QuadPart)) < files::dlss_driver;
					return std::string(files::dlss.id);
				}
				if (result.empty() && supports_d3d12(adapter.Get())) result = files::fsr.id;
			}
			return result;
		}

		bool vulkan_renderer_selected()
		{
			const auto values = launcher_vr_settings::read_values(launcher_vr_settings::read_profile());
			return values.at(vr::settings::dxvk.name).get<bool>();
		}

		const files::package* find(const std::string& id)
		{
			for (const auto* item : {&files::dlss, &files::fsr})
				if (item->id == id) return item;
			return nullptr;
		}

		bool matches(const files::file& expected, const std::string& data)
		{
			return data.size() == expected.size &&
				_stricmp(utils::cryptography::sha256::compute(data, true).c_str(), expected.sha256) == 0;
		}

		bool already_saved(const std::filesystem::path& path, const files::file& expected)
		{
			std::error_code error;
			if (std::filesystem::file_size(path, error) != expected.size || error) return false;
			std::ifstream stream(path, std::ios::binary);
			std::string data(static_cast<std::size_t>(expected.size), '\0');
			return stream.read(data.data(), static_cast<std::streamsize>(data.size())) && matches(expected, data);
		}

		std::string run(const files::package& package, std::atomic_bool& cancelled, std::atomic_uint64_t& received)
		{
			using clock = std::chrono::steady_clock;
			const auto root = files::folder(package);
			std::error_code error;
			std::filesystem::create_directories(root, error);
			if (root.empty() || error) return save_failed;

			std::uint64_t done{};
			for (const auto& item : package.files)
			{
				const auto size = item.packed ? item.packed : item.size;
				if (!already_saved(root / item.name, item))
				{
					std::uint64_t current{};
					auto last_progress = clock::now();
					utils::http::request_options options;
					options.timeout = std::chrono::hours(1);
					options.max_response_bytes = static_cast<std::size_t>(size);
					options.follow_redirects = true;
					if (item.packed)
						options.range = std::to_string(item.offset) + "-" + std::to_string(item.offset + item.packed - 1);
					options.cancelled = [&]
					{
						return cancelled.load() || clock::now() - last_progress > std::chrono::seconds(45);
					};
					auto data = utils::http::get_data(item.url, {}, [&](const std::size_t now, std::size_t, std::size_t)
					{
						if (now == current) return;
						current = now;
						last_progress = clock::now();
						received.store(done + (std::min)(static_cast<std::uint64_t>(now), size));
					}, options);
					if (cancelled.load()) return "cancelled";
					if (!data || data->size() != size) return download_failed;
					if (item.packed)
						*data = utils::compression::zlib::inflate_raw(*data, static_cast<std::size_t>(item.size));
					// Never keep a file that differs from the one the vendor published.
					if (!matches(item, *data)) return download_failed;
					if (!utils::io::write_file_atomic(root / item.name, *data)) return save_failed;
				}
				done += size;
				received.store(done);
			}
			return {};
		}
	}

	service::~service()
	{
		if (transfer_) transfer_->cancelled.store(true);
		if (worker_.valid()) worker_.wait();
	}

	json service::status()
	{
		if (!supported_)
		{
			std::string result;
			try
			{
				if (game_data::is_game_directory_available() && !vulkan_renderer_selected()) result = detect(old_driver_);
			}
			catch (const std::exception&) {}
			supported_ = std::move(result);
		}
		finish();
		return report();
	}

	json service::install()
	{
		finish();
		const auto* package = supported_ ? find(*supported_) : nullptr;
		if (!package) throw std::runtime_error("No upscaler is available for this graphics card.");
		if (!worker_.valid())
		{
			failure_.clear();
			transfer_ = std::make_shared<transfer>();
			worker_ = std::async(std::launch::async, [package, state = transfer_]() -> std::string
			{
				try { return run(*package, state->cancelled, state->received); }
				catch (const std::exception&) { return download_failed; }
			});
		}
		return report();
	}

	json service::cancel()
	{
		if (transfer_) transfer_->cancelled.store(true);
		return report();
	}

	void service::finish()
	{
		if (!worker_.valid() || worker_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
		failure_ = worker_.get();
		if (failure_ == "cancelled") failure_.clear();
	}

	json service::report() const
	{
		const auto* package = supported_ ? find(*supported_) : nullptr;
		auto ready = json::array();
		for (const auto* item : {&files::dlss, &files::fsr})
			if (files::installed(*item)) ready.push_back(std::string(item->id));
		return {{"ok", true}, {"ready", std::move(ready)}, {"kind", package ? std::string(package->id) : std::string{}},
			{"installed", package && files::installed(*package)}, {"busy", worker_.valid()},
			{"received", transfer_ ? transfer_->received.load() : 0u},
			{"total", package ? package->download_size() : 0u}, {"failure", failure_}, {"oldDriver", old_driver_}};
	}
}
