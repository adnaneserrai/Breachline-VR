#pragma once
#include "stance_posture.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <optional>

namespace vr::controller_input
{
	class physical_crouch
	{
		using clock = std::chrono::steady_clock;
		static constexpr float crouch_drop = .27f;
		static constexpr float stand_drop = .12f;
		static constexpr auto hold = std::chrono::milliseconds(300);
		static constexpr auto settle = std::chrono::milliseconds(600);
		static constexpr auto max_gap = std::chrono::milliseconds(150);

		std::uint64_t reference_{};
		clock::time_point last_{}, stable_since_{}, transition_since_{};
		float last_height_{}, stable_height_{};
		std::optional<float> standing_height_;
		bool low_{}, transitioning_{}, rearm_{}, suspended_{};

	public:
		void reset() noexcept {*this = {};}
		std::optional<float> standing_height() const noexcept {return standing_height_;}

		std::optional<posture> consume(float height, bool valid, posture actual, bool allowed,
			clock::time_point sampled_at, std::uint64_t reference, bool manual, bool enabled) noexcept
		{
			if (!enabled || !valid || !reference || !std::isfinite(height))
			{
				reset();
				return {};
			}
			if (reference_ != reference || sampled_at < last_ || sampled_at - last_ > max_gap ||
				std::abs(height - last_height_) > .25f)
			{
				reset();
				reference_ = reference;
				last_ = stable_since_ = sampled_at;
				last_height_ = stable_height_ = height;
				return {};
			}
			const bool fresh = sampled_at != last_;
			last_ = sampled_at;
			last_height_ = height;
			if (!allowed || (actual != posture::stand && actual != posture::crouch))
			{
				suspended_ = true;
				transitioning_ = false;
				stable_height_ = height;
				stable_since_ = sampled_at;
				return {};
			}
			if (suspended_ || manual)
			{
				// Match the current height before accepting a new movement.
				if (standing_height_)
				{
					const float drop = *standing_height_ - height;
					rearm_ = drop > stand_drop && drop < crouch_drop;
					if (!rearm_) low_ = drop >= crouch_drop;
				}
				suspended_ = false;
				transitioning_ = false;
				return {};
			}
			if (!fresh) return {};

			// Start at a settled height and only relearn upward. A seated start
			// establishes a neutral position, even in a floorless tracking space.
			if (std::abs(height - stable_height_) > .045f)
			{
				stable_height_ = height;
				stable_since_ = sampled_at;
			}
			if (sampled_at - stable_since_ >= settle &&
				(!standing_height_ || stable_height_ > *standing_height_ + .06f))
			{
				standing_height_ = stable_height_;
			}
			if (!standing_height_) return {};

			const float drop = *standing_height_ - height;
			if (rearm_)
			{
				if (drop <= stand_drop || drop >= crouch_drop)
				{
					low_ = drop >= crouch_drop;
					rearm_ = false;
				}
				return {};
			}
			const bool crossed = low_ ? drop <= stand_drop : drop >= crouch_drop;
			if (!crossed)
			{
				transitioning_ = false;
				return {};
			}
			if (!transitioning_)
			{
				transitioning_ = true;
				transition_since_ = sampled_at;
			}
			if (sampled_at - transition_since_ < hold) return {};
			transitioning_ = false;
			low_ = !low_;
			// Consume the edge even when a native request is refused.
			return low_ ? posture::crouch : posture::stand;
		}
	};

	inline float overlapping_crouch_drop(float physical_drop, float native_drop) noexcept
	{
		return std::min(std::max(physical_drop, 0.f), native_drop);
	}
}
