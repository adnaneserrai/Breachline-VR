#pragma once
#include <json.hpp>
#include <atomic>
#include <cstdint>
#include <future>
#include <memory>
#include <optional>
#include <string>

namespace launcher_upscaler
{
	// Installs the vendor files for the upscaler that suits the graphics card.
	// Only the UI thread calls this class; the download has its own worker.
	class service
	{
	public:
		~service();
		nlohmann::json status();
		nlohmann::json install();
		nlohmann::json cancel();

	private:
		struct transfer
		{
			std::atomic_bool cancelled{};
			std::atomic_uint64_t received{};
		};

		void finish();
		nlohmann::json report() const;

		std::optional<std::string> supported_; // package id, or empty when none fits
		bool old_driver_{};                    // the NVIDIA driver cannot run DLSS yet
		std::shared_ptr<transfer> transfer_;
		std::future<std::string> worker_;      // error key, empty after a success
		std::string failure_;
	};
}
