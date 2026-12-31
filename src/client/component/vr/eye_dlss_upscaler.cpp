#include <std_include.hpp>

#include "eye_dlss_upscaler.hpp"
#include "eye_motion_vectors.hpp"
#include "upscaled_text.hpp"
#include "render_tuning.hpp"
#include "settings.hpp"
#include "upscaler_files.hpp"
#include "component/command.hpp"
#include "component/console.hpp"
#include "component/dxvk_runtime.hpp"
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
#include <string_view>
#include <thread>

// Interface headers of NVIDIA Streamline (MIT). The libraries behind them are not
// part of this project; the launcher installs them on request.
#pragma warning(push, 0)
#pragma warning(disable: 4996)
#include <sl.h>
#include <sl_dlss.h>
#pragma warning(pop)

namespace vr::eye_dlss_upscaler
{
	namespace
	{
		game::dvar_t* enabled_dvar{};
		game::dvar_t* preset_dvar{};
		game::dvar_t* fast_dvar{};
		std::atomic_bool fast_preset_failed{false};

		struct preset_choice
		{
			int value{};
			bool from_fast{};
		};

		preset_choice chosen_preset() noexcept
		{
			if (preset_dvar && preset_dvar->current.integer) return {preset_dvar->current.integer};
			if (fast_dvar && fast_dvar->current.enabled && !fast_preset_failed.load(std::memory_order_relaxed))
				return {static_cast<int>(sl::DLSSPreset::ePresetE), true};
			return {};
		}

		void fall_back_to_default_preset(const sl::Result result)
		{
			fast_preset_failed.store(true, std::memory_order_relaxed);
			console::warn("[VR DLSS] preset E failed (0x%08X); using the default preset for this session\n",
				static_cast<std::uint32_t>(result));
		}
		std::atomic_bool alive{false};
		std::atomic_bool broken{false};
		std::atomic_uint64_t evaluations{0};
		std::atomic_uint64_t failures{0};
		std::atomic_uint32_t last_result{0};
		std::atomic_uint32_t render_w{0}, render_h{0}, display_w{0}, display_h{0};
		std::atomic<const char*> reason{"waiting for VR frame"};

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

		struct entry_points
		{
			PFun_slInit* init{};
			PFun_slShutdown* shutdown{};
			PFun_slSetD3DDevice* set_device{};
			PFun_slGetFeatureFunction* feature_function{};
			PFun_slGetNewFrameToken* frame_token{};
			PFun_slSetConstants* set_constants{};
			PFun_slEvaluateFeature* evaluate{};
			PFun_slFreeResources* free_resources{};
			PFun_slDLSSSetOptions* set_options{};
		};

		// The plugins run driver code. Keep faults inside these object-free wrappers
		// so a DLSS problem turns the feature off instead of closing the game.
		constexpr auto fault = static_cast<sl::Result>(0xFFFF);

		sl::Result guarded_init(const entry_points& api, const sl::Preferences& preferences) noexcept
		{
			__try { return api.init(preferences, sl::kSDKVersion); }
			__except (EXCEPTION_EXECUTE_HANDLER) { return fault; }
		}

		sl::Result guarded_device(const entry_points& api, ID3D11Device* device) noexcept
		{
			__try { return api.set_device(device); }
			__except (EXCEPTION_EXECUTE_HANDLER) { return fault; }
		}

		sl::Result guarded_function(const entry_points& api, const char* name, void*& out) noexcept
		{
			__try { return api.feature_function(sl::kFeatureDLSS, name, out); }
			__except (EXCEPTION_EXECUTE_HANDLER) { return fault; }
		}

		sl::Result guarded_options(const entry_points& api, const sl::ViewportHandle& viewport,
			const sl::DLSSOptions& options) noexcept
		{
			__try { return api.set_options(viewport, options); }
			__except (EXCEPTION_EXECUTE_HANDLER) { return fault; }
		}

		sl::Result guarded_evaluate(const entry_points& api, const std::uint32_t frame, const sl::Constants& constants,
			const sl::ViewportHandle& viewport, const sl::BaseStructure** inputs, const std::uint32_t count,
			ID3D11DeviceContext* context) noexcept
		{
			__try
			{
				sl::FrameToken* token = nullptr;
				auto result = api.frame_token(token, &frame);
				if (result != sl::Result::eOk || !token) return result == sl::Result::eOk ? fault : result;
				result = api.set_constants(constants, *token, viewport);
				if (result != sl::Result::eOk) return result;
				return api.evaluate(sl::kFeatureDLSS, *token, inputs, count, context);
			}
			__except (EXCEPTION_EXECUTE_HANDLER) { return fault; }
		}

		void guarded_release(const entry_points& api, const sl::ViewportHandle& viewport) noexcept
		{
			__try { api.free_resources(sl::kFeatureDLSS, viewport); }
			__except (EXCEPTION_EXECUTE_HANDLER) {}
		}

		void guarded_shutdown(const entry_points& api) noexcept
		{
			__try { api.shutdown(); }
			__except (EXCEPTION_EXECUTE_HANDLER) {}
		}

		// The DLSS plugin reports a failed frame only through its log.
		std::atomic<DWORD> evaluating_thread{0};
		std::atomic_uint32_t evaluation_errors{0};
		std::atomic_uint32_t reported_errors{0};

		void on_log(const sl::LogType type, const char* text)
		{
			if (type != sl::LogType::eError || !text) return;
			// Expected: the mod presents to the headset, not through a swap chain proxy.
			if (std::string_view(text).find("presentCommon") != std::string_view::npos) return;
			if (evaluating_thread.load(std::memory_order_relaxed) == GetCurrentThreadId())
				evaluation_errors.fetch_add(1, std::memory_order_relaxed);
			if (reported_errors.fetch_add(1, std::memory_order_relaxed) < 8)
				console::warn("[VR DLSS] %s\n", text);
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
			bool ready{};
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
				ready = false;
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
				if (starter_.joinable()) starter_.join();
				for (std::uint32_t index = 0; index < eyes.size(); ++index) release(index);
				if (initialized_) guarded_shutdown(api_);
				initialized_ = false;
				exposure_.Reset();
				device_.Reset();
				stage_.store(stage::stopped, std::memory_order_release);
			}

			// Loading takes several seconds, so it runs beside the game. The plain
			// image is shown until it is done.
			bool ensure_device(ID3D11Device* device)
			{
				switch (stage_.load(std::memory_order_acquire))
				{
				case stage::ready:
					return device_.Get() == device || stop("the graphics device changed; restart the game");
				case stage::starting:
				case stage::stopped:
					return false;
				default:
					break;
				}
				if (dxvk_runtime::active()) return stop("not available with the Vulkan renderer");
				if (!upscaler_files::installed(upscaler_files::dlss))
					return stop("the DLSS files are not installed; use Install in the launcher settings");

				const float one = 1.f;
				const D3D11_SUBRESOURCE_DATA data{&one, sizeof(one), 0};
				D3D11_TEXTURE2D_DESC desc{};
				desc.Width = desc.Height = desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
				desc.Format = DXGI_FORMAT_R32_FLOAT;
				desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
				if (FAILED(device->CreateTexture2D(&desc, &data, &exposure_)))
					return stop("exposure texture creation failed");

				device_ = device;
				stage_.store(stage::starting, std::memory_order_release);
				reason.store("starting", std::memory_order_relaxed);
				starter_ = std::thread([this]
				{
					bool started = false;
					try { started = start(); }
					catch (...) { stop("unexpected error while starting"); }
					stage_.store(started ? stage::ready : stage::stopped, std::memory_order_release);
				});
				return false;
			}

			bool ensure_eye(const std::uint32_t index, const D3D11_TEXTURE2D_DESC& source, const color_format format,
				const std::uint32_t width, const std::uint32_t height, preset_choice& preset)
			{
				auto& eye = eyes[index];
				if (eye.ready && eye.render_w == source.Width && eye.render_h == source.Height &&
					eye.display_w == width && eye.display_h == height && eye.format == source.Format &&
					eye.preset == preset.value)
					return true;
				release(index);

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
				sl::DLSSOptions options{};
				options.mode = native ? sl::DLSSMode::eDLAA
					: float(source.Width) / float(width) >= 0.62f ? sl::DLSSMode::eMaxQuality
					: sl::DLSSMode::eBalanced;
				options.outputWidth = width;
				options.outputHeight = height;
				options.colorBuffersHDR = format.hdr ? sl::Boolean::eTrue : sl::Boolean::eFalse;
				options.useAutoExposure = options.colorBuffersHDR;
				options.dlaaPreset = options.qualityPreset = options.balancedPreset =
					static_cast<sl::DLSSPreset>(preset.value);
				auto result = guarded_options(api_, viewports_[index], options);
				if (preset.from_fast && result != sl::Result::eOk && result != fault)
				{
					fall_back_to_default_preset(result);
					preset = {};
					options.dlaaPreset = options.qualityPreset = options.balancedPreset = sl::DLSSPreset::eDefault;
					result = guarded_options(api_, viewports_[index], options);
				}
				if (result != sl::Result::eOk)
					return stop("DLSS rejected the image size", static_cast<std::uint32_t>(result));
				eye.ready = true;
				eye.render_w = source.Width;
				eye.render_h = source.Height;
				eye.display_w = width;
				eye.display_h = height;
				eye.format = source.Format;
				eye.preset = preset.value;
				return true;
			}

			// A setup error cannot fix itself during the session.
			static bool stop(const char* why, const std::uint32_t result = 0)
			{
				broken.store(true, std::memory_order_release);
				console::warn("[VR DLSS] turned off for this session: %s (0x%08X)\n", why, result);
				return fail(why, result);
			}

			// False when this frame has no usable result.
			bool evaluate(const std::uint32_t index, ID3D11DeviceContext* context, ID3D11Texture2D* color,
				const eye_motion_vectors::eye_inputs& inputs, const bool fast_preset)
			{
				auto& eye = eyes[index];
				// Both eyes of a pair share one frame.
				if (inputs.pair_id != frame_pair_ || frame_eyes_ & (1u << index))
				{
					++frame_;
					frame_pair_ = inputs.pair_id;
					frame_eyes_ = 0;
				}
				frame_eyes_ |= 1u << index;

				sl::Constants constants{};
				for (auto* matrix : {&constants.cameraViewToClip, &constants.clipToCameraView, &constants.clipToLensClip,
					&constants.clipToPrevClip, &constants.prevClipToClip})
				{
					matrix->setRow(0, {1.f, 0.f, 0.f, 0.f});
					matrix->setRow(1, {0.f, 1.f, 0.f, 0.f});
					matrix->setRow(2, {0.f, 0.f, 1.f, 0.f});
					matrix->setRow(3, {0.f, 0.f, 0.f, 1.f});
				}
				constants.jitterOffset = {inputs.jitter_x, inputs.jitter_y};
				constants.mvecScale = {1.f, 1.f}; // already a fraction of the image
				constants.cameraPinholeOffset = {0.f, 0.f};
				constants.cameraPos = {0.f, 0.f, 0.f};
				constants.cameraUp = {0.f, 1.f, 0.f};
				constants.cameraRight = {1.f, 0.f, 0.f};
				constants.cameraFwd = {0.f, 0.f, 1.f};
				// Required fields that super resolution does not read.
				constants.cameraNear = 0.1f;
				constants.cameraFar = 10000.f;
				constants.cameraFOV = 1.7f;
				constants.cameraAspectRatio = float(eye.display_w) / float(eye.display_h);
				constants.depthInverted = sl::Boolean::eTrue;
				constants.cameraMotionIncluded = sl::Boolean::eTrue;
				constants.motionVectors3D = sl::Boolean::eFalse;
				// Motion vectors come from jittered matrices at render resolution.
				constants.motionVectorsJittered = sl::Boolean::eTrue;
				constants.reset = !eye.has_history || inputs.pair_id <= eye.last_pair ||
					inputs.pair_id - eye.last_pair > 8u ? sl::Boolean::eTrue : sl::Boolean::eFalse;

				const sl::Extent render{0, 0, eye.render_w, eye.render_h};
				const sl::Extent display{0, 0, eye.display_w, eye.display_h};
				const sl::Extent pixel{0, 0, 1, 1};
				const auto wrap = [](void* texture)
				{
					sl::Resource item{sl::ResourceType::eTex2d, texture};
					item.flags = 0;
					return item;
				};
				auto color_in = wrap(color), color_out = wrap(eye.output.Get()), depth = wrap(inputs.depth_r32),
					motion = wrap(inputs.motion_vectors), exposure = wrap(exposure_.Get());
				constexpr auto life = sl::ResourceLifecycle::eValidUntilEvaluate;
				const sl::ResourceTag color_in_tag{&color_in, sl::kBufferTypeScalingInputColor, life, &render};
				const sl::ResourceTag color_out_tag{&color_out, sl::kBufferTypeScalingOutputColor, life, &display};
				const sl::ResourceTag depth_tag{&depth, sl::kBufferTypeDepth, life, &render};
				const sl::ResourceTag motion_tag{&motion, sl::kBufferTypeMotionVectors, life, &render};
				const sl::ResourceTag exposure_tag{&exposure, sl::kBufferTypeExposure, life, &pixel};
				std::array<const sl::BaseStructure*, 6> tags{&viewports_[index], &color_in_tag, &color_out_tag,
					&depth_tag, &motion_tag, &exposure_tag};

				evaluation_errors.store(0, std::memory_order_relaxed);
				evaluating_thread.store(GetCurrentThreadId(), std::memory_order_relaxed);
				const auto result = guarded_evaluate(api_, frame_, constants, viewports_[index], tags.data(),
					static_cast<std::uint32_t>(tags.size()), context);
				evaluating_thread.store(0, std::memory_order_relaxed);
				const bool reported_error = evaluation_errors.load(std::memory_order_relaxed) != 0;
				if (result == sl::Result::eOk && !reported_error)
				{
					bad_frames_ = 0;
					return true;
				}
				eye.has_history = false;
				// Model creation can fail on the first evaluation after setting options.
				if (fast_preset && !eye.last_pair && result != fault &&
					(result == sl::Result::eErrorNGXFailed || reported_error))
				{
					fall_back_to_default_preset(result);
					bad_frames_ = 0;
					return fail("DLSS preset E failed", static_cast<std::uint32_t>(result));
				}
				if (result == fault || ++bad_frames_ >= 6)
					return stop("DLSS evaluation failed", static_cast<std::uint32_t>(result));
				return fail("DLSS skipped a frame", static_cast<std::uint32_t>(result));
			}

			std::array<eye_state, 2> eyes{};

		private:
			enum class stage { idle, starting, ready, stopped };

			void release(const std::uint32_t index) noexcept
			{
				if (eyes[index].ready && api_.free_resources) guarded_release(api_, viewports_[index]);
				eyes[index].reset();
			}

			bool start()
			{
				const auto root = upscaler_files::folder(upscaler_files::dlss);
				const auto library = LoadLibraryExW((root / L"sl.interposer.dll").c_str(), nullptr,
					LOAD_WITH_ALTERED_SEARCH_PATH);
				if (!library) return stop("could not load the DLSS files", GetLastError());
				const auto find = [library](const char* name, auto& target)
				{
					target = reinterpret_cast<std::remove_reference_t<decltype(target)>>(GetProcAddress(library, name));
					return target != nullptr;
				};
				if (!find("slInit", api_.init) || !find("slShutdown", api_.shutdown) ||
					!find("slSetD3DDevice", api_.set_device) || !find("slGetFeatureFunction", api_.feature_function) ||
					!find("slGetNewFrameToken", api_.frame_token) || !find("slSetConstants", api_.set_constants) ||
					!find("slEvaluateFeature", api_.evaluate) || !find("slFreeResources", api_.free_resources))
					return stop("the DLSS files are incomplete; install them again");

				const wchar_t* folders[]{root.c_str()};
				const sl::Feature features[]{sl::kFeatureDLSS};
				sl::Preferences preferences{};
				preferences.pathsToPlugins = folders;
				preferences.numPathsToPlugins = 1;
				preferences.logMessageCallback = &on_log;
				// No downloads or updates in the background, and no hooks in the game.
				preferences.flags = sl::PreferenceFlags::eDisableCLStateTracking |
					sl::PreferenceFlags::eUseManualHooking | sl::PreferenceFlags::eUseFrameBasedResourceTagging;
				preferences.featuresToLoad = features;
				preferences.numFeaturesToLoad = 1;
				preferences.engineVersion = "1.0";
				preferences.projectId = "6b0f4a0e-3c1d-4c5e-9f27-8d2a61b7e943";
				preferences.renderAPI = sl::RenderAPI::eD3D11;
				auto result = guarded_init(api_, preferences);
				if (result != sl::Result::eOk)
					return stop("DLSS could not start on this GPU or driver", static_cast<std::uint32_t>(result));
				initialized_ = true;
				result = guarded_device(api_, device_.Get());
				if (result != sl::Result::eOk)
					return stop("DLSS rejected the graphics device", static_cast<std::uint32_t>(result));
				void* options = nullptr;
				result = guarded_function(api_, "slDLSSSetOptions", options);
				if (result != sl::Result::eOk || !options)
					return stop("DLSS is not available on this GPU or driver", static_cast<std::uint32_t>(result));
				api_.set_options = reinterpret_cast<PFun_slDLSSSetOptions*>(options);
				return true;
			}

			entry_points api_{};
			std::atomic<stage> stage_{stage::idle};
			std::thread starter_;
			bool initialized_{};
			ComPtr<ID3D11Device> device_;
			ComPtr<ID3D11Texture2D> exposure_;
			const std::array<sl::ViewportHandle, 2> viewports_{sl::ViewportHandle{0u}, sl::ViewportHandle{1u}};
			std::uint32_t frame_{};
			std::uint64_t frame_pair_{};
			std::uint32_t frame_eyes_{};
			std::uint32_t bad_frames_{};
		};

		std::mutex mutex;
		// Left to the process: nothing here may be destroyed after the device is gone.
		backend& dlss = *new backend;
	}

	bool requested() noexcept
	{
		return alive.load(std::memory_order_acquire) && !broken.load(std::memory_order_acquire) &&
			enabled_dvar && enabled_dvar->current.enabled;
	}

	bool upscale_eye(const std::uint32_t index,
		const d3d11::device_snapshot& graphics,
		ID3D11Texture2D* source,
		const std::uint32_t width,
		const std::uint32_t height,
		ID3D11Texture2D*& out) noexcept
	{
		out = nullptr;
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

			const std::lock_guard lock(mutex);
			if (!dlss.ensure_device(graphics.device.Get()))
			{
				render_tuning::fsr3_jitter_active.store(false, std::memory_order_release);
				return false;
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

			const auto queue = d3d11::acquire_gpu_queue_interop();
			auto* context = graphics.context.Get();
			const state_guard state(context);
			auto& eye = dlss.eyes[index];
			auto preset = chosen_preset();
			if (!dlss.ensure_eye(index, desc, format, width, height, preset)) return false;
			const auto text = upscaled_text::take(source, index);
			auto* const scene = text ? text->clean.Get() : source;
			if (eye.input) context->CopyResource(eye.input.Get(), scene);

			if (!dlss.evaluate(index, context, eye.input ? eye.input.Get() : scene, inputs, preset.from_fast)) return false;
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
	}

	class component final : public component_interface
	{
	public:
		void post_unpack() override
		{
			enabled_dvar = dvars::register_bool("vr_dlss", false, game::DVAR_FLAG_SAVED,
				"NVIDIA DLSS (or DLAA at 100% render scale) for each eye; needs a GeForce RTX card and the files installed by the launcher");
			preset_dvar = dvars::register_int("vr_dlssPreset", 0, 0, 15, game::DVAR_FLAG_SAVED,
				"DLSS model preset (0 = NVIDIA default); overrides vr_dlssFast");
			fast_dvar = dvars::register_bool(settings::dlss_fast.name, settings::dlss_fast.default_value,
				game::DVAR_FLAG_SAVED, "Use the lighter DLSS model; saves the most time on RTX 20 and 30 cards");
			alive.store(true, std::memory_order_release);
			command::add("vr_dlss_status", []
			{
				console::info("[VR DLSS] installed=%d enabled=%d evaluations=%llu failures=%llu render=%ux%u display=%ux%u "
					"result=0x%08X preset=%d reason=%s\n", upscaler_files::installed(upscaler_files::dlss) ? 1 : 0, requested() ? 1 : 0,
					static_cast<unsigned long long>(evaluations.load()), static_cast<unsigned long long>(failures.load()),
					render_w.load(), render_h.load(), display_w.load(), display_h.load(), last_result.load(), chosen_preset().value, reason.load());
			});
		}

		void pre_destroy() override
		{
			alive.store(false, std::memory_order_release);
			const std::lock_guard lock(mutex);
			dlss.shutdown();
		}
	};
}

REGISTER_COMPONENT(vr::eye_dlss_upscaler::component)
