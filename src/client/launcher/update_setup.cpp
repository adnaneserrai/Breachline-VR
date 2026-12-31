#include <std_include.hpp>
#include "update_setup.hpp"
#include "launch_process.hpp"
#include "product.hpp"
#include <version.h>

#include <utils/cryptography.hpp>
#include <utils/http.hpp>

#include <TlHelp32.h>

namespace launcher_update
{
	namespace
	{
		using nlohmann::json;

		constexpr auto download_failed = "error.upscalerDownload";
		constexpr auto save_failed = "error.upscalerSave";
		constexpr auto still_running = "error.updateRunning";

		// Two launcher windows must never exchange files at the same time.
		class exchange_lock
		{
		public:
			exchange_lock() : handle_(CreateMutexW(nullptr, FALSE, L"Local\\breachline-update"))
			{
				const auto result = handle_ ? WaitForSingleObject(handle_, 0) : WAIT_FAILED;
				owned_ = result == WAIT_OBJECT_0 || result == WAIT_ABANDONED;
			}
			~exchange_lock()
			{
				if (owned_) ReleaseMutex(handle_);
				if (handle_) CloseHandle(handle_);
			}
			exchange_lock(const exchange_lock&) = delete;
			exchange_lock& operator=(const exchange_lock&) = delete;
			explicit operator bool() const { return owned_; }

		private:
			HANDLE handle_{};
			bool owned_{};
		};

		// The game runs from the same EXE as the launcher.
		bool another_client_is_running(const std::filesystem::path& client)
		{
			const auto snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
			if (snapshot == INVALID_HANDLE_VALUE) return false;
			const auto close = gsl::finally([&] { CloseHandle(snapshot); });
			PROCESSENTRY32W entry{};
			entry.dwSize = sizeof(entry);
			for (auto more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry))
			{
				if (entry.th32ProcessID == GetCurrentProcessId()
					|| _wcsicmp(entry.szExeFile, client.filename().c_str()) != 0) continue;
				const auto process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID);
				if (!process) return true;
				std::wstring path(32768, L'\0');
				auto size = static_cast<DWORD>(path.size());
				const auto found = QueryFullProcessImageNameW(process, 0, path.data(), &size);
				CloseHandle(process);
				path.resize(found ? size : 0);
				if (!found || _wcsicmp(path.c_str(), client.c_str()) == 0) return true;
			}
			return false;
		}

		bool can_update(const std::filesystem::path& client)
		{
			return _wcsicmp(client.filename().c_str(), std::wstring(client_name.begin(), client_name.end()).c_str()) == 0;
		}

		std::optional<release> check(const std::filesystem::path& root, const std::atomic_bool& cancelled)
		{
			// The previous EXE needs a moment to close after an update.
			for (auto attempt = 0; attempt < 20 && !cancelled.load(); ++attempt)
			{
				const exchange_lock lock;
				if (!lock || clean(root)) break;
				std::this_thread::sleep_for(std::chrono::milliseconds(250));
			}
			utils::http::request_options options;
			options.timeout = std::chrono::seconds(15);
			options.max_response_bytes = 4 * 1024 * 1024;
			options.cancelled = [&] { return cancelled.load(); };
			const auto releases = utils::http::get_data(product::release_list_url,
				{{"User-Agent", "Breachline-VR"}, {"Accept", "application/vnd.github+json"}}, {}, options);
			return releases ? find_update(*releases, VERSION, product::repository_url) : std::nullopt;
		}

		std::string run(const release& target, const std::filesystem::path& client, std::atomic_bool& cancelled,
			std::atomic_bool& applying, std::atomic_uint64_t& received)
		{
			using clock = std::chrono::steady_clock;
			if (another_client_is_running(client)) return still_running;

			std::size_t current{};
			auto last_progress = clock::now();
			utils::http::request_options options;
			options.timeout = std::chrono::hours(1);
			options.max_response_bytes = static_cast<std::size_t>(target.size);
			options.follow_redirects = true;
			options.cancelled = [&]
			{
				return cancelled.load() || clock::now() - last_progress > std::chrono::seconds(45);
			};
			const auto package = utils::http::get_data(target.url, {}, [&](const std::size_t now, std::size_t, std::size_t)
			{
				if (now == current) return;
				current = now;
				last_progress = clock::now();
				received.store((std::min)(static_cast<std::uint64_t>(now), target.size));
			}, options);
			if (cancelled.load()) return "cancelled";
			// Never open a package that differs from the published one.
			if (!package || package->size() != target.size ||
				_stricmp(utils::cryptography::sha256::compute(*package, true).c_str(), target.sha256.c_str()) != 0)
				return cancelled.load() ? "cancelled" : download_failed;

			file_map files;
			try { files = unpack(*package); }
			catch (const std::exception&) { return cancelled.load() ? "cancelled" : download_failed; }

			if (!begin_apply(cancelled, applying)) return "cancelled";
			const exchange_lock lock;
			if (!lock || another_client_is_running(client)) return still_running;
			install(client.parent_path(), files);
			return {};
		}
	}

	service::~service()
	{
		transfer_->cancelled.store(true);
		if (check_.valid()) check_.wait();
		if (worker_.valid()) worker_.wait();
	}

	json service::status()
	{
		if (!checked_)
		{
			checked_ = true;
			const auto client = launcher_process::executable_path();
			if (can_update(client))
				check_ = std::async(std::launch::async, [root = client.parent_path(), state = transfer_]() -> std::optional<release>
				{
					try { return check(root, state->cancelled); }
					catch (const std::exception&) { return {}; } // The launcher works without updates.
				});
		}
		finish();
		return report();
	}

	json service::install()
	{
		finish();
		if (!available_) throw std::runtime_error("No update is available.");
		if (!installing_ && !installed_)
		{
			failure_.clear();
			transfer_ = std::make_shared<transfer>();
			installing_ = true;
			worker_ = std::async(std::launch::async,
				[target = *available_, client = launcher_process::executable_path(), state = transfer_]() -> std::string
			{
				try { return run(target, client, state->cancelled, state->applying, state->received); }
				catch (const std::exception&) { return state->applying.load() ? save_failed : download_failed; }
			});
		}
		return report();
	}

	json service::cancel()
	{
		if (installing_) transfer_->cancelled.store(true);
		return report();
	}

	bool service::take_restart()
	{
		finish();
		return std::exchange(restart_, false);
	}

	void service::fail(std::string error) { failure_ = std::move(error); }

	void service::finish()
	{
		constexpr auto now = std::chrono::seconds(0);
		if (check_.valid() && check_.wait_for(now) == std::future_status::ready) available_ = check_.get();
		if (!worker_.valid() || worker_.wait_for(now) != std::future_status::ready) return;
		failure_ = worker_.get();
		installing_ = false;
		if (failure_.empty()) installed_ = restart_ = true;
		else if (failure_ == "cancelled") failure_.clear();
	}

	json service::report() const
	{
		return {{"ok", true}, {"checking", check_.valid()}, {"version", available_ ? available_->name : std::string{}},
			{"busy", installing_}, {"applying", transfer_->applying.load()}, {"installed", installed_},
			{"received", transfer_->received.load()}, {"total", available_ ? available_->size : 0u}, {"failure", failure_}};
	}
}
