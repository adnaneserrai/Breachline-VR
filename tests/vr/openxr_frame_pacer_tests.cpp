// Drives the frame pacer in the renderer's call order against a fake runtime that
// rejects any xrWaitFrame, xrBeginFrame or xrEndFrame issued out of order.
#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>

#include "component/vr/openxr_frame_pacer.hpp"

namespace
{
	std::atomic_int errors{}, ended{};
	std::atomic_bool waited{}, begun{}, running{true};
	std::atomic_int64_t now{1'000'000'000}, begun_time{}, waited_time{};
	std::atomic<XrResult> wait_result{XR_SUCCESS};
	constexpr XrDuration period = 13'888'888;

	void expect(const bool condition, const char* message)
	{
		if (condition)
			return;
		++errors;
		std::printf("FAILED: %s\n", message);
	}

	XrResult XRAPI_CALL wait_frame(XrSession, const XrFrameWaitInfo* info, XrFrameState* state)
	{
		expect(info->type == XR_TYPE_FRAME_WAIT_INFO && state->type == XR_TYPE_FRAME_STATE, "wait structure types");
		expect(running, "wait after the session stopped");
		expect(!waited, "two waits without a begin");
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
		if (wait_result != XR_SUCCESS)
			return wait_result;
		waited_time = now += period;
		*state = {XR_TYPE_FRAME_STATE, nullptr, waited_time, period, XR_TRUE};
		waited = true;
		return XR_SUCCESS;
	}

	XrResult XRAPI_CALL begin_frame(XrSession, const XrFrameBeginInfo* info)
	{
		expect(info->type == XR_TYPE_FRAME_BEGIN_INFO, "begin structure type");
		expect(waited && !begun, "begin without a wait");
		begun_time = waited_time.load();
		waited = false;
		begun = true;
		return XR_SUCCESS;
	}

	XrResult XRAPI_CALL end_frame(XrSession, const XrFrameEndInfo* info)
	{
		expect(begun, "end without a begin");
		expect(info->displayTime == begun_time, "end uses the runtime's display time");
		begun = false;
		++ended;
		return XR_SUCCESS;
	}

	// Frame N+1 is requested while frame N is still open, as the renderer does.
	void play(vr::openxr_frame_pacer& pacer, const int frames, const bool overlapped)
	{
		const XrSession session{};
		XrFrameState current{XR_TYPE_FRAME_STATE}, next{XR_TYPE_FRAME_STATE};
		expect(pacer.wait(session, current) == XR_SUCCESS && pacer.begin(session) == XR_SUCCESS, "first frame");
		for (int i = 0; i < frames; ++i)
		{
			if (overlapped)
			{
				expect(pacer.wait(session, next) == XR_SUCCESS, "overlapped wait");
				expect(next.predictedDisplayTime > current.predictedDisplayTime, "display time advances");
				expect(next.predictedDisplayTime - current.predictedDisplayTime <= period * 3, "display time stays close");
			}
			std::this_thread::sleep_for(std::chrono::milliseconds(i % 4));
			XrFrameEndInfo end{XR_TYPE_FRAME_END_INFO};
			end.displayTime = current.predictedDisplayTime;
			expect(pacer.end(session, end) == XR_SUCCESS, "end");
			if (!overlapped)
				expect(pacer.wait(session, next) == XR_SUCCESS, "wait");
			expect(pacer.begin(session) == XR_SUCCESS, "begin");
			current = next;
		}
		XrFrameEndInfo end{XR_TYPE_FRAME_END_INFO};
		end.displayTime = current.predictedDisplayTime;
		expect(pacer.end(session, end) == XR_SUCCESS, "last end");
	}

	void stop_session(vr::openxr_frame_pacer& pacer)
	{
		expect(pacer.reset(), "helper is idle before the session ends");
		running = false;
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
		waited = begun = false;
		running = true;
	}
}

int main()
{
	vr::openxr_frame_pacer pacer;
	pacer.configure(wait_frame, begin_frame, end_frame, true);
	for (int session = 0; session < 4; ++session)
	{
		play(pacer, 150, session % 2 == 0);
		stop_session(pacer);
	}
	expect(ended == 604, "every frame reaches the runtime");

	// A failed wait must surface from end(), then the next session must recover.
	play(pacer, 5, true);
	expect(pacer.reset(), "idle before the failure test");
	waited = false;
	XrFrameState state{XR_TYPE_FRAME_STATE};
	wait_result = XR_ERROR_SESSION_LOST;
	expect(pacer.wait({}, state) == XR_ERROR_SESSION_LOST, "a failed wait is reported");
	wait_result = XR_SUCCESS;
	stop_session(pacer);
	play(pacer, 5, true);
	stop_session(pacer);

	// Other runtimes keep their own order.
	pacer.configure(wait_frame, begin_frame, end_frame, false);
	play(pacer, 20, false);
	stop_session(pacer);

	std::printf("openxr frame pacer: %d frames, %d errors\n", ended.load(), errors.load());
	return errors ? 1 : 0;
}
