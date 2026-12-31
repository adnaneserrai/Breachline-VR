#pragma once
#include <json.hpp>
#include <utils/compression.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#ifdef _WIN32
#include <Windows.h>
#endif

// The parts of an update that need neither a window nor a network: choosing a
// release, opening its ZIP and exchanging the installed files.
namespace launcher_update
{
	using version = std::array<unsigned, 3>;
	using file_map = std::map<std::string, std::string>; // path in the ZIP, content

	inline constexpr std::string_view client_name = "breachline.exe";
	inline constexpr std::uint64_t max_package_bytes = 256ull * 1024 * 1024;
	inline constexpr std::uint64_t max_unpacked_bytes = 1024ull * 1024 * 1024;

	struct release
	{
		std::string name; // "1.2.3"
		std::string url;
		std::string sha256;
		std::uint64_t size{};
	};

	// Accepts "1.2.3" only. Anything else is never offered as an update.
	inline std::optional<version> parse_version(const std::string_view text)
	{
		version result{};
		const auto* at = text.data();
		const auto* const end = at + text.size();
		for (std::size_t i = 0; i < result.size(); ++i)
		{
			if (i && (at == end || *at++ != '.')) return {};
			const auto [next, error] = std::from_chars(at, end, result[i]);
			if (error != std::errc{}) return {};
			at = next;
		}
		return at == end ? std::optional(result) : std::nullopt;
	}

	// Reads GitHub's list of releases and returns the newest one above the
	// installed version. GitHub computes the SHA-256 when the ZIP is uploaded.
	inline std::optional<release> find_update(const std::string& releases, const std::string_view installed,
		const std::string_view repository_url)
	{
		const auto current = parse_version(installed);
		const auto list = nlohmann::json::parse(releases, nullptr, false);
		if (!current || !list.is_array()) return {};
		std::optional<release> best;
		auto best_version = *current;
		for (const auto& item : list)
		{
			if (!item.is_object() || item.value("draft", true)) continue;
			const auto tag = item.find("tag_name");
			const auto assets = item.find("assets");
			if (tag == item.end() || !tag->is_string() || assets == item.end() || !assets->is_array()) continue;
			const auto tag_name = tag->get<std::string>();
			if (!tag_name.starts_with('v')) continue;
			const auto name = tag_name.substr(1);
			const auto number = parse_version(name);
			if (!number || *number <= best_version) continue;
			const auto file = "Breachline-VR-" + name + ".zip";
			const auto url = std::string(repository_url) + "/releases/download/" + tag_name + "/" + file;
			for (const auto& asset : *assets)
			{
				if (!asset.is_object() || !asset.contains("name") || asset["name"] != file
					|| !asset.contains("browser_download_url") || asset["browser_download_url"] != url
					|| !asset.contains("size") || !asset["size"].is_number_unsigned()
					|| !asset.contains("digest") || !asset["digest"].is_string()) continue;
				constexpr std::string_view prefix = "sha256:";
				const auto digest = asset["digest"].get<std::string>();
				const auto size = asset["size"].get<std::uint64_t>();
				if (!digest.starts_with(prefix) || digest.size() != prefix.size() + 64 || !size || size > max_package_bytes) continue;
				best = release{name, url, digest.substr(prefix.size()), size};
				best_version = *number;
				break;
			}
		}
		return best;
	}

	// Only plain relative paths may leave the ZIP.
	inline bool safe_path(const std::string_view name)
	{
		if (name.empty() || name.size() > 200) return false;
		std::size_t start{};
		while (start <= name.size())
		{
			const auto end = (std::min)(name.find('/', start), name.size());
			const auto part = name.substr(start, end - start);
			if (part.empty() || part.front() == ' ' || part.back() == '.' || part.back() == ' ') return false;
			for (const auto c : part)
				if (c < 32 || c > 126 || std::string_view("<>:\"\\|?*").find(c) != std::string_view::npos) return false;
			start = end + 1;
		}
		return true;
	}

	inline file_map unpack(const std::string& zip)
	{
		const auto fail = [] { throw std::runtime_error("The update package is not a valid ZIP file."); };
		const auto number = [&](const std::size_t offset, const std::size_t bytes)
		{
			if (offset > zip.size() || bytes > zip.size() - offset) fail();
			std::uint32_t value{};
			for (std::size_t i = 0; i < bytes; ++i)
				value |= static_cast<std::uint32_t>(static_cast<std::uint8_t>(zip[offset + i])) << (8 * i);
			return value;
		};
		// The end record is last, followed only by an optional comment.
		constexpr std::size_t end_size = 22;
		if (zip.size() < end_size) fail();
		const auto end = zip.rfind(std::string_view("PK\x05\x06", 4), zip.size() - end_size);
		if (end == std::string::npos) fail();
		const auto count = number(end + 10, 2);
		std::size_t entry = number(end + 16, 4);

		file_map files;
		std::uint64_t total{};
		for (std::uint32_t i = 0; i < count; ++i)
		{
			if (number(entry, 4) != 0x02014B50) fail();
			const auto flags = number(entry + 8, 2);
			const auto method = number(entry + 10, 2);
			const auto packed = number(entry + 20, 4);
			const auto size = number(entry + 24, 4);
			const auto name_size = number(entry + 28, 2);
			const std::size_t local = number(entry + 42, 4);
			if (name_size > zip.size() - entry - 46) fail();
			auto name = zip.substr(entry + 46, name_size);
			entry += 46 + static_cast<std::size_t>(name_size) + number(entry + 30, 2) + number(entry + 32, 2);
			if (name.ends_with('/') && !size) continue;
			total += size;
			if (flags & 1 || !safe_path(name) || total > max_unpacked_bytes || number(local, 4) != 0x04034B50) fail();
			const auto data = local + 30 + number(local + 26, 2) + number(local + 28, 2);
			if (data > zip.size() || packed > zip.size() - data) fail();
			auto content = zip.substr(data, packed);
			if (method == 8 && size) content = utils::compression::zlib::inflate_raw(content, size);
			else if (method != 0 && size) fail();
			if (!size) content.clear();
			if (content.size() != size || !files.emplace(std::move(name), std::move(content)).second) fail();
		}
		const auto client = files.find(std::string(client_name));
		if (client == files.end() || !client->second.starts_with("MZ")) fail();
		return files;
	}

	// Everything happens inside this folder, beside the game, so that the final
	// step only renames files on the same disk. Windows allows renaming the EXE
	// that is running, but not replacing it.
	//   new/      the files of the update, before they move into place
	//   old/      the files they replace
	//   created   the paths that did not exist before the exchange
	//   done      written once every file is in place
	inline std::filesystem::path work_folder(const std::filesystem::path& root) { return root / "breachline-update"; }

	inline void move_file(const std::filesystem::path& from, const std::filesystem::path& to)
	{
		std::filesystem::create_directories(to.parent_path());
#ifdef _WIN32
		if (!MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH))
			throw std::filesystem::filesystem_error("Could not move update file", from, to,
				std::error_code(GetLastError(), std::system_category()));
#else
		std::filesystem::rename(from, to);
#endif
	}

	inline void roll_back(const std::filesystem::path& root)
	{
		namespace fs = std::filesystem;
		const auto work = work_folder(root);
		if (fs::exists(work / "created"))
		{
			std::ifstream journal(work / "created", std::ios::binary);
			const auto created = nlohmann::json::parse(journal).get<std::vector<std::string>>();
			for (const auto& name : created)
			{
				if (!safe_path(name)) throw std::runtime_error("Invalid path in the update record.");
				const auto staged = work / "new" / name;
				// A file still in staging was never installed or was already rolled back.
				if (!fs::exists(staged) && fs::is_regular_file(fs::symlink_status(root / name)))
					move_file(root / name, staged);
			}
		}
		if (!fs::exists(work / "old")) return;
		std::vector<fs::path> saved;
		for (const auto& item : fs::recursive_directory_iterator(work / "old"))
			if (item.is_symlink() || item.is_regular_file()) saved.push_back(item.path().lexically_relative(work / "old"));
		for (const auto& name : saved)
		{
			if (fs::exists(fs::symlink_status(root / name))) move_file(root / name, work / "failed" / name);
			move_file(work / "old" / name, root / name);
		}
	}

	// Removes what an earlier update left behind, and first undoes one that was
	// interrupted. Returns false while the previous EXE is still closing.
	inline bool clean(const std::filesystem::path& root)
	{
		namespace fs = std::filesystem;
		const auto work = work_folder(root);
		std::error_code error;
		if (!fs::exists(work)) return true;
		if (!fs::exists(work / "done")) roll_back(root);
		// Keep staging intact until the rollback record is gone.
		fs::remove(work / "created", error);
		if (error) return false;
		// The marker goes last: without it, the old files would come back.
		for (const auto* name : {"new", "failed", "old"})
		{
			fs::remove_all(work / name, error);
			if (fs::exists(work / name)) return false;
		}
		fs::remove_all(work, error);
		return !fs::exists(work);
	}

	inline bool same_content(const std::filesystem::path& path, const std::string& expected)
	{
		std::error_code error;
		if (std::filesystem::file_size(path, error) != expected.size() || error) return false;
		std::ifstream stream(path, std::ios::binary);
		std::string data(expected.size(), '\0');
		return (data.empty() || stream.read(data.data(), static_cast<std::streamsize>(data.size()))) && data == expected;
	}

	inline void write_file(const std::filesystem::path& path, const std::string& data)
	{
		std::filesystem::create_directories(path.parent_path());
		std::ofstream stream(path, std::ios::binary | std::ios::trunc);
		stream.write(data.data(), static_cast<std::streamsize>(data.size()));
		stream.close();
		const auto fail = [&] { throw std::runtime_error("Could not write " + path.filename().string()); };
		if (!stream || !same_content(path, data)) fail();
#ifdef _WIN32
		const auto handle = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (handle == INVALID_HANDLE_VALUE) fail();
		const auto flushed = FlushFileBuffers(handle);
		const auto closed = CloseHandle(handle);
		if (!flushed || !closed) fail();
#endif
	}

	inline bool begin_apply(const std::atomic_bool& cancelled, std::atomic_bool& applying)
	{
		if (cancelled.load()) return false;
		applying.store(true);
		return true;
	}

	// Puts the files in place, or throws and leaves the installed version as it was.
	inline void install(const std::filesystem::path& root, const file_map& files)
	{
		namespace fs = std::filesystem;
		const auto work = work_folder(root);
		if (!clean(root)) throw std::runtime_error("The previous update is still in use.");

		std::vector<std::string> changed;
		for (const auto& [name, data] : files)
		{
			// Players delete this file to keep their own Quest Link settings.
			if (name == "quest-link-asw-off.txt" && !fs::exists(root / name)) continue;
			if (name != client_name && !same_content(root / name, data)) changed.push_back(name);
		}
		changed.emplace_back(client_name); // Last, once everything it needs is there.
		try
		{
			std::vector<std::string> created;
			for (const auto& name : changed)
			{
				write_file(work / "new" / name, files.at(name));
				if (!fs::exists(fs::symlink_status(root / name))) created.push_back(name);
			}
			write_file(work / "created.tmp", nlohmann::json(created).dump());
			move_file(work / "created.tmp", work / "created");
			for (const auto& name : changed)
			{
				if (fs::is_directory(root / name)) throw std::runtime_error("A folder has the name of an update file.");
				if (fs::exists(fs::symlink_status(root / name))) move_file(root / name, work / "old" / name);
				move_file(work / "new" / name, root / name);
			}
			write_file(work / "done.tmp", "1");
			move_file(work / "done.tmp", work / "done");
		}
		catch (...)
		{
			std::error_code error;
			fs::remove(work / "done", error);
			(void)clean(root);
			throw;
		}
	}
}
