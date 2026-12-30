#pragma once
#include "update_package.hpp"
#include <atomic>
#include <future>
#include <memory>

namespace launcher_update
{
	// Looks for a newer release once per launcher start, and installs it when the
	// player asks. Only the UI thread calls this class; the work has its own thread.
	class service
	{
	public:
		~service();
		nlohmann::json status();
		nlohmann::json install();
		nlohmann::json cancel();
		bool busy() const { return installing_; }
		// True once, when the new version is in place and has to be started.
		bool take_restart();
		void fail(std::string error);

	private:
		struct transfer
		{
			std::atomic_bool cancelled{};
			std::atomic_bool applying{};
			std::atomic_uint64_t received{};
		};

		void finish();
		nlohmann::json report() const;

		std::shared_ptr<transfer> transfer_ = std::make_shared<transfer>();
		std::future<std::optional<release>> check_;
		std::future<std::string> worker_; // error key, empty after a success
		std::optional<release> available_;
		std::string failure_;
		bool checked_{};
		bool installing_{};
		bool installed_{};
		bool restart_{};
	};
}
