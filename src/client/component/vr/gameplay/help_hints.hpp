#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>
#include "component/game_text.hpp"

// Short instructions for gestures that the native game never explains. The
// policy is engine independent; help_hints.cpp supplies the state and draws.
namespace vr::gameplay::help_hints
{
	enum class hint { none, climb, reload };

	struct sample
	{
		std::uint64_t now_ms{};
		bool climbing{}; // Ice climb, including the scripted swing before it.
		unsigned latched{}; // Bit per hand whose pick holds the ice.
		bool empty{}; // Held weapon has no round left, but the reserve has some.
		std::uint64_t weapon{}; // The empty weapon, otherwise a loaded one.
	};

	class policy
	{
	public:
		// Enough correct gestures to show that the instruction is understood.
		static constexpr int climb_steps = 4, reloads = 3;
		static constexpr std::uint64_t reload_delay_ms = 3000, reload_visible_ms = 12000;
		// A pause or a menu stops the updates, and must not use up the time.
		static constexpr std::uint64_t longest_step_ms = 250;

		hint update(const sample& value) noexcept
		{
			const auto step = value.now_ms > last_ms_ ? std::min(value.now_ms - last_ms_, longest_step_ms) : 0;
			last_ms_ = value.now_ms;
			if (value.climbing != climbing_)
			{
				climbing_ = value.climbing;
				steps_ = 0; // A fall starts the climb again, so explain it again.
				latched_ = value.latched;
			}
			for (unsigned hand = 1; hand <= 2; hand <<= 1)
				if ((value.latched & hand) && !(latched_ & hand)) ++steps_;
			latched_ = value.latched;
			if (climbing_)
			{
				empty_ = false;
				return steps_ < climb_steps ? hint::climb : hint::none;
			}

			// Changing to another weapon is not a reload.
			if (!value.empty && empty_ && value.weapon == weapon_ && loaded_ < reloads) ++loaded_;
			waited_ = value.empty && empty_ && value.weapon == weapon_ ? waited_ + step : 0;
			empty_ = value.empty;
			weapon_ = value.weapon;
			return empty_ && loaded_ < reloads && waited_ >= reload_delay_ms &&
				waited_ < reload_delay_ms + reload_visible_ms ? hint::reload : hint::none;
		}

	private:
		bool climbing_{}, empty_{};
		unsigned latched_{};
		int steps_{}, loaded_{};
		std::uint64_t last_ms_{}, waited_{}, weapon_{};
	};

	// Translations choose their own line break.
	inline std::vector<game_text::runs> lines(const game_text::runs& source)
	{
		std::vector<game_text::runs> out(1);
		for (const auto& run : source)
			for (std::size_t from = 0;;)
			{
				const auto end = run.value.find('\n', from);
				auto part = run.value.substr(from, end == std::string::npos ? end : end - from);
				if (!part.empty()) out.back().push_back({std::move(part), run.emphasized});
				if (end == std::string::npos) break;
				out.emplace_back();
				from = end + 1;
			}
		return out;
	}
}
