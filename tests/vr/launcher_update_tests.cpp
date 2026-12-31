#include "launcher/update_package.hpp"

#include <cstdlib>
#include <iostream>
#ifdef _WIN32
#include <Windows.h>
#endif

namespace fs = std::filesystem;
using namespace launcher_update;

namespace
{
	constexpr std::string_view repository = "https://example.invalid/mod";

	void require(const bool condition, const char* message)
	{
		if (!condition) throw std::runtime_error(message);
	}

	template <typename F>
	bool throws(F&& function)
	{
		try { function(); }
		catch (const std::exception&) { return true; }
		return false;
	}

	std::string read(const fs::path& path)
	{
		std::ifstream stream(path, std::ios::binary);
		return {std::istreambuf_iterator<char>(stream), {}};
	}

	struct temporary_folder
	{
		fs::path path = fs::temp_directory_path() / ("breachline-update-tests-" + std::to_string(std::rand()));
		temporary_folder() { fs::remove_all(path); fs::create_directories(path); }
		~temporary_folder() { std::error_code error; fs::remove_all(path, error); }
	};

	nlohmann::json published(const std::string& version)
	{
		const auto file = "Breachline-VR-" + version + ".zip";
		return {{"tag_name", "v" + version}, {"draft", false}, {"prerelease", true}, {"assets", nlohmann::json::array({{
			{"name", file}, {"size", 1000}, {"digest", "sha256:" + std::string(64, 'a')},
			{"browser_download_url", std::string(repository) + "/releases/download/v" + version + "/" + file}}})}};
	}

	std::string package(const file_map& files, const fs::path& folder)
	{
		utils::compression::zip::archive archive;
		for (const auto& [name, data] : files) archive.add(name, data);
		require(archive.write_file(folder / "package.zip"), "The test package is written");
		return read(folder / "package.zip");
	}

	void test_versions()
	{
		require(parse_version("1.2.3") == version{1, 2, 3}, "A version has three numbers");
		for (const auto* text : {"", "1", "1.2", "1.2.3.4", "v1.2.3", "1.2.3-beta", "1.2.", "-1.2.3", "1.2.99999999999"})
			require(!parse_version(text), "Any other version is refused");
	}

	void test_release_choice()
	{
		const auto list = nlohmann::json::array({published("1.2.0"), published("1.10.0"), published("1.9.0"), published("1.0.0")});
		const auto found = find_update(list.dump(), "1.1.0", repository);
		require(found && found->name == "1.10.0" && found->size == 1000 && found->sha256 == std::string(64, 'a'),
			"The newest release is offered, by number and not by spelling");
		require(!find_update(list.dump(), "1.10.0", repository), "The installed version is not an update");
		require(!find_update(list.dump(), "2.0.0", repository), "An older version is not an update");
		require(!find_update(list.dump(), "unknown", repository), "A build without a version is left alone");

		auto item = published("1.2.0");
		const auto refused = [&] { return !find_update(nlohmann::json::array({item}).dump(), "1.1.0", repository); };
		require(!refused(), "The sample release is valid");
		item["draft"] = true;
		require(refused(), "A draft is not offered");
		item = published("1.2.0"); item["assets"][0]["browser_download_url"] = "https://elsewhere.invalid/mod.zip";
		require(refused(), "Another address is refused");
		item = published("1.2.0"); item["assets"][0].erase("digest");
		require(refused(), "A file without a hash is refused");
		item = published("1.2.0"); item["assets"] = nlohmann::json::array();
		require(refused(), "A release without its ZIP is not offered");
		for (const auto* text : {"", "{", "[]", "[1]", R"({"message":"API rate limit exceeded"})"})
			require(!find_update(text, "1.1.0", repository), "Another answer means no update");
	}

	void test_package()
	{
		for (const auto* name : {"breachline.exe", "h2-mod/scripts/a b.gsc", "vr_input/actions.json"})
			require(safe_path(name), "Ordinary names are accepted");
		for (const auto* name : {"", "../a", "a/../b", "/a", "a//b", "C:/a", "a\\b", "a.", "a/ b", "a\nb", "a:b"})
			require(!safe_path(name), "A path cannot leave the game folder");

		const temporary_folder folder;
		const file_map files{{"breachline.exe", "MZ" + std::string(100000, 'x')}, {"h2-mod/a.lua", "print(1)"}, {"empty.txt", ""}};
		const auto zip = package(files, folder.path);
		require(unpack(zip) == files, "Every file is read back");
		require(throws([&] { (void)unpack(zip.substr(0, zip.size() / 2)); }), "A cut package is refused");
		require(throws([] { (void)unpack("not a ZIP, but long enough to hold an end record"); }), "Another file is refused");
		require(throws([&] { (void)unpack(package({{"readme.txt", "MZ"}}, folder.path)); }), "A package without the client is refused");
		require(throws([&] { (void)unpack(package({{"breachline.exe", "MZ"}, {"../a.txt", "a"}}, folder.path)); }),
			"A package that leaves its folder is refused");
	}

	void test_cancel_before_apply()
	{
		const temporary_folder folder;
		const auto client = folder.path / "breachline.exe";
		write_file(client, "MZ old");
		std::atomic_bool cancelled{false};
		std::atomic_bool applying{false};
		const file_map files{{"breachline.exe", "MZ new"}};
		cancelled.store(true);
		if (begin_apply(cancelled, applying)) install(folder.path, files);
		require(!applying.load() && read(client) == "MZ old" && !fs::exists(work_folder(folder.path)),
			"Cancellation after unpacking leaves the installed version");
		cancelled.store(false);
		require(begin_apply(cancelled, applying) && applying.load(), "An uncancelled update can apply");
	}

	void test_installation()
	{
		const temporary_folder folder;
		const auto& root = folder.path;
		write_file(root / "breachline.exe", "MZ old");
		write_file(root / "h2-mod/a.lua", "old");
		write_file(root / "players2/save", "save");
		const file_map files{{"breachline.exe", "MZ new"}, {"h2-mod/a.lua", "new"}, {"h2-mod/deep/b.lua", "added"},
			{"quest-link-asw-off.txt", "off"}};
		install(root, files);
		require(read(root / "breachline.exe") == "MZ new" && read(root / "h2-mod/a.lua") == "new"
			&& read(root / "h2-mod/deep/b.lua") == "added", "The new files are in place");
		require(read(root / "players2/save") == "save", "Saves are not touched");
		require(!fs::exists(root / "quest-link-asw-off.txt"), "A file the player removed stays away");
		require(clean(root) && !fs::exists(work_folder(root)), "The next start removes the old files");
		require(read(root / "breachline.exe") == "MZ new", "The new version stays after the clean-up");

		// A folder in the way of the last script makes the exchange fail.
		fs::create_directories(root / "z.lua/folder");
		auto blocked = files;
		blocked["breachline.exe"] = "MZ newer";
		blocked["h2-mod/a.lua"] = "newer";
		blocked["h2-mod/deep/c.lua"] = "added before failure";
		blocked["z.lua/folder"] = "file";
		require(throws([&] { install(root, blocked); }), "A blocked file stops the update");
		require(read(root / "breachline.exe") == "MZ new" && read(root / "h2-mod/a.lua") == "new",
			"A failed update leaves the installed version");
		require(!fs::exists(root / "h2-mod/deep/c.lua") && read(root / "h2-mod/deep/b.lua") == "added",
			"A failed update removes only its new file");
		require(!fs::exists(work_folder(root)), "A failed update leaves no files behind");

		// The computer stopped between two files.
		move_file(root / "h2-mod/a.lua", work_folder(root) / "old/h2-mod/a.lua");
		write_file(root / "h2-mod/a.lua", "half");
		require(clean(root) && read(root / "h2-mod/a.lua") == "new", "An interrupted update is undone");
	}

	void test_interrupted_additions()
	{
		const temporary_folder folder;
		const auto& root = folder.path;
		const auto work = work_folder(root);
		write_file(work / "new/added.txt", "added");
		write_file(work / "new/pending.txt", "pending");
		write_file(work / "created", R"(["added.txt","pending.txt"])");
		move_file(work / "new/added.txt", root / "added.txt");
		write_file(root / "pending.txt", "user file");
		require(clean(root) && !fs::exists(root / "added.txt") && read(root / "pending.txt") == "user file",
			"Recovery removes the installed addition and preserves a file the update never moved");
	}

#ifdef _WIN32
	std::wstring own_path()
	{
		std::wstring path(32768, L'\0');
		path.resize(GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size())));
		return path;
	}

	DWORD start(const fs::path& client, const wchar_t* argument)
	{
		auto command = L"\"" + client.wstring() + L"\" " + argument;
		STARTUPINFOW startup{};
		startup.cb = sizeof(startup);
		PROCESS_INFORMATION process{};
		require(CreateProcessW(client.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process),
			"The client starts");
		WaitForSingleObject(process.hProcess, 60000);
		DWORD code = STILL_ACTIVE;
		GetExitCodeProcess(process.hProcess, &code);
		CloseHandle(process.hThread);
		CloseHandle(process.hProcess);
		return code;
	}

	// A running EXE replaces itself, as the launcher does, then starts the new one.
	void test_running_client()
	{
		const temporary_folder folder;
		const auto client = folder.path / "breachline.exe";
		fs::copy_file(own_path(), client);
		require(start(client, L"-replace-self") == 0, "A running client updates itself and starts the new version");
		require(read(client).ends_with("new version"), "The new client is in place");
		require(clean(folder.path) && !fs::exists(work_folder(folder.path)), "The old client is removed once it has closed");
	}

	int replace_self()
	{
		const fs::path client = own_path();
		install(client.parent_path(), {{"breachline.exe", read(client) + "new version"}});
		require(!clean(client.parent_path()) && read(client).ends_with("new version"), "The old client stays until it closes");
		return start(client, L"-new-version") == 7 ? 0 : 1;
	}
#endif
}

int main(const int argc, char** argv)
{
	try
	{
#ifdef _WIN32
		if (argc == 2 && std::string_view(argv[1]) == "-replace-self") return replace_self();
		if (argc == 2 && std::string_view(argv[1]) == "-new-version") return read(own_path()).ends_with("new version") ? 7 : 1;
#endif
		if (argc == 3) // Optional: the answer of GitHub and a published ZIP.
		{
			const auto found = find_update(read(argv[1]), "1.0.0", "https://github.com/adnaneserrai/Breachline-VR");
			require(found.has_value(), "The published release is found");
			std::cout << found->name << ' ' << found->sha256 << ' ' << unpack(read(argv[2])).size() << " files\n";
		}
		test_versions();
		test_release_choice();
		test_package();
		test_cancel_before_apply();
		test_installation();
		test_interrupted_additions();
#ifdef _WIN32
		test_running_client();
#endif
		std::cout << "Launcher update tests passed\n";
		return 0;
	}
	catch (const std::exception& error)
	{
		std::cerr << error.what() << '\n';
		return 1;
	}
}
