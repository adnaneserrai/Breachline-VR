#pragma once
#include "gesture_demo.hpp"
#include "component/game_text.hpp"

// Chooses which demonstration plays. Instructions ask for one on every frame
// they are drawn; nothing here reads the engine.
namespace vr::gameplay::gesture_demo
{
	inline constexpr std::size_t gesture_count = std::size_t(gesture::count);

	// Instructions without a clear hand movement keep their text only.
	constexpr gesture demonstration(game_text::key message) noexcept
	{
		using enum game_text::key;
		switch (message)
		{
		case help_climb: return gesture::climb;
		case help_reload:
		case trainer_reload: return gesture::reload;
		case help_reload_button: return gesture::reload_button;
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
		case designator_target:
		case c4_detonate: return gesture::fire;
		case designator_draw:
		case c4_draw: return gesture::belly;
		case claymore_place: return gesture::mine;
		case breach_place:
		case dsm_connect:
		case dsm_recover:
		case briefcase_pickup:
		case notebook_pickup: return gesture::use;
		case signal_flare: return gesture::flare;
		case trainer_sidearm:
		case trainer_primary: return gesture::stow;
		case trainer_ads: return gesture::aim;
		case snowmobile_drive: return gesture::steer;
		case snowmobile_fire: return gesture::vest_gun;
		case notebook_open: return gesture::case_open;
		case notebook_boost:
		case notebook_control: return gesture::fire;
		case fixed_sniper_zoom: return gesture::zoom;
		case heartbeat_fold: return gesture::sensor_fold;
		case ending_knife_pull: return gesture::pull_out;
		case help_turret: return gesture::turret;
		case help_crawl: return gesture::crawl;
		case help_throw: return gesture::draw_back;
		case help_lock: return gesture::lock_on;
		default: return gesture::none;
		}
	}

	// The steps of one weapon follow each other. They share a stage, so the weapon
	// must not move when the next step begins.
	inline bool same_place(gesture last, gesture next, std::uint64_t since_ms) noexcept
	{
		return last == next ? since_ms < 1000 : since_ms < 4000 &&
			scene_of(last) == scene::weapon && scene_of(next) == scene::weapon;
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

		// A gesture asked for with `first` takes the stage from the others.
		void request(gesture value, bool limited, std::uint64_t now, bool first = false) noexcept
		{
			if (value == gesture::none || std::size_t(value) >= gesture_count) return;
			auto& entry = asked_[std::size_t(value)];
			entry = {now, true, limited, first};
		}
		playback update(std::uint64_t now) noexcept
		{
			const auto step = now > last_ ? std::min<std::uint64_t>(now - last_, 100) : 0;
			last_ = now;
			bool first = false;
			for (std::size_t i = 1; i < gesture_count; ++i) first |= asked_[i].first && wanted(gesture(i), now);
			const auto allowed = [&](gesture value)
			{ return wanted(value, now) && (!first || asked_[std::size_t(value)].first); };
			if (!allowed(current_))
			{
				// Finish the fade before another gesture takes the stage.
				opacity_ = std::max(0.f, opacity_ - float(step) / fade_ms);
				if (opacity_ <= 0)
				{
					current_ = gesture::none;
					for (std::size_t i = 1; i < gesture_count; ++i)
						if (allowed(gesture(i)) && (current_ == gesture::none ||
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
		struct entry { std::uint64_t at{}; bool ever{}, limited{}, first{}; };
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

	// Keeps the demonstration in one place in the world, so the player can look at
	// it from every side. It moves only when it is of no use where it stands, and
	// always while faded out. Positions are in meters.
	class placement
	{
	public:
		static constexpr float reach = 2.6f, climbing_reach = 1.3f, field = 100 * degree;
		static constexpr float lost_seconds = .4f, unseen_seconds = 4, fade_seconds = .25f;
		struct result { vec origin{}; float yaw{}, opacity{}; };

		result update(vec eyes, float head_yaw, float seconds, vec focus, float limit, bool restart) noexcept
		{
			seconds = std::clamp(seconds, 0.f, .1f);
			const auto moved = spatial_math::sub(eyes, eyes_);
			const float distance = spatial_math::length(moved);
			eyes_ = eyes;
			// A mission change or a scripted cut leaves nothing to fade.
			if (restart || !(distance < 3))
			{
				speed_ = 0;
				place(head_yaw);
				opacity_ = 1;
				return state();
			}
			if (seconds > 0) speed_ += (distance / seconds - speed_) * (1 - std::exp(-seconds * 6));
			// In a vehicle or during a run, a fixed place would be left at once.
			// Travel along until the player slows down, then stay there.
			if (carried_)
			{
				origin_ = spatial_math::add(origin_, moved);
				slow_ = speed_ < .5f ? slow_ + seconds : 0;
				if (slow_ > .4f) carried_ = false;
			}
			const auto target = spatial_math::transform_point({origin_, yaw_left(yaw_ / degree)}, focus);
			const auto line = spatial_math::sub(target, eyes);
			const float off = std::abs(std::remainder(std::atan2(line[1], line[0]) - head_yaw, 360 * degree));
			const bool near_enough = spatial_math::length(line) < limit;
			lost_ = near_enough ? 0 : lost_ + seconds;
			unseen_ = off < field || spatial_math::length(line) < .5f ? 0 : unseen_ + seconds;
			if (lost_ > lost_seconds || unseen_ > unseen_seconds)
			{
				opacity_ -= seconds / fade_seconds;
				if (opacity_ <= 0) place(head_yaw);
			}
			else opacity_ += seconds / fade_seconds;
			opacity_ = std::clamp(opacity_, 0.f, 1.f);
			return state();
		}
	private:
		void place(float head_yaw) noexcept
		{
			origin_ = eyes_;
			yaw_ = head_yaw;
			opacity_ = lost_ = unseen_ = slow_ = 0;
			carried_ = speed_ > 1;
		}
		result state() const noexcept { return {origin_, yaw_, opacity_}; }
		vec eyes_{}, origin_{};
		float yaw_{}, opacity_{}, lost_{}, unseen_{}, slow_{}, speed_{};
		bool carried_{};
	};
}
