#pragma once
#include "../spatial_math.hpp"
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>

// Reads the models of the gesture demonstrations: both Touch Plus controllers,
// a skinned right hand with its poses, a mannequin and the objects it holds.
// tools/build_gesture_models.py writes the file. This header knows nothing about
// the engine or Direct3D.
namespace vr::gameplay::gesture_demo
{
	using spatial_math::anchor;
	using spatial_math::quat;
	using spatial_math::vec;

	enum class mesh : std::uint8_t
	{
		// Six controller parts for each side, in the same order.
		right_shell, right_stick, right_trigger, right_grip, right_lower, right_upper,
		left_shell, left_stick, left_trigger, left_grip, left_lower, left_upper,
		// One skinned hand in four parts, which share their bones.
		hand, thumb, index_finger, grip_fingers,
		torso, vest, pouch, rifle, magazine, grenade, pin, knife, pick, goggles, rope,
		machinegun, cover, ammo_box, belt, charging_handle, launcher, launcher_tube, launcher_round,
		shotgun, pump, shell, lever, break_stock, break_barrel, revolver, cylinder, speedloader,
		sniper, bolt, rpg, rocket, flare, flare_cap, ak, ak_magazine, module_shotgun, module_pump, waist,
		case_base, case_lid, mine, turret, count
	};
	constexpr bool skinned(mesh value) noexcept { return value >= mesh::hand && value <= mesh::grip_fingers; }
	enum class grasp : std::uint8_t { hold, loose, trigger, push, pull, click, button, count };
	inline constexpr std::size_t mesh_count = std::size_t(mesh::count), joint_count = 25,
		grasp_count = std::size_t(grasp::count);

	struct vertex
	{
		vec position{}, normal{};
		std::array<float, 2> uv{}; // A negative u means a plain shade stored in v.
		std::array<std::uint8_t, 4> joints{}, weights{};
	};
	static_assert(sizeof(vertex) == 40);
	// Three rows of a column-vector transform.
	struct affine
	{
		std::array<std::array<float, 4>, 3> rows{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}};
	};
	inline affine multiply(const affine& a, const affine& b) noexcept
	{
		affine out;
		for (int r = 0; r < 3; ++r)
			for (int c = 0; c < 4; ++c)
				out.rows[r][c] = a.rows[r][0] * b.rows[0][c] + a.rows[r][1] * b.rows[1][c] +
					a.rows[r][2] * b.rows[2][c] + (c == 3 ? a.rows[r][3] : 0.f);
		return out;
	}
	inline affine to_affine(const anchor& from) noexcept
	{
		affine out;
		for (int c = 0; c < 3; ++c)
		{
			vec axis{};
			axis[c] = from.scale;
			axis = spatial_math::rotate(from.rotation, axis);
			for (int r = 0; r < 3; ++r) out.rows[r][c] = axis[r];
		}
		for (int r = 0; r < 3; ++r) out.rows[r][3] = from.position[r];
		return out;
	}
	inline vec transform(const affine& m, vec v) noexcept
	{
		vec out;
		for (int r = 0; r < 3; ++r) out[r] = m.rows[r][0] * v[0] + m.rows[r][1] * v[1] + m.rows[r][2] * v[2] + m.rows[r][3];
		return out;
	}

	struct models
	{
		struct range { std::uint32_t first_vertex{}, vertices{}, first_index{}, indices{}; anchor pressed{}; };
		static constexpr std::uint32_t texture_size = 1024;
		std::array<range, mesh_count> meshes{};
		std::vector<vertex> vertices;
		std::vector<std::uint16_t> indices;
		std::array<anchor, 2> sticks{}; // Right, then left.
		std::array<std::int32_t, joint_count> parents{};
		std::array<affine, joint_count> inverse_bind{};
		std::array<vec, joint_count> joint_offsets{};
		struct pose { vec wrist{}; std::array<quat, joint_count> rotations{}; };
		std::array<pose, grasp_count> poses{};
		std::array<std::vector<std::uint8_t>, 2> textures; // One byte per pixel.

		// Refuses a truncated or foreign file, and leaves nothing half loaded.
		static bool load(std::span<const std::byte> bytes, models& result)
		{
			models out;
			std::size_t at = 0;
			const auto read = [&](void* to, std::size_t size)
			{
				if (size > bytes.size() - at) return false;
				if (size) std::memcpy(to, bytes.data() + at, size);
				at += size;
				return true;
			};
			const auto read_anchor = [&](anchor& to)
			{ return read(&to.rotation, sizeof(to.rotation)) && read(&to.position, sizeof(to.position)); };
			std::uint32_t header[5]{};
			if (!read(header, sizeof(header)) || std::memcmp(header, "GDM1", 4) != 0 || header[1] != mesh_count ||
				header[2] != joint_count || header[3] != grasp_count || header[4] != texture_size) return false;
			for (auto& entry : out.meshes)
			{
				if (!read(&entry.vertices, 4) || !read(&entry.indices, 4) || !read_anchor(entry.pressed) ||
					!entry.vertices || entry.vertices > 0xFFFF || !entry.indices || entry.indices % 3 ||
					entry.indices > 1'000'000) return false;
				entry.first_vertex = std::uint32_t(out.vertices.size());
				entry.first_index = std::uint32_t(out.indices.size());
				if (entry.vertices * sizeof(vertex) + entry.indices * 2 > bytes.size() - at) return false;
				out.vertices.resize(out.vertices.size() + entry.vertices);
				out.indices.resize(out.indices.size() + entry.indices);
				if (!read(out.vertices.data() + entry.first_vertex, entry.vertices * sizeof(vertex)) ||
					!read(out.indices.data() + entry.first_index, entry.indices * 2)) return false;
				for (std::uint32_t i = 0; i < entry.indices; ++i)
					if (out.indices[entry.first_index + i] >= entry.vertices) return false;
				for (std::uint32_t i = 0; i < entry.vertices; ++i)
					for (const auto joint : out.vertices[entry.first_vertex + i].joints) if (joint >= joint_count) return false;
				std::uint16_t padding{};
				if (entry.indices % 2 && !read(&padding, 2)) return false;
			}
			for (auto& stick : out.sticks) if (!read_anchor(stick)) return false;
			if (!read(&out.parents, sizeof(out.parents)) || !read(&out.inverse_bind, sizeof(out.inverse_bind)) ||
				!read(&out.joint_offsets, sizeof(out.joint_offsets)) || !read(&out.poses, sizeof(out.poses))) return false;
			for (std::int32_t i = 1; i < std::int32_t(joint_count); ++i)
				if (out.parents[i] < 0 || out.parents[i] >= i) return false;
			for (auto& texture : out.textures)
			{
				std::uint32_t runs{};
				if (!read(&runs, 4) || runs > texture_size * texture_size) return false;
				texture.reserve(texture_size * texture_size);
				while (runs--)
				{
					struct { std::uint8_t value, unused; std::uint16_t length; } run{};
					if (!read(&run, 4) || texture.size() + run.length > texture_size * texture_size) return false;
					texture.insert(texture.end(), run.length, run.value);
				}
				if (texture.size() != texture_size * texture_size) return false;
			}
			if (at != bytes.size()) return false;
			result = std::move(out);
			return true;
		}
	};
}
