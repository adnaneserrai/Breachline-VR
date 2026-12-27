#include "hook_validation.hpp"

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>

namespace utils::hook_validation
{
	namespace
	{
		bool is_readable(const DWORD protection) noexcept
		{
			if ((protection & (PAGE_GUARD | PAGE_NOACCESS)) != 0)
			{
				return false;
			}

			switch (protection & 0xFF)
			{
			case PAGE_READONLY:
			case PAGE_READWRITE:
			case PAGE_WRITECOPY:
			case PAGE_EXECUTE_READ:
			case PAGE_EXECUTE_READWRITE:
			case PAGE_EXECUTE_WRITECOPY:
				return true;
			default:
				return false;
			}
		}

		bool is_executable(const DWORD protection) noexcept
		{
			switch (protection & 0xFF)
			{
			case PAGE_EXECUTE:
			case PAGE_EXECUTE_READ:
			case PAGE_EXECUTE_READWRITE:
			case PAGE_EXECUTE_WRITECOPY:
				return true;
			default:
				return false;
			}
		}
	}

	masked_byte_result verify_masked_bytes(const void* address, const masked_byte_pattern& pattern) noexcept
	{
		masked_byte_result result;
		if (!address || !pattern.bytes || !pattern.mask || pattern.size == 0)
		{
			return result;
		}

		const auto start = reinterpret_cast<std::uintptr_t>(address);
		if (pattern.size - 1 > (std::numeric_limits<std::uintptr_t>::max)() - start)
		{
			result.status = masked_byte_status::address_overflow;
			return result;
		}

		const auto* actual_bytes = static_cast<const std::uint8_t*>(address);
		// Find the readable part first: a signature may cross memory regions.
		std::size_t offset = 0;
		auto status = masked_byte_status::matched;
		while (offset < pattern.size)
		{
			MEMORY_BASIC_INFORMATION memory{};
			if (VirtualQuery(actual_bytes + offset, &memory, sizeof(memory)) != sizeof(memory))
			{
				status = masked_byte_status::query_failed;
				break;
			}

			if (memory.State != MEM_COMMIT)
			{
				status = masked_byte_status::uncommitted_memory;
				break;
			}

			if (!is_readable(memory.Protect))
			{
				status = masked_byte_status::inaccessible_memory;
				break;
			}

			const auto region_start = reinterpret_cast<std::uintptr_t>(memory.BaseAddress);
			const auto current = start + offset;
			if (memory.RegionSize > (std::numeric_limits<std::uintptr_t>::max)() - region_start ||
				current < region_start || current >= region_start + memory.RegionSize)
			{
				status = masked_byte_status::address_overflow;
				break;
			}

			const auto available = region_start + memory.RegionSize - current;
			const auto remaining = pattern.size - offset;
			offset += static_cast<std::size_t>(available < remaining ? available : remaining);
		}

		const auto index = first_difference(actual_bytes, pattern.bytes, pattern.mask, offset,
			data_shift.load(std::memory_order_relaxed));
		result.checked_size = index;
		if (index < offset)
		{
			result.status = masked_byte_status::mismatch;
			result.mismatch_offset = index;
			result.expected = pattern.bytes[index];
			result.actual = actual_bytes[index];
			result.mask = pattern.mask[index];
			return result;
		}

		result.status = status;
		return result;
	}

	executable_target_result validate_executable_target(const void* address) noexcept
	{
		executable_target_result result;
		result.address = address;
		if (!address)
		{
			return result;
		}

		MEMORY_BASIC_INFORMATION memory{};
		if (VirtualQuery(address, &memory, sizeof(memory)) != sizeof(memory))
		{
			result.status = executable_target_status::query_failed;
			return result;
		}

		result.allocation_base = memory.AllocationBase;
		result.region_base = memory.BaseAddress;
		result.region_size = memory.RegionSize;
		result.protection = memory.Protect;

		if (memory.State != MEM_COMMIT)
		{
			result.status = executable_target_status::uncommitted_memory;
		}
		else if ((memory.Protect & PAGE_GUARD) != 0)
		{
			result.status = executable_target_status::guarded_memory;
		}
		else if ((memory.Protect & PAGE_NOACCESS) != 0)
		{
			result.status = executable_target_status::no_access;
		}
		else if (!is_executable(memory.Protect))
		{
			result.status = executable_target_status::not_executable;
		}
		else
		{
			result.status = executable_target_status::executable;
		}

		return result;
	}

	const char* to_string(const masked_byte_status status) noexcept
	{
		switch (status)
		{
		case masked_byte_status::matched: return "matched";
		case masked_byte_status::invalid_argument: return "invalid argument";
		case masked_byte_status::address_overflow: return "address overflow";
		case masked_byte_status::query_failed: return "memory query failed";
		case masked_byte_status::uncommitted_memory: return "uncommitted memory";
		case masked_byte_status::inaccessible_memory: return "inaccessible memory";
		case masked_byte_status::mismatch: return "byte mismatch";
		default: return "unknown";
		}
	}

	const char* to_string(const executable_target_status status) noexcept
	{
		switch (status)
		{
		case executable_target_status::executable: return "executable";
		case executable_target_status::null_address: return "null address";
		case executable_target_status::query_failed: return "memory query failed";
		case executable_target_status::uncommitted_memory: return "uncommitted memory";
		case executable_target_status::guarded_memory: return "guarded memory";
		case executable_target_status::no_access: return "no access";
		case executable_target_status::not_executable: return "not executable";
		default: return "unknown";
		}
	}
}
