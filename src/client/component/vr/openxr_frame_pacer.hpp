#pragma once

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

#include <openxr/openxr.h>

namespace vr
{
	// Keeps the frame loop smooth on Meta Quest Link.
	//
	// The renderer prepares frame N+1 while frame N is still open. The Oculus
	// runtime answers such an overlapped xrWaitFrame with ever longer stalls, and
	// once a frame stays open for more than one refresh it shows only every other
	// refresh.
	//
	// With pacing enabled, wait() answers at once with an extrapolated display time.
	// The runtime's own xrWaitFrame and xrBeginFrame run right before xrEndFrame,
	// when the frame is ready, and xrEndFrame gets the runtime's display time. A
	// helper thread starts the next xrWaitFrame as soon as a frame has ended, so
	// waiting overlaps the rendering work.
	//
	// Every call must come from the thread that owns the frame loop.
	class openxr_frame_pacer
	{
	public:
		openxr_frame_pacer() = default;
		openxr_frame_pacer(const openxr_frame_pacer&) = delete;
		openxr_frame_pacer& operator=(const openxr_frame_pacer&) = delete;
		~openxr_frame_pacer()
		{
			if (!stop())
				helper_.detach(); // The runtime never answered; do not block the exit.
		}

		void configure(const PFN_xrWaitFrame wait, const PFN_xrBeginFrame begin, const PFN_xrEndFrame end,
		               const bool enabled)
		{
			enabled_ = stop() && enabled;
			wait_ = wait;
			begin_ = begin;
			end_ = end;
		}

		XrResult wait(const XrSession session, XrFrameState& state)
		{
			if (!enabled_ || !last_.predictedDisplayTime)
			{
				extrapolated_ = false;
				return real_wait(session, state);
			}
			extrapolated_ = true;
			state.predictedDisplayTime = last_.predictedDisplayTime +
			                             std::max(step_, last_.predictedDisplayPeriod) * (begin_owed_ ? 2 : 1);
			state.predictedDisplayPeriod = last_.predictedDisplayPeriod;
			state.shouldRender = last_.shouldRender;
			return XR_SUCCESS;
		}

		XrResult begin(const XrSession session)
		{
			if (extrapolated_)
			{
				begin_owed_ = true;
				return XR_SUCCESS;
			}
			return real_begin(session);
		}

		XrResult end(const XrSession session, XrFrameEndInfo info)
		{
			if (begin_owed_)
			{
				begin_owed_ = false;
				XrFrameState state{XR_TYPE_FRAME_STATE};
				if (const auto result = real_wait(session, state); XR_FAILED(result))
					return result;
				if (const auto result = real_begin(session); XR_FAILED(result))
					return result;
				info.displayTime = state.predictedDisplayTime;
			}
			const auto result = end_(session, &info);
			if (enabled_ && XR_SUCCEEDED(result))
				start_wait(session);
			return result;
		}

		// Call before the session ends or is destroyed: no wait may outlive it.
		bool reset()
		{
			std::unique_lock lock(mutex_);
			const bool idle = idle_.wait_for(lock, std::chrono::seconds(2), [this] { return !requested_; });
			pending_ = false;
			begin_owed_ = extrapolated_ = false;
			last_ = {};
			step_ = 0;
			return idle;
		}

	private:
		XrResult real_begin(const XrSession session) const
		{
			const XrFrameBeginInfo info{XR_TYPE_FRAME_BEGIN_INFO};
			return begin_(session, &info);
		}

		XrResult real_wait(const XrSession session, XrFrameState& state)
		{
			XrResult result;
			if (pending_)
			{
				std::unique_lock lock(mutex_);
				idle_.wait(lock, [this] { return !requested_; });
				pending_ = false;
				result = helper_result_;
				state = helper_state_;
			}
			else
			{
				const XrFrameWaitInfo info{XR_TYPE_FRAME_WAIT_INFO};
				result = wait_(session, &info, &state);
			}
			if (XR_FAILED(result))
				return result;
			// Smoothed display-time advance, ignoring pauses such as loading screens.
			constexpr XrDuration longest_step = 200'000'000;
			const XrDuration step = state.predictedDisplayTime - last_.predictedDisplayTime;
			if (last_.predictedDisplayTime && step > 0 && step < longest_step)
				step_ = step_ ? (step_ * 7 + step) / 8 : step;
			last_ = state;
			return result;
		}

		void start_wait(const XrSession session)
		{
			const std::lock_guard lock(mutex_);
			if (requested_ || pending_)
				return;
			if (!helper_.joinable())
			{
				stopping_ = false;
				helper_ = std::thread([this] { run(); });
			}
			helper_session_ = session;
			requested_ = pending_ = true;
			wake_.notify_one();
		}

		void run()
		{
			std::unique_lock lock(mutex_);
			for (;;)
			{
				wake_.wait(lock, [this] { return requested_ || stopping_; });
				if (stopping_)
					return;
				const auto session = helper_session_;
				lock.unlock();
				const XrFrameWaitInfo info{XR_TYPE_FRAME_WAIT_INFO};
				XrFrameState state{XR_TYPE_FRAME_STATE};
				const auto result = wait_(session, &info, &state);
				lock.lock();
				helper_state_ = state;
				helper_result_ = result;
				requested_ = false;
				idle_.notify_all();
			}
		}

		bool stop()
		{
			if (!reset())
				return false;
			if (!helper_.joinable())
				return true;
			{
				const std::lock_guard lock(mutex_);
				stopping_ = true;
				wake_.notify_one();
			}
			helper_.join();
			return true;
		}

		PFN_xrWaitFrame wait_{};
		PFN_xrBeginFrame begin_{};
		PFN_xrEndFrame end_{};
		bool enabled_{};
		// extrapolated_: the last wait() did not call the runtime.
		// begin_owed_: the open frame still needs its real wait and begin.
		bool extrapolated_{}, begin_owed_{};
		XrFrameState last_{};
		XrDuration step_{};

		std::thread helper_;
		std::mutex mutex_;
		std::condition_variable wake_, idle_;
		// requested_: the helper is waiting. pending_: its result was not used yet.
		bool requested_{}, stopping_{}, pending_{};
		XrSession helper_session_{};
		XrFrameState helper_state_{};
		XrResult helper_result_{};
	};
}
