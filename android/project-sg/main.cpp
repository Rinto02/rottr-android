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

#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <thread>
#include <unistd.h>
#include <vector>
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


// Step 9 (prebuilt shader cache) plumbing: the SDK records shareable
// shader storage under cache/shaders (53510823.*.xpso / .xsh plus the
// Vulkan pipeline cache). Mirror it to /storage/emulated/0/ROTTR/
// shader-cache at startup, newest file wins each way, so a cache recorded
// by playing can be collected, bundled into the APK later, and restored
// after reinstall. Runs before SDK graphics init reads the storage.
void SyncShaderCache(const std::filesystem::path& cache_root) {
  const std::filesystem::path internal = cache_root / "shaders";
  const std::filesystem::path shared =
      std::filesystem::path(kGameFolder) / "shader-cache";
  std::error_code ec;
  std::filesystem::create_directories(internal, ec);
  std::filesystem::create_directories(shared, ec);
  auto sync_dir = [](const std::filesystem::path& from,
                     const std::filesystem::path& to) {
    std::error_code ec;
    for (const auto& entry :
         std::filesystem::recursive_directory_iterator(from, ec)) {
      if (!entry.is_regular_file(ec)) {
        continue;
      }
      // Preserve subdirectories: the shareable .xpso/.xsh storage lives
      // under shaders/shareable, the pipeline cache at the top level.
      const std::filesystem::path rel =
          std::filesystem::relative(entry.path(), from, ec);
      if (ec) {
        continue;
      }
      const std::filesystem::path dst = to / rel;
      std::filesystem::create_directories(dst.parent_path(), ec);
      const auto src_time = entry.last_write_time(ec);
      if (ec) {
        continue;
      }
      if (!std::filesystem::exists(dst, ec) ||
          src_time > std::filesystem::last_write_time(dst, ec)) {
        std::filesystem::copy_file(
            entry.path(), dst,
            std::filesystem::copy_options::overwrite_existing, ec);
      }
    }
  };
  sync_dir(shared, internal);
  sync_dir(internal, shared);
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
    // Saves/profile content on shared storage (ROTTR/user) so the
    // guest save setup is visible and not hidden in app-private
    // storage; the auto-save wait may involve save creation failing
    // or being undiscoverable there.
    paths.user_data_root = std::filesystem::path(kGameFolder) / "user";
    paths.cache_root = files / "cache";
    paths.metadata_root = files / "metadata";
    // update_data_root is resolved below, after game_data_root.

    const std::string configured = ReadConfigString(paths.config_path, "game_data_root");
    paths.game_data_root = ResolveGameFolder(configured);
    // Present the game folder through an app-private path as well:
    // some guest save/setup flows behave differently depending on
    // whether the title appears to run from private storage. The
    // game files stay on shared storage; this is only a symlink.
    {
      std::error_code ec;
      const std::filesystem::path link = files / "game";
      if (std::filesystem::is_symlink(link, ec) &&
          std::filesystem::read_symlink(link, ec) != paths.game_data_root) {
        std::filesystem::remove(link, ec);
      }
      if (!std::filesystem::exists(link, ec)) {
        std::filesystem::create_directory_symlink(paths.game_data_root, link, ec);
      }
      if (std::filesystem::is_regular_file(link / "default.xex", ec)) {
        paths.game_data_root = link;
      }
      std::fprintf(stderr, "ROTTR game_data_root=%s\n",
                   paths.game_data_root.string().c_str());
    }
    // The guest probes UPDATE:\\TITLEUPDATE.000.tiger and PATCH1.000.tiger
    // at boot and appears to wait past the auto-save notice without them.
    // Mount an update folder as update:\\ when the user has placed the TU
    // files in ROTTR/update (or the game folder's update subfolder, or
    // TITLEUPDATE.000.tiger directly in ROTTR). The xexp patch itself is
    // still ignored by ShiftGlue; this only serves the TU data files.
    paths.update_data_root.clear();
    {
      std::error_code ec;
      const std::filesystem::path candidates[] = {
          std::filesystem::path(kGameFolder) / "update",
          paths.game_data_root / "update",
          std::filesystem::path(kGameFolder),
      };
      for (const auto& candidate : candidates) {
        if (std::filesystem::is_regular_file(
                candidate / "TITLEUPDATE.000.tiger", ec)) {
          paths.update_data_root = candidate;
          break;
        }
      }
    }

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
    // Pre-create the Xbox content layout for this title and verify
    // writability, logging the result for the auto-save diagnosis.
    {
      const std::filesystem::path content =
          paths.user_data_root / "Content" / "0000000000000000" /
          "53510823" / "00000001";
      std::filesystem::create_directories(content, ec);
      const std::filesystem::path probe = paths.user_data_root / ".write_test";
      bool writable = false;
      if (FILE* f = std::fopen(probe.string().c_str(), "wb")) {
        writable = std::fwrite("ok", 1, 2, f) == 2;
        std::fclose(f);
        std::filesystem::remove(probe, ec);
      }
      std::fprintf(stderr, "ROTTR user_data_root=%s writable=%d\n",
                   paths.user_data_root.string().c_str(), writable ? 1 : 0);
    }
    SyncShaderCache(paths.cache_root);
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

// GPU busy % for the HUD. kgsl sysfs load nodes are blocked for apps on
// this device (HUD showed n/a), so sample the KGSL memstore instead, the
// approach Winlator Ludashi 5.0 / Bannerlator use: any client may map the
// memstore read-only (KGSL_PROP_DEVICE_SHADOW); each context entry holds
// start/end-of-pipe timestamps, start != end means work is on the GPU.
// A 1 ms sampler thread turns that into a busy share. -1 when unavailable.
namespace {
struct KgslShadowProp {
  unsigned long gpuaddr;
  size_t size;
  unsigned int flags;
};
struct KgslGetProperty {
  unsigned int type;
  void* value;
  size_t sizebytes;
};
std::atomic<uint64_t> g_gpu_busy_samples{0};
std::atomic<uint64_t> g_gpu_samples{0};
std::atomic<int> g_gpu_sampler_state{0};  // 0 untried, 1 running, -1 unavailable

void StartGpuSampler() {
  int expected = 0;
  if (!g_gpu_sampler_state.compare_exchange_strong(expected, 1)) {
    return;
  }
  std::thread([] {
    const int fd = open("/dev/kgsl-3d0", O_RDWR | O_CLOEXEC);
    if (fd < 0) {
      g_gpu_sampler_state.store(-1);
      return;
    }
    KgslShadowProp shadow{};
    KgslGetProperty prop{2 /*KGSL_PROP_DEVICE_SHADOW*/, &shadow, sizeof(shadow)};
    constexpr unsigned long kIoctlGetProperty = _IOWR(0x09, 0x02, KgslGetProperty);
    if (ioctl(fd, kIoctlGetProperty, &prop) != 0 || shadow.size == 0) {
      close(fd);
      g_gpu_sampler_state.store(-1);
      return;
    }
    void* map = mmap(nullptr, shadow.size, PROT_READ, MAP_SHARED, fd,
                     static_cast<off_t>(shadow.gpuaddr));
    if (map == MAP_FAILED) {
      close(fd);
      g_gpu_sampler_state.store(-1);
      return;
    }
    // Entries are 10 words; word 0 = start-of-pipe, word 2 = end-of-pipe.
    // Ringbuffer entries sit at the end; context entries below them
    // (hardware-scheduled gen8 kernels only write the context entries).
    constexpr size_t kEntryWords = 10;
    const size_t entries = shadow.size / (kEntryWords * sizeof(uint32_t));
    if (entries < 8) {
      g_gpu_sampler_state.store(-1);
      return;
    }
    const auto* mem = static_cast<const volatile uint32_t*>(map);
    const size_t first_ring = entries - 6;
    std::vector<int> live;
    int until_scan = 0;
    for (;;) {
      if (until_scan-- <= 0) {
        live.clear();
        for (size_t id = 1; id < entries && live.size() < 96; ++id) {
          const volatile uint32_t* e = mem + id * kEntryWords;
          if (e[0] != 0 || id >= first_ring) {
            live.push_back(static_cast<int>(id));
          }
        }
        until_scan = 200;
      }
      bool busy = false;
      for (int id : live) {
        const volatile uint32_t* e = mem + static_cast<size_t>(id) * kEntryWords;
        if (e[0] != e[2]) {
          busy = true;
          break;
        }
      }
      if (busy) {
        g_gpu_busy_samples.fetch_add(1, std::memory_order_relaxed);
      }
      g_gpu_samples.fetch_add(1, std::memory_order_relaxed);
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  }).detach();
}
}  // namespace

extern "C" JNIEXPORT jint JNICALL
Java_com_rottr_android_RottrActivity_nativeGpuBusyPercent(JNIEnv*, jclass) {
  StartGpuSampler();
  if (g_gpu_sampler_state.load() < 0) {
    return -1;
  }
  static uint64_t last_busy = 0;
  static uint64_t last_samples = 0;
  const uint64_t busy = g_gpu_busy_samples.load(std::memory_order_relaxed);
  const uint64_t samples = g_gpu_samples.load(std::memory_order_relaxed);
  const uint64_t d_samples = samples - last_samples;
  if (d_samples < 50) {
    return -1;
  }
  const int pct = static_cast<int>((busy - last_busy) * 100 / d_samples);
  last_busy = busy;
  last_samples = samples;
  return pct;
}
#endif
