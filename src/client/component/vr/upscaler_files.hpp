#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>

// DLSS and FSR run from files that NVIDIA and AMD publish and sign. This project
// ships none of them: the launcher downloads them from the vendor when the
// player asks for it, and checks every file against the values below.
namespace vr::upscaler_files
{
	struct file
	{
		const wchar_t* name;
		const char* url;
		std::uint64_t offset;  // start of the compressed data inside an archive
		std::uint64_t packed;  // compressed size, or 0 when the URL is the file itself
		std::uint64_t size;
		const char* sha256;
	};

	struct package
	{
		std::string_view id;
		const wchar_t* folder;
		const char* licence_url;
		std::span<const file> files;

		[[nodiscard]] constexpr std::uint64_t download_size() const noexcept
		{
			std::uint64_t total{};
			for (const auto& item : files) total += item.packed ? item.packed : item.size;
			return total;
		}
	};

	// The official archive is 276 MB, so only the needed entries are requested.
	inline constexpr auto streamline =
		"https://github.com/NVIDIA-RTX/Streamline/releases/download/v2.14.16/streamline-sdk-v2.14.16.zip";
	inline constexpr std::array dlss_files{
		file{L"nvngx_dlss.license.txt", streamline, 33402420, 9256, 26727,
			"3027f23ca5a46dd9cb8183fbd522983a86f64d7daac5982912bf9f214671f294"},
		file{L"nvngx_dlss.dll", streamline, 2278997, 31123363, 58956912,
			"d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e"},
		file{L"sl.common.dll", streamline, 58724780, 390611, 843904,
			"38eea3b4209afc455636ea372b5933d65fcc13becec6c84d101dcfc4d8648f75"},
		file{L"sl.dlss.dll", streamline, 59951381, 194963, 422016,
			"18871eea87c90345da97d8109faa81ea7d5840e8d99b51b55b0e46cfa177f84e"},
		file{L"sl.interposer.dll", streamline, 60146399, 284521, 652928,
			"b1d7395aebd7b9722841d64dcf7433680020b6a8e421f851c16d5ba0c2182edf"}};

	inline constexpr std::array fsr_files{
		file{L"license.md",
			"https://raw.githubusercontent.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/v2.4.0/docs/license.md",
			0, 0, 65681, "410f9c138e766e846acf2dc93db768198def0293a017d7e3296815b451688dbe"},
		file{L"amd_fidelityfx_upscaler_dx12.dll",
			"https://raw.githubusercontent.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/v2.4.0/Kits/FidelityFX/signedbin/amd_fidelityfx_upscaler_dx12.dll",
			0, 0, 57664272, "aad4fccccb29084a655f9a4f9f613bd22c8c03fb4a0f8840148cc6543b4ccace"},
		file{L"amd_fidelityfx_loader_dx12.dll",
			"https://raw.githubusercontent.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/v2.4.0/Kits/FidelityFX/signedbin/amd_fidelityfx_loader_dx12.dll",
			0, 0, 39184, "e2191d3c0828be45eb8affd4e3ec0378f2293adc345b772a7170edcf3b021ecb"}};

	inline constexpr package dlss{"dlss", L"dlss",
		"https://github.com/NVIDIA-RTX/Streamline/blob/v2.14.16/external/ngx-sdk/license.txt", dlss_files};
	inline constexpr package fsr{"fsr", L"fsr",
		"https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/blob/v2.4.0/docs/license.md", fsr_files};

	// Streamline 2.14 asks for this NVIDIA driver, 512.15, or a newer one.
	inline constexpr std::uint32_t dlss_driver = 51215;
	// Windows reports 512.15 as 30.0.15.1215: the last five digits are the driver.
	[[nodiscard]] constexpr std::uint32_t nvidia_driver(const std::uint64_t version) noexcept
	{
		return static_cast<std::uint32_t>(version >> 16 & 0xFFFF) % 10 * 10000 +
			static_cast<std::uint32_t>(version & 0xFFFF) % 10000;
	}
	static_assert(nvidia_driver(30ull << 48 | 15ull << 16 | 1215) == 51215);
	static_assert(nvidia_driver(32ull << 48 | 15ull << 16 | 6094) == 56094);

	// Empty when the program folder cannot be read.
	inline std::filesystem::path folder(const package& item)
	{
		std::wstring path(32768, L'\0');
		const auto length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
		if (!length || length >= path.size()) return {};
		path.resize(length);
		return std::filesystem::path(path).parent_path() / L"h2-mod" / item.folder;
	}

	// Sizes only. The content was checked when the files were written.
	inline bool installed(const package& item)
	{
		const auto root = folder(item);
		if (root.empty()) return false;
		for (const auto& entry : item.files)
		{
			std::error_code error;
			if (std::filesystem::file_size(root / entry.name, error) != entry.size || error) return false;
		}
		return true;
	}
}
