#include <std_include.hpp>
#include "launcher/launcher.hpp"
#include "launcher/vr_settings.hpp"
#include "launcher/launch_process.hpp"
#include "component/game_data.hpp"
#include "loader/loader.hpp"
#include "loader/binary_cache.hpp"
#include "loader/component_loader.hpp"
#include "loader/target_identity.hpp"
#include "game/build.hpp"
#include "game/game.hpp"

#include <utils/string.hpp>
#include <utils/flags.hpp>
#include <utils/hook_validation.hpp>
#include <utils/io.hpp>
#include <utils/properties.hpp>

#include <cstdint>
#include <string_view>

namespace
{

	DECLSPEC_NORETURN void WINAPI exit_hook(const int code)
	{
		// Normal game exit already retires components at Com_Quit_f, before native
		// graphics/driver teardown. Retain this idempotent fallback for startup
		// failures and direct ExitProcess paths that never enter the game loop.
		component_loader::pre_destroy();
		exit(code);
	}

	BOOL WINAPI system_parameters_info_a(const UINT uiAction, const UINT uiParam, const PVOID pvParam, const UINT fWinIni)
	{
		return SystemParametersInfoA(uiAction, uiParam, pvParam, fWinIni);
	}

	constexpr auto unsupported_version = "Unsupported Call of Duty: Modern Warfare 2 Campaign Remastered version";

	// Runs once, after the game has unpacked its code and before the first hook
	// that depends on it. Each block belongs to a different part of the image, and
	// most of them read the data section, so a build with other code or another
	// data layout stops here instead of crashing later.
	void verify_code()
	{
		if (target_identity::get().compatibility_probe_passed) return;

		struct block
		{
			std::uintptr_t address;
			std::array<std::uint8_t, 25> bytes;
			std::size_t size;
		};
		constexpr std::array blocks{
			block{0x1403D2FC0, {0x48,0x63,0xC1,0x48,0x69,0xC8,0x14,0x02,0,0,0x48,0x8D,0x05,0xEF,0xB3,0xC6,0x01,0x09,0x14,0x01,0xC3}, 21},
			block{0x1403C9D60, {0x48,0x63,0xC1,0x48,0x8D,0x0D,0x3A,0xEC,0xC6,0x01}, 10},
			block{0x140429CA0, {0x48,0x63,0x05,0xE9,0x59,0xF7,0x03,0x48,0x8D,0x15,0xE2,0x19,0xF7,0x03,0x48,0x89,0x0C,0xC2,0xFF,0x05,0xD8,0x59,0xF7,0x03,0xC3}, 25},
			block{0x1405A6DD0, {0x48,0x63,0xC1,0x48,0x8D,0x0D,0xA6,0xB2,0xB6,0x0A,0x0F,0xBF,0x0C,0x41,0x85,0xC9}, 16},
			block{0x14068305B, {0x48,0x8B,0x05,0xCE,0xCD,0x77,0x0C}, 7},
			block{0x14075D03B, {0x45,0x8B,0xD3,0x44,0x2B,0x15,0x3F,0xD3,0x7A,0x0E,0x41,0xFF,0xCA}, 13},
			block{0x14075E245, {0x44,0x8B,0xC1,0xB9,0x20,0,0,0,0x41,0xC1,0xE0,0x0C}, 12},
			block{0x14076E8F6, {0x48,0x8D,0x05,0x83,0xF2,0x7A,0x0E}, 7},
		};
		std::array<std::uint8_t, 25> mask{};
		mask.fill(0xFF);
		for (const auto& [address, bytes, size] : blocks)
			if (!utils::hook_validation::verify_masked_bytes(reinterpret_cast<const void*>(address), {bytes.data(), mask.data(), size}))
				throw std::runtime_error(unsupported_version);

		target_identity::mark_compatibility_probe_passed();
	}

	FARPROC WINAPI get_proc_address(const HMODULE hModule, const LPCSTR lpProcName)
	{
		if (reinterpret_cast<std::uintptr_t>(lpProcName) <= 0xFFFF)
		{
			return GetProcAddress(hModule, lpProcName);
		}

		const std::string_view proc_name{lpProcName};
		if (proc_name == "ExitProcess")
		{
			return reinterpret_cast<FARPROC>(exit_hook);
		}

		if (proc_name == "InitializeCriticalSectionEx")
		{
			try
			{
				verify_code();
				component_loader::post_unpack();
			}
			catch (const std::exception& e)
			{
				MessageBoxA(nullptr, e.what(), "ERROR", MB_ICONERROR);
				exit_hook(1);
			}
			catch (...)
			{
				MessageBoxA(nullptr, "Unknown exception during component post_unpack", "ERROR", MB_ICONERROR);
				exit_hook(1);
			}
		}

		return GetProcAddress(hModule, lpProcName);
	}

	launcher::mode detect_mode_from_arguments()
	{
		if (utils::flags::has_flag("singleplayer"))
		{
			return launcher::mode::singleplayer;
		}

		return launcher::mode::none;
	}

	FARPROC load_binary(const launcher::mode mode)
	{
		loader loader;
		utils::nt::library self;

		loader.set_import_resolver([self](const std::string& library, const std::string& function) -> void*
		{
			if (function == "ExitProcess")
			{
				return exit_hook;
			}
			else if (function == "SystemParametersInfoA")
			{
				return system_parameters_info_a;
			}
			else if (function == "GetProcAddress")
			{
				return get_proc_address;
			}

			return component_loader::load_import(library, function);
		});

		std::string binary = game_data::get_game_binary_path();
		auto data = binary_cache::read_original(binary);

		const auto build = game_build::identify(data);
		if (!build) throw std::runtime_error(unsupported_version);
		if (build->data_shift != game_build::data_shift())
			throw std::runtime_error("The game executable changed during startup. Please try again.");
		utils::hook_validation::data_shift.store(build->data_shift);

		target_identity::capture_original(binary, data);
		binary_cache::patch_aslr(data);
		const auto cached = binary_cache::prepare(utils::properties::get_appdata_path() / "bin/h2_sp64_bnet_ship.exe", data);
		binary = cached.path().generic_string();
		target_identity::capture_loaded(binary, data);

#ifdef INJECT_HOST_AS_LIB
		return loader.load_library(binary);
#else
		return loader.load(self, data);
#endif
	}

	void remove_crash_file()
	{
		utils::io::remove_file("__h2Exe");
	}

	void enable_dpi_awareness()
	{
		const utils::nt::library user32{"user32.dll"};
		const auto set_dpi = user32
			? user32.get_proc<BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT)>("SetProcessDpiAwarenessContext")
			: nullptr;

		if (set_dpi)
		{
			set_dpi(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
		}
	}

	void limit_parallel_dll_loading()
	{
		const utils::nt::library self;
		const auto registry_path = R"(Software\Microsoft\Windows NT\CurrentVersion\Image File Execution Options\)" + self.get_name();

		HKEY key = nullptr;
		if (RegCreateKeyA(HKEY_LOCAL_MACHINE, registry_path.data(), &key) == ERROR_SUCCESS)
		{
			RegCloseKey(key);
		}

		key = nullptr;
		if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, registry_path.data(), 0, KEY_ALL_ACCESS, &key) != ERROR_SUCCESS)
		{
			return;
		}

		DWORD value = 1;
		RegSetValueExA(key, "MaxLoaderThreads", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));

		RegCloseKey(key);
	}
}

int main()
{
	FARPROC entry_point;
	enable_dpi_awareness();

	// Keep WebView2 and the game loader in different processes. The launcher
	// path never starts game components, graphics hooks or tracking runtimes.
	if (detect_mode_from_arguments() == launcher::mode::none)
	{
		try
		{
			launcher_process::use_executable_directory();
			const launcher launcher;
			return launcher.run();
		}
		catch (const std::exception& error)
		{
			MessageBoxA(nullptr, error.what(), "Breachline", MB_ICONERROR);
			return 1;
		}
	}

	if (utils::flags::has_flag("console")) launcher_process::open_console();
	launcher_process::disable_link_spacewarp();

	limit_parallel_dll_loading();

	srand(uint32_t(time(nullptr)));
	remove_crash_file();

	{
		auto premature_shutdown = true;
		const auto _ = gsl::finally([&premature_shutdown]()
		{
			if (premature_shutdown)
			{
				component_loader::pre_destroy();
			}
		});

		try
		{
			if (!component_loader::post_start())
			{
				return 0;
			}

			auto mode = detect_mode_from_arguments();

			game::environment::set_mode(mode);
			launcher_vr_settings::initialize_startup_options(utils::flags::has_flag("launcher-start"));

			entry_point = load_binary(mode);
			if (!entry_point)
			{
				throw std::runtime_error("Unable to load binary into memory");
			}

			if (!component_loader::post_load())
			{
				return 0;
			}

			premature_shutdown = false;
		}
		catch (std::exception& e)
		{
			MessageBoxA(nullptr, e.what(), "ERROR", MB_ICONERROR);
			return 1;
		}
	}

	const auto shutdown = gsl::finally([]
	{
		component_loader::pre_destroy();
	});
	return static_cast<int>(entry_point());
}

int __stdcall WinMain(HINSTANCE, HINSTANCE, PSTR, int)
{
	return main();
}
