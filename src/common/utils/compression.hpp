#pragma once

#include <string>
#include <unordered_map>
#include <filesystem>

#define CHUNK 16384u

namespace utils::compression
{
	namespace zlib
	{
		std::string compress(const std::string& data);
		std::string decompress(const std::string& data);
		// Raw deflate data, as stored in ZIP archives. Empty unless the result has
		// exactly the expected size.
		std::string inflate_raw(const std::string& data, std::size_t expected_size);
	}

	namespace zip
	{
		class archive
		{
		public:
			void add(std::string filename, std::string data);
			bool write(const std::string& filename, const std::string& comment = {});
			bool write_file(const std::filesystem::path& filename, const std::string& comment = {});

		private:
			std::unordered_map<std::string, std::string> files_;
		};
	}
};
