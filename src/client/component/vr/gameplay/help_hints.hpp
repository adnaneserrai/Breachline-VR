#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include "component/game_text.hpp"

// Short instructions for gestures that the native game never explains. The
// policy is engine independent; help_hints.cpp supplies the state and draws.
namespace vr::gameplay::help_hints
{
	enum class hint { none, climb, leap, reload };
	enum class scene { none, turret, crawl, draw_back, lock_on, count };

	struct sample
	{
		std::uint64_t now_ms{};
		bool climbing{}; // Ice climb, including the scripted swing before it.
		unsigned latched{}; // Bit per hand whose pick holds the ice.
		bool empty{}; // Held weapon needs a reload, and the reserve has rounds.
		std::uint64_t weapon{}; // The empty weapon, otherwise a loaded one.
		bool gap{}; // Waiting for the running jump after the first ice wall.
		bool lesson{}; // Training camp: teach the reload instead of waiting for trouble.
	};

	class policy
	{
	public:
		// Enough correct gestures to show that the instruction is understood.
		static constexpr int climb_steps = 4, reloads = 3, lesson_reloads = 2;
		static constexpr std::uint64_t reload_delay_ms = 3000, reload_visible_ms = 12000;
		static constexpr std::uint64_t lesson_delay_ms = 300, lesson_visible_ms = 30000, lesson_rest_ms = 15000;
		// Long enough to read, then a rest: the player also walks and talks here.
		static constexpr std::uint64_t gap_delay_ms = 2000, gap_visible_ms = 12000, gap_rest_ms = 8000;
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
			gap_waited_ = value.gap ? gap_waited_ + step : 0;
			if (value.gap)
			{
				empty_ = false;
				return gap_waited_ >= gap_delay_ms &&
					(gap_waited_ - gap_delay_ms) % (gap_visible_ms + gap_rest_ms) < gap_visible_ms ? hint::leap : hint::none;
			}

			// Changing to another weapon is not a reload.
			if (!value.empty && empty_ && value.weapon == weapon_ && loaded_ < reloads) ++loaded_;
			waited_ = value.empty && empty_ && value.weapon == weapon_ ? waited_ + step : 0;
			empty_ = value.empty;
			weapon_ = value.weapon;
			// The lesson returns until the weapon is loaded, but leaves room for the
			// other instructions of the camp.
			if (value.lesson)
				return empty_ && loaded_ < lesson_reloads && waited_ >= lesson_delay_ms &&
					(waited_ - lesson_delay_ms) % (lesson_visible_ms + lesson_rest_ms) < lesson_visible_ms ? hint::reload : hint::none;
			return empty_ && loaded_ < reloads && waited_ >= reload_delay_ms &&
				waited_ < reload_delay_ms + reload_visible_ms ? hint::reload : hint::none;
		}

	private:
		bool climbing_{}, empty_{};
		unsigned latched_{};
		int steps_{}, loaded_{};
		std::uint64_t last_ms_{}, waited_{}, gap_waited_{}, weapon_{};
	};

	// Scenes with their own controls. Each is explained until the player has done
	// it for a moment, and only a few times.
	class scene_policy
	{
	public:
		static constexpr std::uint64_t delay_ms = 1200, visible_ms = 14000, rest_ms = 6000, learned_ms = 2500;
		static constexpr int shows = 3;

		scene update(scene now, bool acting, std::uint64_t now_ms) noexcept
		{
			const auto step = now_ms > last_ms_ ? std::min(now_ms - last_ms_, policy::longest_step_ms) : 0;
			last_ms_ = now_ms;
			if (now != current_)
			{
				current_ = now;
				waited_ = 0;
				visible_ = false;
			}
			if (now == scene::none) return scene::none;
			auto& entry = known_[std::size_t(now)];
			if (acting) entry.done += step;
			waited_ += step;
			const bool wanted = entry.done < learned_ms && waited_ >= delay_ms &&
				(waited_ - delay_ms) % (visible_ms + rest_ms) < visible_ms;
			if (wanted && !visible_)
			{
				if (entry.shown >= shows) return scene::none;
				++entry.shown;
			}
			visible_ = wanted;
			return wanted ? now : scene::none;
		}

	private:
		struct entry { std::uint64_t done{}; int shown{}; };
		std::array<entry, std::size_t(scene::count)> known_{};
		scene current_{};
		bool visible_{};
		std::uint64_t last_ms_{}, waited_{};
	};

	// In the training camp, a third of the magazine fired is reason enough to
	// practise. The player rarely empties one there.
	constexpr bool needs_reload(int loaded, int capacity, int reserve, bool lesson) noexcept
	{
		return reserve > 0 && (loaded == 0 || (lesson && loaded > 0 && capacity >= 6 && loaded * 3 <= capacity * 2));
	}
	// Two complete instructions, one under the other.
	inline game_text::runs stacked(game_text::runs first, const game_text::runs& second)
	{
		first.push_back({"\n", false});
		first.insert(first.end(), second.begin(), second.end());
		return first;
	}
	// Some instructions of the campaign are one long line. Break it between words,
	// or between characters where the language writes without spaces.
	template <class Measure>
	std::vector<game_text::runs> wrapped(const game_text::runs& line, float limit, Measure&& width)
	{
		const auto length = [](unsigned char lead) -> std::size_t { return lead < 0x80 ? 1 : lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : 4; };
		const auto ideograph = [](std::string_view text) { return static_cast<unsigned char>(text[0]) >= 0xe3; };
		// Closing punctuation stays with the character before it.
		const auto closing = [](std::string_view text)
		{
			for (const std::string_view mark : {"\xe3\x80\x81", "\xe3\x80\x82", "\xef\xbc\x8c", "\xef\xbc\x9b", "\xef\xbc\x9f", "\xef\xbc\x81", "\xe3\x83\xbc"})
				if (text == mark) return true;
			return false;
		};
		std::vector<game_text::runs> out(1);
		std::string row; // The text of the last row, for its width.
		game_text::runs word;
		std::string word_text;
		const auto add = [](game_text::runs& to, std::string_view text, bool emphasized)
		{
			if (!to.empty() && to.back().emphasized == emphasized) to.back().value += text;
			else to.push_back({std::string(text), emphasized});
		};
		const auto flush = [&]
		{
			if (word_text.empty()) return;
			if (!row.empty() && width(row + word_text) > limit)
			{
				out.emplace_back();
				row.clear();
			}
			for (const auto& run : word)
			{
				std::string_view text = run.value;
				if (row.empty()) while (!text.empty() && text[0] == ' ') text.remove_prefix(1);
				if (text.empty()) continue;
				add(out.back(), text, run.emphasized);
				row += text;
			}
			word.clear();
			word_text.clear();
		};
		for (const auto& run : line)
			for (std::size_t i = 0; i < run.value.size();)
			{
				const auto text = std::string_view(run.value).substr(i, length(static_cast<unsigned char>(run.value[i])));
				if (text == " " || (ideograph(text) && !closing(text))) flush();
				add(word, text, run.emphasized);
				word_text += text;
				i += text.size();
			}
		flush();
		return out;
	}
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
