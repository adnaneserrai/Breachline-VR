#pragma once
#include "gesture_demo.hpp"
#include "component/game_text.hpp"

// Chooses which demonstration plays. Instructions ask for one on every frame
// they are drawn; nothing here reads the engine.
namespace vr::gameplay::gesture_demo
{
	inline constexpr std::size_t gesture_count = std::size_t(gesture::fire) + 1;

	// Instructions without a clear hand movement keep their text only.
	constexpr gesture demonstration(game_text::key message) noexcept
	{
		using enum game_text::key;
		switch (message)
		{
		case help_climb: return gesture::climb;
		case help_reload:
		case trainer_reload: return gesture::reload;
		case trainer_frag:
		case trainer_flash: return gesture::grenade;
		case trainer_knife: return gesture::knife;
		case rappel_attach:
		case gulag_attach: return gesture::grab;
		case rappel_brake: return gesture::squeeze;
		case nightvision_on: return gesture::goggles_down;
		case nightvision_off: return gesture::goggles_up;
		case trainer_sprint: return gesture::sprint;
		case trainer_jump:
		case trainer_mantle: return gesture::jump;
		case trainer_crouch:
		case vehicle_duck: return gesture::crouch;
		case trainer_stand: return gesture::stand;
		case trainer_prone:
		case mine_prone: return gesture::prone;
		case trainer_fire:
		case trainer_hip_fire: return gesture::fire;
		default: return gesture::none;
		}
	}

	struct playback
	{
		gesture value{};
		double seconds{};
		float opacity{};
	};
	class director
	{
	public:
		// An instruction that skips a few frames is still the same instruction.
		static constexpr std::uint64_t keep_ms = 250, fade_ms = 350;
		// Outside the training camp a mission prompt repeats often. Show each
		// gesture for a while, then leave the player with the text.
		static constexpr std::uint64_t mission_budget_ms = 20000;

		void request(gesture value, bool limited, std::uint64_t now) noexcept
		{
			if (value == gesture::none || std::size_t(value) >= gesture_count) return;
			auto& entry = asked_[std::size_t(value)];
			entry = {now, true, limited};
		}
		playback update(std::uint64_t now) noexcept
		{
			const auto step = now > last_ ? std::min<std::uint64_t>(now - last_, 100) : 0;
			last_ = now;
			if (!wanted(current_, now))
			{
				// Finish the fade before another gesture takes the stage.
				opacity_ = std::max(0.f, opacity_ - float(step) / fade_ms);
				if (opacity_ <= 0)
				{
					current_ = gesture::none;
					for (std::size_t i = 1; i < gesture_count; ++i)
						if (wanted(gesture(i), now) && (current_ == gesture::none ||
							asked_[i].at > asked_[std::size_t(current_)].at)) current_ = gesture(i);
					elapsed_ = 0;
				}
				else elapsed_ += step;
			}
			else
			{
				opacity_ = std::min(1.f, opacity_ + float(step) / fade_ms);
				elapsed_ += step;
				if (asked_[std::size_t(current_)].limited) spent_[std::size_t(current_)] += step;
			}
			return {current_, double(elapsed_) * .001, current_ == gesture::none ? 0.f : opacity_};
		}
	private:
		struct entry { std::uint64_t at{}; bool ever{}, limited{}; };
		bool wanted(gesture value, std::uint64_t now) const noexcept
		{
			const auto& e = asked_[std::size_t(value)];
			return value != gesture::none && e.ever && now <= e.at + keep_ms &&
				(!e.limited || spent_[std::size_t(value)] < mission_budget_ms);
		}
		std::array<entry, gesture_count> asked_{};
		std::array<std::uint64_t, gesture_count> spent_{};
		gesture current_{};
		std::uint64_t last_{}, elapsed_{};
		float opacity_{};
	};

	// Turns with the player, but not with every glance: the stage stays put until
	// the head leaves it, then follows smoothly.
	class follower
	{
	public:
		static constexpr float dead_zone = 28 * degree;
		float update(float head_yaw, float seconds, bool restart) noexcept
		{
			if (restart || !std::isfinite(yaw_)) return yaw_ = head_yaw;
			const float offset = std::remainder(head_yaw - yaw_, 360 * degree);
			const float excess = offset - std::clamp(offset, -dead_zone, dead_zone);
			yaw_ += excess * (1 - std::exp(-std::clamp(seconds, 0.f, .1f) * 8));
			return yaw_;
		}
	private:
		float yaw_{};
	};
}
