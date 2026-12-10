// rottr - ShiftGlue recompiled host (Android arm64)
//
// ShiftGlue counterpart of ../project/main.cpp (ReXGlue 0.13.1). Differences
// that matter:
//  - rex::ReXApp + REX_DEFINE_APP instead of rex::app::TitleApp.
//  - Flat-key cvar TOML (files/rottr.toml, written by RottrConfig.buildSg)
//    instead of the settings registry.
//  - game_data_root is an extracted game folder containing default.xex
//    (ShiftGlue requires a directory); an ISO path is not accepted here.
//  - Custom GPU driver goes through the SDK's android_gpu_driver cvar +
//    REX_ANDROID_DRIVERS_DIR, not libadrenotools wiring in this file.
//  - Guest FPS for the Java HUD counts real presented guest frames via
//    SetNativeGuestOutputRenderer, as FM4 does. No overlay patch needed.

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <system_error>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/rex_app.h>
#include <rex/system/gpu_plugin.h>
#include <rex/system/interfaces/graphics.h>
#include <rex/ui/windowed_app_context.h>

#if defined(__ANDROID__)
#include <SDL3/SDL_system.h>
#include <jni.h>
#endif

#include "rottr_init.h"

namespace {

constexpr char kGameFolder[] = "/storage/emulated/0/ROTTR";
constexpr char kLogPath[] = "/storage/emulated/0/ROTTR/rottr_log.txt";

// Presented guest frames, counted in OnPreSetup's renderer callback and
// sampled by the JNI HUD feed below.
std::atomic<uint64_t> g_presented_frames{0};

bool HasDefaultXex(const std::filesystem::path& dir) {
  std::error_code ec;
  return std::filesystem::is_regular_file(dir / "default.xex", ec);
}

// Resolve the extracted game folder. Candidates, in order:
//  1. game_data_root from files/rottr.toml (launcher selection). A selected
//     default.xex file means its folder; a selected ISO/other file means its
//     folder is tried, then the search below.
//  2. /storage/emulated/0/ROTTR itself, then any direct subfolder of it.
// Returns the first candidate containing default.xex, else the launcher
// selection (or kGameFolder) so the SDK error names what was configured.
std::filesystem::path ResolveGameFolder(const std::filesystem::path& configured) {
  std::error_code ec;
  if (!configured.empty()) {
    if (std::filesystem::is_directory(configured, ec) && HasDefaultXex(configured)) {
      return configured;
    }
    if (std::filesystem::is_regular_file(configured, ec) &&
        HasDefaultXex(configured.parent_path())) {
      return configured.parent_path();
    }
  }
  const std::filesystem::path root(kGameFolder);
  if (HasDefaultXex(root)) {
    return root;
  }
  for (const auto& entry : std::filesystem::directory_iterator(root, ec)) {
    if (entry.is_directory(ec) && HasDefaultXex(entry.path())) {
      return entry.path();
    }
  }
  return configured.empty() ? root : configured;
}

// Minimal flat-TOML string lookup, only for game_data_root before the SDK
// loads the config (OnConfigurePaths runs before LoadConfig, and the cvar
// alone would not move paths.game_data_root). The launcher writes exactly
// `game_data_root = "..."` with backslash/quote escaping.
std::string ReadConfigString(const std::filesystem::path& file, const char* key) {
  std::ifstream in(file);
  std::string line;
  const std::string prefix = std::string(key) + " = \"";
  while (std::getline(in, line)) {
    if (!line.starts_with(prefix)) {
      continue;
    }
    std::string value;
    for (size_t i = prefix.size(); i < line.size(); ++i) {
      if (line[i] == '\\' && i + 1 < line.size()) {
        value += line[++i];
      } else if (line[i] == '"') {
        return value;
      } else {
        value += line[i];
      }
    }
    return value;
  }
  return {};
}

void LogConfigFile(const std::filesystem::path& file) {
  std::error_code ec;
  if (!std::filesystem::exists(file, ec)) {
    REXLOG_WARN("launcher config {} does not exist: launcher options are NOT applied",
                file.string());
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

}  // namespace

class RottrApp final : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& context) {
    return std::unique_ptr<RottrApp>(new RottrApp(context, "rottr", PPCImageConfig));
  }

 protected:
  void OnConfigurePaths(rex::PathConfig& paths) override {
#if defined(__ANDROID__)
    // The SDK entry already ran InitializeAndroidSystemForApplicationContext;
    // do not duplicate AndroidInitialize here.
    const char* internal = SDL_GetAndroidInternalStoragePath();
    const std::filesystem::path files = internal ? internal : kGameFolder;
    paths.config_path = files / "rottr.toml";
    paths.user_data_root = files / "user";
    paths.cache_root = files / "cache";
    paths.metadata_root = files / "metadata";
    // Base game only: ShiftGlue ignores the TU6 title update anyway.
    paths.update_data_root.clear();

    const std::string configured = ReadConfigString(paths.config_path, "game_data_root");
    paths.game_data_root = ResolveGameFolder(configured);

    // Custom GPU driver packages installed by the launcher live in
    // files/driver/<name>; the SDK copies the selected one to internal
    // storage and loads it through its own libadrenotools.
    const std::string drivers_dir = (files / "driver").string();
    setenv("REX_ANDROID_DRIVERS_DIR", drivers_dir.c_str(), 1);

    std::error_code ec;
    std::filesystem::create_directories(kGameFolder, ec);
    std::filesystem::create_directories(paths.user_data_root, ec);
    std::filesystem::create_directories(paths.cache_root, ec);
    std::filesystem::create_directories(paths.metadata_root, ec);
#else
    (void)paths;
#endif
  }

  void OnPostInitLogging() override {
#if defined(__ANDROID__)
    // Logcat sink is automatic in ShiftGlue (tag "rexglue"). The file log
    // goes to kLogPath via the log_file cvar the launcher writes; prove the
    // config that reached the SDK, as the ReXGlue host did.
    if (const char* internal = SDL_GetAndroidInternalStoragePath()) {
      LogConfigFile(std::filesystem::path(internal) / "rottr.toml");
    }
    REXLOG_INFO("log file (log_file cvar): {}", rex::cvar::GetFlagByName("log_file"));
    REXLOG_INFO("android_gpu_driver: {}", rex::cvar::GetFlagByName("android_gpu_driver"));
#endif
  }

  void OnPreSetup(rex::RuntimeConfig& config) override {
    config.gpu_plugin = "fh1";
    // Load the plugin here (as FM4 does) so the presented-frame counter can
    // be registered before presentation setup; ReXApp would otherwise load
    // it after OnPreSetup. Plugin cvars register on load, and deferred
    // config values then apply to them.
    config.graphics =
        rex::system::LoadGpuPlugin(config.gpu_plugin, rex::cvar::GetFlagByName("gpu_backend"));
    if (!config.graphics) {
      REXLOG_ERROR("failed to load GPU plugin 'fh1'; see log for details");
      return;
    }
    g_presented_frames.store(0, std::memory_order_relaxed);
    config.graphics->SetNativeGuestOutputRenderer(
        [](const rex::system::NativeGuestOutputRenderContext& context) {
          if (context.phase == rex::system::NativeGuestOutputPhase::kPresented) {
            g_presented_frames.fetch_add(1, std::memory_order_relaxed);
          }
          return false;
        });
  }
};

REX_DEFINE_APP(rottr, RottrApp::Create)

#if defined(__ANDROID__)
// Guest frame rate for the Java HUD: presented guest frames per second over
// the interval since the previous call. -1 until two samples exist.
extern "C" JNIEXPORT jfloat JNICALL Java_com_rottr_android_RottrActivity_nativeGuestFps(JNIEnv*,
                                                                                         jclass) {
  static uint64_t last_frames = 0;
  static std::chrono::steady_clock::time_point last_time{};
  static bool have_sample = false;
  const uint64_t frames = g_presented_frames.load(std::memory_order_relaxed);
  const auto now = std::chrono::steady_clock::now();
  if (!have_sample) {
    last_frames = frames;
    last_time = now;
    have_sample = true;
    return -1.0f;
  }
  const double seconds = std::chrono::duration<double>(now - last_time).count();
  if (seconds < 0.25) {
    return -1.0f;
  }
  const double fps = static_cast<double>(frames - last_frames) / seconds;
  last_frames = frames;
  last_time = now;
  return static_cast<jfloat>(fps);
}
#endif
