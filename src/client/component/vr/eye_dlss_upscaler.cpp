#include <std_include.hpp>

#include "eye_dlss_upscaler.hpp"
#include "eye_motion_vectors.hpp"
#include "upscaled_text.hpp"
#include "render_tuning.hpp"
#include "component/command.hpp"
#include "component/console.hpp"
#include "game/dvars.hpp"
#include "game/game.hpp"
#include "loader/component_loader.hpp"

#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <filesystem>
#include <mutex>
#include <string>

// The NVIDIA DLSS SDK is optional and is not part of this repository.
// premake defines BREACHLINE_DLSS when it is present in deps/ngx.
#ifdef BREACHLINE_DLSS
#include <nvsdk_ngx.h>
#include <nvsdk_ngx_helpers.h>
#endif

namespace vr::eye_dlss_upscaler
{
	namespace
	{
		game::dvar_t* enabled_dvar{};
		game::dvar_t* preset_dvar{};
		std::atomic_bool alive{false};
		std::atomic_bool broken{false};
		std::atomic_uint64_t evaluations{0};
		std::atomic_uint64_t failures{0};
		std::atomic_uint32_t last_result{0};
		std::atomic_uint32_t render_w{0}, render_h{0}, display_w{0}, display_h{0};
		std::atomic<const char*> reason{"waiting for VR frame"};

#ifdef BREACHLINE_DLSS
		using Microsoft::WRL::ComPtr;

		bool fail(const char* why, const std::uint32_t result = 0) noexcept
		{
			failures.fetch_add(1, std::memory_order_relaxed);
			last_result.store(result, std::memory_order_relaxed);
			reason.store(why, std::memory_order_relaxed);
			return false;
		}

		struct color_format
		{
			DXGI_FORMAT typed{DXGI_FORMAT_UNKNOWN};
			bool hdr{};
		};

		color_format classify(const DXGI_FORMAT format) noexcept
		{
			switch (format)
			{
			case DXGI_FORMAT_R8G8B8A8_UNORM:
			case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
			case DXGI_FORMAT_R8G8B8A8_TYPELESS:
				return {DXGI_FORMAT_R8G8B8A8_UNORM, false};
			case DXGI_FORMAT_B8G8R8A8_UNORM:
			case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
			case DXGI_FORMAT_B8G8R8A8_TYPELESS:
				return {DXGI_FORMAT_B8G8R8A8_UNORM, false};
			case DXGI_FORMAT_R10G10B10A2_UNORM:
			case DXGI_FORMAT_R10G10B10A2_TYPELESS:
				return {DXGI_FORMAT_R10G10B10A2_UNORM, false};
			case DXGI_FORMAT_R16G16B16A16_FLOAT:
			case DXGI_FORMAT_R16G16B16A16_TYPELESS:
				return {DXGI_FORMAT_R16G16B16A16_FLOAT, true};
			case DXGI_FORMAT_R11G11B10_FLOAT:
				return {DXGI_FORMAT_R11G11B10_FLOAT, true};
			default:
				return {};
			}
		}

		// NGX runs driver code. Keep faults inside these object-free wrappers so
		// a DLSS problem turns the feature off instead of closing the game.
		constexpr auto fault = static_cast<NVSDK_NGX_Result>(0xBAD0FFFF);

		NVSDK_NGX_Result guarded_init(const wchar_t* data, ID3D11Device* device,
			const NVSDK_NGX_FeatureCommonInfo* info) noexcept
		{
			__try
			{
				return NVSDK_NGX_D3D11_Init_with_ProjectID("6b0f4a0e-3c1d-4c5e-9f27-8d2a61b7e943",
					NVSDK_NGX_ENGINE_TYPE_CUSTOM, "1.0", data, device, info);
			}
			__except (EXCEPTION_EXECUTE_HANDLER) { return fault; }
		}

		NVSDK_NGX_Result guarded_parameters(NVSDK_NGX_Parameter** out) noexcept
		{
			__try { return NVSDK_NGX_D3D11_GetCapabilityParameters(out); }
			__except (EXCEPTION_EXECUTE_HANDLER) { return fault; }
		}

		NVSDK_NGX_Result guarded_create(ID3D11DeviceContext* context, NVSDK_NGX_Handle** handle,
			NVSDK_NGX_Parameter* parameters, NVSDK_NGX_DLSS_Create_Params* create) noexcept
		{
			__try { return NGX_D3D11_CREATE_DLSS_EXT(context, handle, parameters, create); }
			__except (EXCEPTION_EXECUTE_HANDLER) { return fault; }
		}

		NVSDK_NGX_Result guarded_evaluate(ID3D11DeviceContext* context, NVSDK_NGX_Handle* handle,
			NVSDK_NGX_Parameter* parameters, NVSDK_NGX_D3D11_DLSS_Eval_Params* evaluate) noexcept
		{
			__try { return NGX_D3D11_EVALUATE_DLSS_EXT(context, handle, parameters, evaluate); }
			__except (EXCEPTION_EXECUTE_HANDLER) { return fault; }
		}

		void guarded_release(NVSDK_NGX_Handle* handle) noexcept
		{
			__try { NVSDK_NGX_D3D11_ReleaseFeature(handle); }
			__except (EXCEPTION_EXECUTE_HANDLER) {}
		}

		void guarded_shutdown(NVSDK_NGX_Parameter* parameters, ID3D11Device* device) noexcept
		{
			__try
			{
				if (parameters) NVSDK_NGX_D3D11_DestroyParameters(parameters);
				NVSDK_NGX_D3D11_Shutdown1(device);
			}
			__except (EXCEPTION_EXECUTE_HANDLER) {}
		}

		// DLSS dispatches compute work on the game's immediate context.
		class state_guard
		{
		public:
			explicit state_guard(ID3D11DeviceContext* context) noexcept : context_(context)
			{
				UINT instances = 0;
				context_->CSGetShader(&shader_, nullptr, &instances);
				context_->CSGetConstantBuffers(0, UINT(buffers_.size()), buffers_.data());
				context_->CSGetShaderResources(0, UINT(views_.size()), views_.data());
				context_->CSGetSamplers(0, UINT(samplers_.size()), samplers_.data());
				context_->CSGetUnorderedAccessViews(0, UINT(uavs_.size()), uavs_.data());
				context_->OMGetRenderTargets(UINT(targets_.size()), targets_.data(), &depth_);
				// Inputs may still be bound as targets.
				context_->OMSetRenderTargets(0, nullptr, nullptr);
			}

			~state_guard()
			{
				std::array<ID3D11UnorderedAccessView*, D3D11_PS_CS_UAV_REGISTER_COUNT> no_uavs{};
				context_->CSSetUnorderedAccessViews(0, UINT(no_uavs.size()), no_uavs.data(), nullptr);
				context_->CSSetShaderResources(0, UINT(views_.size()), views_.data());
				context_->CSSetUnorderedAccessViews(0, UINT(uavs_.size()), uavs_.data(), nullptr);
				context_->CSSetSamplers(0, UINT(samplers_.size()), samplers_.data());
				context_->CSSetConstantBuffers(0, UINT(buffers_.size()), buffers_.data());
				context_->CSSetShader(shader_, nullptr, 0);
				context_->OMSetRenderTargets(UINT(targets_.size()), targets_.data(), depth_);
				drop(buffers_);
				drop(views_);
				drop(samplers_);
				drop(uavs_);
				drop(targets_);
				if (shader_) shader_->Release();
				if (depth_) depth_->Release();
			}

			state_guard(const state_guard&) = delete;
			state_guard& operator=(const state_guard&) = delete;

		private:
			template <typename T>
			static void drop(T& items) noexcept
			{
				for (auto* item : items)
					if (item) item->Release();
			}

			ID3D11DeviceContext* context_{};
			ID3D11ComputeShader* shader_{};
			ID3D11DepthStencilView* depth_{};
			std::array<ID3D11Buffer*, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT> buffers_{};
			std::array<ID3D11ShaderResourceView*, D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT> views_{};
			std::array<ID3D11SamplerState*, D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT> samplers_{};
			std::array<ID3D11UnorderedAccessView*, D3D11_PS_CS_UAV_REGISTER_COUNT> uavs_{};
			std::array<ID3D11RenderTargetView*, D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT> targets_{};
		};

		struct eye_state
		{
			NVSDK_NGX_Handle* handle{};
			ComPtr<ID3D11Texture2D> input;    // typed copy, only when the source is typeless or sRGB
			ComPtr<ID3D11Texture2D> output;
			ComPtr<ID3D11Texture2D> resolved; // output in the source format, same condition as input
			std::uint32_t render_w{}, render_h{}, display_w{}, display_h{};
			DXGI_FORMAT format{DXGI_FORMAT_UNKNOWN};
			int preset{-1};
			std::uint64_t last_pair{};
			bool has_history{};

			void reset() noexcept
			{
				if (handle) guarded_release(handle);
				handle = nullptr;
				input.Reset();
				output.Reset();
				resolved.Reset();
				render_w = render_h = display_w = display_h = 0;
				format = DXGI_FORMAT_UNKNOWN;
				preset = -1;
				last_pair = 0;
				has_history = false;
			}
		};

		class backend
		{
		public:
			void shutdown() noexcept
			{
				for (auto& eye : eyes) eye.reset();
				if (initialized_) guarded_shutdown(parameters_, device_.Get());
				initialized_ = false;
				parameters_ = nullptr;
				device_.Reset();
			}

			bool ensure_device(ID3D11Device* device)
			{
				if (initialized_ && device_.Get() == device) return true;
				shutdown();

				std::array<wchar_t, 1024> path{};
				const auto length = GetModuleFileNameW(nullptr, path.data(), DWORD(path.size()));
				if (!length || length >= path.size()) return stop("could not locate the game folder");
				const auto folder = std::filesystem::path(path.data()).parent_path();
				std::error_code error;
				if (!std::filesystem::is_regular_file(folder / L"nvngx_dlss.dll", error))
					return stop("nvngx_dlss.dll is missing next to breachline.exe");

				const auto data = folder / L"h2-mod" / L"cache";
				std::filesystem::create_directories(data, error);
				const wchar_t* search[]{folder.c_str()};
				NVSDK_NGX_FeatureCommonInfo info{};
				info.PathListInfo.Path = search;
				info.PathListInfo.Length = 1;

				auto result = guarded_init(data.c_str(), device, &info);
				if (NVSDK_NGX_FAILED(result))
					return stop("NGX could not start on this GPU or driver", static_cast<std::uint32_t>(result));
				initialized_ = true;
				device_ = device;

				result = guarded_parameters(&parameters_);
				if (NVSDK_NGX_FAILED(result) || !parameters_)
				{
					parameters_ = nullptr;
					shutdown();
					return stop("NGX returned no capabilities", static_cast<std::uint32_t>(result));
				}
				int available = 0;
				if (NVSDK_NGX_FAILED(parameters_->Get(NVSDK_NGX_Parameter_SuperSampling_Available, &available)) || !available)
				{
					int why = 0;
					parameters_->Get(NVSDK_NGX_Parameter_SuperSampling_FeatureInitResult, &why);
					shutdown();
					return stop("DLSS is not available on this GPU or driver", static_cast<std::uint32_t>(why));
				}
				return true;
			}

			bool ensure_eye(eye_state& eye, ID3D11DeviceContext* context, const D3D11_TEXTURE2D_DESC& source,
				const color_format format, const std::uint32_t width, const std::uint32_t height, const int preset)
			{
				if (eye.handle && eye.render_w == source.Width && eye.render_h == source.Height &&
					eye.display_w == width && eye.display_h == height && eye.format == source.Format &&
					eye.preset == preset)
					return true;
				eye.reset();

				D3D11_TEXTURE2D_DESC desc{};
				desc.Width = width;
				desc.Height = height;
				desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
				desc.Format = format.typed;
				// Text is drawn on whichever of the two textures is handed out.
				desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_RENDER_TARGET;
				if (FAILED(device_->CreateTexture2D(&desc, nullptr, &eye.output)))
					return stop("output texture creation failed");

				desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
				if (source.Format != format.typed)
				{
					desc.Format = source.Format;
					if (FAILED(device_->CreateTexture2D(&desc, nullptr, &eye.resolved)))
						return stop("resolve texture creation failed");
				}
				desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
				if (source.Format != format.typed || !(source.BindFlags & D3D11_BIND_SHADER_RESOURCE))
				{
					desc.Format = format.typed;
					desc.Width = source.Width;
					desc.Height = source.Height;
					if (FAILED(device_->CreateTexture2D(&desc, nullptr, &eye.input)))
						return stop("input texture creation failed");
				}

				const auto native = source.Width == width && source.Height == height;
				const auto quality = native ? NVSDK_NGX_PerfQuality_Value_DLAA
					: float(source.Width) / float(width) >= 0.62f ? NVSDK_NGX_PerfQuality_Value_MaxQuality
					: NVSDK_NGX_PerfQuality_Value_Balanced;
				for (const char* hint : {NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_DLAA,
					NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Quality,
					NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Balanced})
					parameters_->Set(hint, static_cast<unsigned int>(preset));

				NVSDK_NGX_DLSS_Create_Params create{};
				create.Feature.InWidth = source.Width;
				create.Feature.InHeight = source.Height;
				create.Feature.InTargetWidth = width;
				create.Feature.InTargetHeight = height;
				create.Feature.InPerfQualityValue = quality;
				// Motion vectors come from jittered matrices at render resolution.
				create.InFeatureCreateFlags = NVSDK_NGX_DLSS_Feature_Flags_MVLowRes |
					NVSDK_NGX_DLSS_Feature_Flags_MVJittered | NVSDK_NGX_DLSS_Feature_Flags_DepthInverted;
				if (format.hdr)
					create.InFeatureCreateFlags |= NVSDK_NGX_DLSS_Feature_Flags_IsHDR |
						NVSDK_NGX_DLSS_Feature_Flags_AutoExposure;
				const auto result = guarded_create(context, &eye.handle, parameters_, &create);
				if (NVSDK_NGX_FAILED(result) || !eye.handle)
				{
					eye.handle = nullptr;
					return stop("DLSS feature creation failed", static_cast<std::uint32_t>(result));
				}
				eye.render_w = source.Width;
				eye.render_h = source.Height;
				eye.display_w = width;
				eye.display_h = height;
				eye.format = source.Format;
				eye.preset = preset;
				return true;
			}

			// A setup error cannot fix itself during the session.
			static bool stop(const char* why, const std::uint32_t result = 0)
			{
				broken.store(true, std::memory_order_release);
				console::warn("[VR DLSS] turned off for this session: %s (0x%08X)\n", why, result);
				return fail(why, result);
			}

			NVSDK_NGX_Parameter* parameters() const noexcept { return parameters_; }
			std::array<eye_state, 2> eyes{};

		private:
			bool initialized_{};
			NVSDK_NGX_Parameter* parameters_{};
			ComPtr<ID3D11Device> device_;
		};

		std::mutex mutex;
		backend dlss;
#endif
	}

	bool requested() noexcept
	{
#ifdef BREACHLINE_DLSS
		return alive.load(std::memory_order_acquire) && !broken.load(std::memory_order_acquire) &&
			enabled_dvar && enabled_dvar->current.enabled;
#else
		return false;
#endif
	}

	bool upscale_eye([[maybe_unused]] const std::uint32_t index,
		[[maybe_unused]] const d3d11::device_snapshot& graphics,
		[[maybe_unused]] ID3D11Texture2D* source,
		[[maybe_unused]] const std::uint32_t width,
		[[maybe_unused]] const std::uint32_t height,
		ID3D11Texture2D*& out) noexcept
	{
		out = nullptr;
#ifdef BREACHLINE_DLSS
		if (!requested()) return false;
		try
		{
			if (index > 1 || !graphics.device || !graphics.context || !source || !width || !height)
				return fail("invalid arguments");
			D3D11_TEXTURE2D_DESC desc{};
			source->GetDesc(&desc);
			const auto format = classify(desc.Format);
			if (format.typed == DXGI_FORMAT_UNKNOWN || desc.SampleDesc.Count != 1 ||
				desc.Width > width || desc.Height > height)
			{
				// Without DLSS nothing would remove the sub-pixel jitter.
				render_tuning::fsr3_jitter_active.store(false, std::memory_order_release);
				return fail("unsupported source texture or a render scale above 100%");
			}

			// Motion vectors and jitter start with the next rendered pair.
			eye_motion_vectors::set_required_by_upscaler(true);
			render_tuning::fsr3_render_width.store(desc.Width, std::memory_order_release);
			render_tuning::fsr3_render_height.store(desc.Height, std::memory_order_release);
			render_tuning::fsr3_display_width.store(width, std::memory_order_release);
			render_tuning::fsr3_jitter_active.store(true, std::memory_order_release);

			eye_motion_vectors::eye_inputs inputs{};
			if (!eye_motion_vectors::get_eye_inputs(index, inputs) || !inputs.motion_vectors || !inputs.depth_r32 ||
				inputs.width != desc.Width || inputs.height != desc.Height || !inputs.jitter_active)
			{
				reason.store("waiting for motion vectors", std::memory_order_relaxed);
				return false;
			}

			const std::lock_guard lock(mutex);
			const auto queue = d3d11::acquire_gpu_queue_interop();
			auto* context = graphics.context.Get();
			const state_guard state(context);
			if (!dlss.ensure_device(graphics.device.Get())) return false;
			auto& eye = dlss.eyes[index];
			const int preset = preset_dvar ? preset_dvar->current.integer : 0;
			if (!dlss.ensure_eye(eye, context, desc, format, width, height, preset)) return false;
			const auto text = upscaled_text::take(source, index);
			auto* const scene = text ? text->clean.Get() : source;
			if (eye.input) context->CopyResource(eye.input.Get(), scene);

			NVSDK_NGX_D3D11_DLSS_Eval_Params evaluate{};
			evaluate.Feature.pInColor = eye.input ? eye.input.Get() : scene;
			evaluate.Feature.pInOutput = eye.output.Get();
			evaluate.pInDepth = inputs.depth_r32;
			evaluate.pInMotionVectors = inputs.motion_vectors;
			evaluate.InJitterOffsetX = inputs.jitter_x;
			evaluate.InJitterOffsetY = inputs.jitter_y;
			evaluate.InRenderSubrectDimensions.Width = desc.Width;
			evaluate.InRenderSubrectDimensions.Height = desc.Height;
			evaluate.InMVScaleX = float(desc.Width);
			evaluate.InMVScaleY = float(desc.Height);
			evaluate.InReset = (!eye.has_history || inputs.pair_id <= eye.last_pair ||
				inputs.pair_id - eye.last_pair > 8u) ? 1 : 0;
			const auto result = guarded_evaluate(context, eye.handle, dlss.parameters(), &evaluate);
			if (NVSDK_NGX_FAILED(result))
				return backend::stop("DLSS evaluation failed", static_cast<std::uint32_t>(result));
			if (eye.resolved) context->CopyResource(eye.resolved.Get(), eye.output.Get());
			if (text) upscaled_text::draw(*text, context, eye.resolved ? eye.resolved.Get() : eye.output.Get(), width, height);

			eye.last_pair = inputs.pair_id;
			eye.has_history = true;
			render_w.store(desc.Width, std::memory_order_relaxed);
			render_h.store(desc.Height, std::memory_order_relaxed);
			display_w.store(width, std::memory_order_relaxed);
			display_h.store(height, std::memory_order_relaxed);
			reason.store("ok", std::memory_order_relaxed);
			if (evaluations.fetch_add(1, std::memory_order_relaxed) == 0)
				console::info("[VR DLSS] active: %ux%u to %ux%u per eye\n", desc.Width, desc.Height, width, height);
			out = eye.resolved ? eye.resolved.Get() : eye.output.Get();
			return true;
		}
		catch (...)
		{
			broken.store(true, std::memory_order_release);
			return fail("unexpected error");
		}
#else
		return false;
#endif
	}

	class component final : public component_interface
	{
	public:
		void post_unpack() override
		{
			enabled_dvar = dvars::register_bool("vr_dlss", false, game::DVAR_FLAG_SAVED,
				"NVIDIA DLSS (or DLAA at 100% render scale) for each eye; GeForce RTX and OpenXR only");
			preset_dvar = dvars::register_int("vr_dlssPreset", 0, 0, 15, game::DVAR_FLAG_SAVED,
				"DLSS model preset (0 = NVIDIA default)");
			alive.store(true, std::memory_order_release);
			command::add("vr_dlss_status", []
			{
#ifdef BREACHLINE_DLSS
				constexpr auto built = 1;
#else
				constexpr auto built = 0;
#endif
				console::info("[VR DLSS] built=%d enabled=%d evaluations=%llu failures=%llu render=%ux%u display=%ux%u "
					"result=0x%08X reason=%s\n", built, requested() ? 1 : 0,
					static_cast<unsigned long long>(evaluations.load()), static_cast<unsigned long long>(failures.load()),
					render_w.load(), render_h.load(), display_w.load(), display_h.load(), last_result.load(), reason.load());
			});
		}

		void pre_destroy() override
		{
			alive.store(false, std::memory_order_release);
#ifdef BREACHLINE_DLSS
			const std::lock_guard lock(mutex);
			dlss.shutdown();
#endif
		}
	};
}

REGISTER_COMPONENT(vr::eye_dlss_upscaler::component)
