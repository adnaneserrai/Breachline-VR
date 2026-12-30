#include <std_include.hpp>
#include "launch_process.hpp"
#include "bridge_protocol.hpp"

namespace launcher_process
{
	namespace
	{
		void start_client(std::wstring command)
		{
			if (command.size() >= 32767) throw std::runtime_error("The startup command is too long.");
			STARTUPINFOW startup{};
			startup.cb = sizeof(startup);
			PROCESS_INFORMATION process{};
			const auto directory = std::filesystem::current_path().wstring();
			if (!CreateProcessW(executable_path().c_str(), command.data(), nullptr, nullptr, FALSE, 0,
				nullptr, directory.c_str(), &startup, &process)) throw std::runtime_error("Could not start the game process.");
			CloseHandle(process.hThread);
			CloseHandle(process.hProcess);
		}
	}

	std::filesystem::path executable_path()
	{
		// Read once: after an update this process runs from the renamed old file.
		static const auto result = []
		{
			std::wstring path(32768, L'\0');
			const auto size = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
			if (!size || size >= path.size()) throw std::runtime_error("Could not locate the launcher executable.");
			path.resize(size);
			return std::filesystem::path(path);
		}();
		return result;
	}

	void use_executable_directory()
	{
		std::filesystem::current_path(executable_path().parent_path());
	}

	void open_console()
	{
		if (!AllocConsole()) return;
		FILE* stream{};
		freopen_s(&stream, "CONOUT$", "w", stdout);
		freopen_s(&stream, "CONOUT$", "w", stderr);
	}

	void disable_link_spacewarp() noexcept
	{
		try
		{
			const auto script = executable_path().parent_path() / L"quest-link-asw-off.txt";
			std::error_code error;
			if (!std::filesystem::is_regular_file(script, error)) return;

			std::wstring base(32768, L'\0');
			const auto size = GetEnvironmentVariableW(L"OculusBase", base.data(), static_cast<DWORD>(base.size()));
			if (!size || size >= base.size()) return; // Meta Horizon Link is not installed.
			base.resize(size);
			const auto tool = std::filesystem::path(base) / L"Support/oculus-diagnostics/OculusDebugToolCLI.exe";
			if (!std::filesystem::is_regular_file(tool, error)) return;

			auto command = launcher_bridge::quote_argument(tool.wstring()) + L" -f "
				+ launcher_bridge::quote_argument(script.wstring());
			STARTUPINFOW startup{};
			startup.cb = sizeof(startup);
			PROCESS_INFORMATION process{};
			if (!CreateProcessW(tool.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
				nullptr, nullptr, &startup, &process)) return;
			CloseHandle(process.hThread);
			CloseHandle(process.hProcess);
		}
		catch (...) {} // An optional speed-up must never stop the game from starting.
	}

	void start_game(bool unlock_campaign)
	{
		auto command = launcher_bridge::quote_argument(executable_path().wstring());
		int count{};
		auto* arguments = CommandLineToArgvW(GetCommandLineW(), &count);
		if (!arguments) throw std::runtime_error("Could not read startup arguments.");
		const auto release = gsl::finally([&] { LocalFree(arguments); });
		for (int i = 1; i < count; ++i)
		{
			// This window owns the request; do not inherit a stale command-line value.
			if (_wcsicmp(arguments[i], L"-campaign-unlock") == 0)
			{
				if (i + 1 < count && arguments[i + 1][0] != L'-') ++i;
				continue;
			}
			command += L" " + launcher_bridge::quote_argument(arguments[i]);
		}
		command += L" -singleplayer -launcher-start";
		command += unlock_campaign ? L" -campaign-unlock 1" : L" -campaign-unlock 0";
		start_client(std::move(command));
	}

	void restart_launcher()
	{
		auto command = launcher_bridge::quote_argument(executable_path().wstring());
		int count{};
		auto* arguments = CommandLineToArgvW(GetCommandLineW(), &count);
		if (!arguments) throw std::runtime_error("Could not read startup arguments.");
		const auto release = gsl::finally([&] { LocalFree(arguments); });
		for (int i = 1; i < count; ++i) command += L" " + launcher_bridge::quote_argument(arguments[i]);
		start_client(std::move(command));
	}
}
