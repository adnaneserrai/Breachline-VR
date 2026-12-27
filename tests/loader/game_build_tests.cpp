#include "game/build.hpp"
#include <utils/hook_validation.hpp>

#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
	void require(const bool condition, const char* message)
	{
		if (!condition) throw std::runtime_error(message);
	}

	struct section { const char* name; std::uint32_t size, address; };

	std::string image(const std::uint32_t timestamp, const std::vector<section>& sections)
	{
		std::string bytes(0x400, '\0');
		const auto put = [&](const std::size_t at, const auto value) { std::memcpy(bytes.data() + at, &value, sizeof(value)); };
		put(0, std::uint16_t{0x5A4D});
		put(0x3C, std::uint32_t{0x80});
		put(0x80, std::uint32_t{0x4550});
		put(0x84, std::uint16_t{0x8664});
		put(0x86, static_cast<std::uint16_t>(sections.size()));
		put(0x88, timestamp);
		put(0x94, std::uint16_t{0xF0});
		put(0x98, std::uint16_t{0x20B});
		put(0xB0, std::uint64_t{game_build::image_base});
		for (std::size_t i = 0; i < sections.size(); ++i)
		{
			const auto at = 0x98 + 0xF0 + i * 40;
			std::memcpy(bytes.data() + at, sections[i].name, std::strlen(sections[i].name));
			put(at + 8, sections[i].size);
			put(at + 12, sections[i].address);
		}
		return bytes;
	}

	void identity_checks()
	{
		const std::vector<section> moved{{".text", 0x90E600, 0x1000}, {".rdata", 0x2CB800, 0x91C000}, {".data", 0x1107A898, 0xBE9000}};
		require(game_build::identify(image(0x5EAB60CD, {}))->data_shift == 0, "reference build");
		const auto usual = game_build::identify(image(0x6023ED08, {}));
		require(usual && usual->listed && usual->data_shift == 0x1000, "listed build with moved data");
		const auto other = game_build::identify(image(1, moved));
		require(other && !other->listed && other->data_shift == 0x2000, "unlisted build uses its section table");
		require(!game_build::identify(image(1, {{".text", 0x1000, 0x1000}, {".data", 0x1000, 0xBE9000}})), "small program rejected");
		require(!game_build::identify(image(1, {{".text", 0x90E600, 0x1000}, {".data", 0x1000, 0x2BE9000}})), "distant data rejected");
		require(!game_build::identify(image(1, {{".text", 0x90E600, 0x1000}})), "missing data rejected");
		require(!game_build::identify(std::string{"MZ"}), "truncated file rejected");
		auto broken = image(0x5EAB60CD, {});
		broken[0x80] = 'X';
		require(!game_build::identify(broken), "invalid signature rejected");
	}

	void address_checks()
	{
		game_build::detail::data_shift = 0x1000;
		require(game_build::data(0x14075E245) == 0x14075E245, "code address unchanged");
		require(game_build::data(0x140BE6FFF) == 0x140BE6FFF, "read-only address unchanged");
		require(game_build::data(0x140BE7000) == 0x140BE8000, "first data address moved");
		require(game_build::data(0x151BACFD8) == 0x151BADFD8, "last data addresses moved");
		game_build::detail::data_shift = 0;
		require(game_build::data(0x151BACFD8) == 0x151BACFD8, "reference build keeps its addresses");
	}

	void signature_checks()
	{
		using utils::hook_validation::first_difference;
		const auto differs = [](std::vector<std::uint8_t> actual, std::vector<std::uint8_t> expected, std::int64_t shift,
			std::vector<std::uint8_t> mask = {})
		{
			return first_difference(actual.data(), expected.data(), mask.empty() ? nullptr : mask.data(), expected.size(), shift) !=
				expected.size();
		};
		// lea rax, [rip + data] in the 2021 and 2020 builds.
		const std::vector<std::uint8_t> newer{0x48,0x8D,0x05,0x83,0x02,0x7B,0x0E}, older{0x48,0x8D,0x05,0x83,0xF2,0x7A,0x0E};
		require(!differs(older, older, 0) && !differs(older, older, 0x1000), "identical code");
		require(!differs(newer, older, 0x1000), "moved operand with a carry");
		require(!differs(older, newer, -0x1000), "operand moved down");
		require(differs(newer, older, 0), "reference build stays exact");
		require(differs(newer, older, 0x2000), "wrong shift");
		require(!differs({0x48,0x8D,0x05,0x83,0x02,0x7B}, {0x48,0x8D,0x05,0x83,0xF2,0x7A}, 0x1000), "signature ends inside the operand");
		require(differs({0xF2}, {0xE2}, 0x1000), "single changed byte");
		require(differs({0x49,0x8D,0x05,0x83,0x02,0x7B,0x0E}, older, 0x1000), "other instruction");
		require(differs({0x48,0x8D,0x05,0x83,0x02,0x7B,0x0F}, older, 0x1000), "other operand");
		require(differs(newer, older, 0x1000, {0xFF,0xFF,0xFF,0,0xFF,0xFF,0xFF}), "partly masked operand is not relocated");
		require(!differs({0x05,0x10,0x20,0,0,0x05,0x10,0x20,0,0}, {0x05,0x10,0x10,0,0,0x05,0x10,0x10,0,0}, 0x1000), "two operands");
	}
}

int main()
{
	try
	{
		identity_checks();
		address_checks();
		signature_checks();
		std::cout << "game build tests passed\n";
		return 0;
	}
	catch (const std::exception& error)
	{
		std::cerr << error.what() << '\n';
		return 1;
	}
}
