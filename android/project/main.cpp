// rottr - ReXGlue Recompiled Project

#if defined(__ANDROID__)
// Renames main() to SDL_main() and exports it for SDLActivity.java.
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_system.h>

#include <android/log.h>
#include <dlfcn.h>
#include <jni.h>
#include <stdlib.h>
#if defined(ROTTR_HAVE_ADRENOTOOLS)
#include <adrenotools/driver.h>
#endif
#endif

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>

#if defined(__ANDROID__)
#include <rex/memory/virtual_memory.h>
#include <rex/platform/thread.h>
#endif

#include <rex/app/title_app.h>
#include <rex/logging/log_category.h>
#include <rex/logging/logger.h>
#include <rex/settings_registry.h>

#include "generated/decrypted_default/rottr_init.h"

namespace {

constexpr char kGameFolder[] = "/storage/emulated/0/ROTTR";
constexpr char kGameImage[] = "/storage/emulated/0/ROTTR/rottr.iso";
// The SDK log and the crash reporter's reports both go to this file.
constexpr char kLogPath[] = "/storage/emulated/0/ROTTR/rottr_log.txt";

// rottr.iso when present, else the first *.iso in the folder.
std::filesystem::path FindGameImage() {
  std::error_code ec;
  if (std::filesystem::exists(kGameImage, ec)) {
    return kGameImage;
  }
  for (const auto& entry : std::filesystem::directory_iterator(kGameFolder, ec)) {
    if (entry.is_regular_file(ec) && entry.path().extension() == ".iso") {
      return entry.path();
    }
  }
  return kGameImage;
}

#if defined(__ANDROID__)
// Launcher switches that the SDK reads from the environment.
void ApplyLauncherEnv(const char* app_root) {
  std::ifstream in(std::filesystem::path(app_root) / "rottr.toml");
  std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  if (text.find("\"rottr.bypass_gamma\" = true") != std::string::npos) {
    setenv("REX_BYPASS_GAMMA", "1", 1);
    REXLOG_INFO("compat: gamma ramp bypass is on");
  }
}

// Custom GPU driver. The launcher writes files/driver/active.txt ("<dir>\n<library>\n") when
// the user selected an installed driver. libadrenotools then opens a libvulkan that uses that
// driver, and its handle is passed to the SDK through REX_VULKAN_LIB_HANDLE. Any failure just
// falls back to the system driver.
void SetupCustomDriver(const char* app_root) {
#if defined(ROTTR_HAVE_ADRENOTOOLS)
  const std::filesystem::path root(app_root);
  std::ifstream in(root / "driver" / "active.txt");
  std::string dir, lib;
  if (!in || !std::getline(in, dir) || !std::getline(in, lib) || dir.empty() || lib.empty()) {
    REXLOG_INFO("custom GPU driver: none selected, using the system Vulkan driver");
    return;
  }
  Dl_info info{};
  if (!dladdr(reinterpret_cast<void*>(&SetupCustomDriver), &info) || !info.dli_fname) {
    REXLOG_WARN("custom GPU driver: cannot locate the native library directory");
    return;
  }
  const std::string hook_dir = std::filesystem::path(info.dli_fname).parent_path().string();
  const std::filesystem::path tmp = root / "driver" / "tmp";
  std::error_code ec;
  std::filesystem::create_directories(tmp, ec);
  const std::string driver_dir = (root / "driver" / dir).string() + "/";
  const std::string tmp_dir = tmp.string() + "/";
  REXLOG_INFO("custom GPU driver: loading {} from {}", lib, driver_dir);
  void* handle = adrenotools_open_libvulkan(RTLD_NOW, ADRENOTOOLS_DRIVER_CUSTOM, tmp_dir.c_str(),
                                            hook_dir.c_str(), driver_dir.c_str(), lib.c_str(),
                                            nullptr, nullptr);
  if (!handle) {
    REXLOG_WARN("custom GPU driver: adrenotools could not open it, using the system driver");
    return;
  }
  char text[32];
  snprintf(text, sizeof(text), "%llx", static_cast<unsigned long long>(
                                           reinterpret_cast<uintptr_t>(handle)));
  setenv("REX_VULKAN_LIB_HANDLE", text, 1);
  REXLOG_INFO("custom GPU driver: loaded");
#else
  (void)app_root;
  REXLOG_INFO("custom GPU driver: not built into this APK");
#endif
}

// Asks the kernel driver to keep the GPU at its highest clock (thermal limits still apply).
void SetupGpuTurbo(const char* app_root) {
#if defined(ROTTR_HAVE_ADRENOTOOLS)
  std::ifstream in(std::filesystem::path(app_root) / "rottr.toml");
  const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  if (text.find("\"rottr.gpu_turbo\" = true") != std::string::npos) {
    adrenotools_set_turbo(true);
    REXLOG_INFO("performance: maximum GPU clocks requested");
  }
#else
  (void)app_root;
#endif
}

// Proves which launcher options reached the SDK: prints the config file the launcher wrote
// and, after startup, the effective value and layer of every setting the launcher sets.
// Layer numbers are SettingLayer values; a higher number wins (file beats title).
void LogLauncherConfigFile(const char* app_root) {
  const std::filesystem::path file = std::filesystem::path(app_root) / "rottr.toml";
  std::error_code ec;
  if (!std::filesystem::exists(file, ec)) {
    REXLOG_WARN("launcher config {} does not exist: launcher options are NOT applied", file.string());
    return;
  }
  REXLOG_INFO("launcher config {} ({} bytes):", file.string(),
              static_cast<unsigned long long>(std::filesystem::file_size(file, ec)));
  std::ifstream in(file);
  std::string line;
  while (std::getline(in, line)) {
    REXLOG_INFO("  rottr.toml| {}", line);
  }
}

void LogEffectiveSettings() {
  static const char* const kNames[] = {
      "title.game_root",        "gpu.driver",
      "gpu.vulkan.render_target_path",
      "ui.video_mode_width",    "ui.video_mode_height",
      "gpu.resolution_scale_x", "gpu.vsync",
      "gpu.frame_limit",        "gpu.xenos.swap_post_effect",
      "gpu.anisotropic_override",
      "gpu.xenos.async_shader_compilation",
      "gpu.xenos.occlusion_query_enable",
      "gpu.xenos.readback_memexport", "gpu.vulkan.readback_memexport",
      "gpu.xenos.readback_resolve", "gpu.xenos.direct_host_resolve",
      "gpu.xenos.gamma_render_target_as_unorm16", "gpu.xenos.clear_memory_page_state",
      "gpu.vulkan.async_skip_incomplete_frames", "gpu.vulkan.dynamic_rendering",
      "gpu.vulkan.sparse_shared_memory",
      "gpu.xenos.texture_cache_memory_limit_soft",
      "gpu.xenos.texture_cache_memory_limit_hard",
      "apu.mute",               "hid.mnk_mode",
      "ui.fullscreen",          "log.level"};
  for (const char* name : kNames) {
    auto found = REX_SETTINGS().Find(name);
    if (found && *found) {
      REXLOG_INFO("effective setting {} = {} (layer {})", name, (*found)->GetText(),
                  static_cast<int>((*found)->GetLayer()));
    } else {
      REXLOG_WARN("setting {} is not registered in this SDK build", name);
    }
  }
}

// Mirrors the ReXGlue log to logcat so `adb logcat -s rottr` shows startup.
class LogcatSink final : public rex::log::ILogSink {
 public:
  void Write(const rex::log::Message& message) override {
    int priority = ANDROID_LOG_INFO;
    switch (message.level) {
      case rex::log::Level::kTrace:
      case rex::log::Level::kDev:
        priority = ANDROID_LOG_VERBOSE;
        break;
      case rex::log::Level::kDebug:
        priority = ANDROID_LOG_DEBUG;
        break;
      case rex::log::Level::kInfo:
        priority = ANDROID_LOG_INFO;
        break;
      case rex::log::Level::kWarn:
        priority = ANDROID_LOG_WARN;
        break;
      case rex::log::Level::kError:
        priority = ANDROID_LOG_ERROR;
        break;
      case rex::log::Level::kCritical:
        priority = ANDROID_LOG_FATAL;
        break;
      case rex::log::Level::kOff:
        return;
    }
    __android_log_print(priority, "rottr", "[%.*s] %.*s",
                        static_cast<int>(message.category.size()), message.category.data(),
                        static_cast<int>(message.text.size()), message.text.data());
  }

  void Flush() override {}
};
#endif

}  // namespace

class RottrApp : public rex::app::TitleApp {
 public:
  RottrApp() : TitleApp("rottr", kPPCImageConfig) {}

 protected:
  rex::Result<void> OnConfigure(rex::SettingsRegistry& settings) override {
#if defined(__ANDROID__)
    // DefaultRoot is not writable here; keep logs and saves in the app's files dir.
    if (const char* internal = SDL_GetAndroidInternalStoragePath(); internal != nullptr) {
      if (auto set = settings.SetText(rex::SettingLayer::kTitle, "app.root", internal); !set) {
        return set;
      }
      LogLauncherConfigFile(internal);
      ApplyLauncherEnv(internal);
      SetupCustomDriver(internal);
      SetupGpuTurbo(internal);
    }
    REXLOG_INFO(
        "MAIN_CPU_V1 native: armv8.2-a, async pipelines not drained per submission, "
        "sub-ms guest waits truncated, spinlock backoff, clear_memory_page_state off, "
        "5 s CPU counters in the perf log");
    const std::filesystem::path image = FindGameImage();
    REXLOG_INFO("game image: {}", image.string());
    if (auto set = settings.SetText(rex::SettingLayer::kTitle, "title.game_root",
                                    image.string()); !set) {
      return set;
    }
    // Base game only: the title update package is not mounted.
    if (auto set = settings.SetText(rex::SettingLayer::kTitle, "title.update_root", ""); !set) {
      return set;
    }
    // The SDK log and the crash reporter's reports go to rottr_log.txt next to
    // the game image. An absolute log.file_name is used as the path verbatim;
    // the logger only creates the folder for relative names, so make it here.
    std::error_code dir_error;
    std::filesystem::create_directories(kGameFolder, dir_error);
    // The logger opens the file in append mode; empty it so every start begins
    // a new log (OnConfigure runs before the log file is opened).
    {
      std::ofstream truncate(kLogPath, std::ios::out | std::ios::trunc);
      if (!truncate) {
        REXLOG_WARN("cannot clear {}, the log file may append", kLogPath);
      }
    }
    if (auto set = settings.SetText(rex::SettingLayer::kTitle, "log.file_name", kLogPath); !set) {
      return set;
    }
#endif
    return rex::Ok();
  }

  rex::Result<void> OnInit() override {
#if defined(__ANDROID__)
    static LogcatSink logcat_sink;
    static auto logcat_guard = REX_LOGGER().AddSink(logcat_sink);
    (void)logcat_guard;
    LogEffectiveSettings();
#endif
    return rex::Ok();
  }
};

#if defined(__ANDROID__)
// The SDK never calls these itself on Android. Without the first one there is no
// ASharedMemory_create, /dev/ashmem is blocked for apps, and reserving the 4 GB guest
// address space fails ("Unable to reserve the 4gb guest address space"). Run them when
// libmain.so loads, before SDL_main and before any guest memory is created.
namespace {
struct AndroidRuntimeInit {
  AndroidRuntimeInit() {
    rex::memory::AndroidInitialize();
    rex::platform::AndroidInitialize();
  }
};
const AndroidRuntimeInit g_android_runtime_init;
}  // namespace
#endif

REX_TITLE_APP(RottrApp)

#if defined(__ANDROID__)
// Guest frame rate for the Java HUD; published by the patched SDK debug overlay.
extern "C" JNIEXPORT jfloat JNICALL Java_com_rottr_android_RottrActivity_nativeGuestFps(JNIEnv*,
                                                                                         jclass) {
  static volatile float* fps = nullptr;
  if (!fps) {
    void* lib = dlopen("librexui.so", RTLD_NOW | RTLD_NOLOAD);
    if (lib) {
      fps = static_cast<volatile float*>(dlsym(lib, "rex_android_guest_fps"));
    }
  }
  return fps ? *fps : -1.0f;
}
#endif
