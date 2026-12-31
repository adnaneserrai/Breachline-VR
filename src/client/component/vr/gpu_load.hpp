#pragma once

#include <d3d11.h>
#include <wrl/client.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <ostream>

// How long the graphics card works on each part of a VR frame. It measures only
// while a diagnostic report is being collected, so normal play sends no queries.
namespace vr::gpu_load
{
	enum class point : std::uint32_t
	{
		frame_begin,
		first_view, // the first eye, and the scope picture when there is one
		both_views,
		submit_begin,
		submit_end, // after DLSS or FSR and the copy to the headset
		count,
	};

	inline constexpr std::size_t point_count = static_cast<std::size_t>(point::count);

	struct totals
	{
		std::atomic_uint64_t frames{}, first_view_us{}, second_view_us{}, submit_us{}, whole_us{};
		std::atomic_uint64_t worst_us{}, discarded{};
	};

	namespace detail
	{
		struct slot
		{
			Microsoft::WRL::ComPtr<ID3D11Query> disjoint;
			std::array<Microsoft::WRL::ComPtr<ID3D11Query>, point_count> stamps;
			bool pending{};
		};

		// Used by the thread that renders both eyes and presents.
		struct recorder
		{
			Microsoft::WRL::ComPtr<ID3D11Device> device;
			std::array<slot, 6> slots;
			std::size_t next{};
			slot* open{};
			std::uint32_t expected{};
			unsigned long thread{};
		};

		inline std::atomic_uint32_t requests{};
		inline totals sums;
		inline recorder& shared() noexcept
		{
			// Left to the process, like the other graphics objects.
			static recorder& instance = *new recorder;
			return instance;
		}

		inline bool prepare(recorder& state, ID3D11DeviceContext* const context) noexcept
		{
			Microsoft::WRL::ComPtr<ID3D11Device> device;
			context->GetDevice(&device);
			if (!device) return false;
			if (device == state.device) return true;
			state.open = nullptr;
			state.device.Reset();
			state.slots = {};
			const D3D11_QUERY_DESC disjoint{D3D11_QUERY_TIMESTAMP_DISJOINT, 0}, stamp{D3D11_QUERY_TIMESTAMP, 0};
			for (auto& item : state.slots)
			{
				if (FAILED(device->CreateQuery(&disjoint, &item.disjoint))) return false;
				for (auto& query : item.stamps)
					if (FAILED(device->CreateQuery(&stamp, &query))) return false;
			}
			state.device = std::move(device);
			return true;
		}

		inline void read(recorder& state, ID3D11DeviceContext* const context) noexcept
		{
			for (auto& item : state.slots)
			{
				if (!item.pending) continue;
				D3D11_QUERY_DATA_TIMESTAMP_DISJOINT clock{};
				const auto ready = context->GetData(item.disjoint.Get(), &clock, sizeof(clock), D3D11_ASYNC_GETDATA_DONOTFLUSH);
				if (ready == S_FALSE) continue;
				std::array<std::uint64_t, point_count> at{};
				bool valid = ready == S_OK && !clock.Disjoint && clock.Frequency;
				for (std::size_t index{}; valid && index < point_count; ++index)
				{
					valid = context->GetData(item.stamps[index].Get(), &at[index], sizeof(at[index]),
						D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK && (!index || at[index] >= at[index - 1]);
				}
				item.pending = false;
				if (!valid)
				{
					sums.discarded.fetch_add(1, std::memory_order_relaxed);
					continue;
				}
				const auto between = [&](const point from, const point to) noexcept
				{
					return (at[std::size_t(to)] - at[std::size_t(from)]) * 1'000'000ull / clock.Frequency;
				};
				const auto whole = between(point::frame_begin, point::submit_end);
				sums.first_view_us.fetch_add(between(point::frame_begin, point::first_view), std::memory_order_relaxed);
				sums.second_view_us.fetch_add(between(point::first_view, point::both_views), std::memory_order_relaxed);
				sums.submit_us.fetch_add(between(point::submit_begin, point::submit_end), std::memory_order_relaxed);
				sums.whole_us.fetch_add(whole, std::memory_order_relaxed);
				if (whole > sums.worst_us.load(std::memory_order_relaxed)) sums.worst_us.store(whole, std::memory_order_relaxed);
				sums.frames.fetch_add(1, std::memory_order_relaxed);
			}
		}
	}

	inline void request() noexcept { detail::requests.fetch_add(1, std::memory_order_acq_rel); }
	inline void release() noexcept { detail::requests.fetch_sub(1, std::memory_order_acq_rel); }

	// Points must arrive in order. A frame with a missing one is dropped.
	inline void mark(ID3D11DeviceContext* const context, const point at) noexcept
	{
		auto& state = detail::shared();
		const auto thread = GetCurrentThreadId();
		if (at == point::frame_begin)
		{
			const bool wanted = detail::requests.load(std::memory_order_acquire) != 0;
			if (!wanted && !state.device) return;
			if (state.open && state.thread != thread) return;
			if (!context || !detail::prepare(state, context)) return;
			if (state.open)
			{
				// The previous frame never reached the headset. Its result is unused.
				context->End(state.open->disjoint.Get());
				state.open = nullptr;
				detail::sums.discarded.fetch_add(1, std::memory_order_relaxed);
			}
			detail::read(state, context);
			if (!wanted)
			{
				// Give the device back once the last results are in.
				for (const auto& item : state.slots)
					if (item.pending) return;
				state.slots = {};
				state.device.Reset();
				state.next = 0;
				return;
			}
			auto& item = state.slots[state.next];
			if (item.pending) return;
			state.next = (state.next + 1) % state.slots.size();
			context->Begin(item.disjoint.Get());
			context->End(item.stamps[0].Get());
			state.open = &item;
			state.expected = 1;
			state.thread = thread;
			return;
		}
		if (!state.open || state.thread != thread || state.expected != static_cast<std::uint32_t>(at)) return;
		context->End(state.open->stamps[std::size_t(at)].Get());
		++state.expected;
		if (at != point::submit_end) return;
		context->End(state.open->disjoint.Get());
		state.open->pending = true;
		state.open = nullptr;
	}

	inline void append_status(std::ostream& output)
	{
		const auto& sums = detail::sums;
		const auto frames = sums.frames.load(std::memory_order_relaxed);
		const auto average = [frames](const std::atomic_uint64_t& value)
		{
			return frames ? value.load(std::memory_order_relaxed) / frames : 0;
		};
		output << "  gpu_load: frames=" << frames << " avg_us(first_view/second_view/submit/whole)="
			<< average(sums.first_view_us) << '/' << average(sums.second_view_us) << '/'
			<< average(sums.submit_us) << '/' << average(sums.whole_us)
			<< " worst_us=" << sums.worst_us.load(std::memory_order_relaxed)
			<< " discarded=" << sums.discarded.load(std::memory_order_relaxed)
			<< " note=elapsed_on_the_card_including_waits\n";
	}
}
