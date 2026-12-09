// rottr - ReXGlue Recompiled Project

#if defined(__ANDROID__)
// Renames main() to SDL_main() and exports it for SDLActivity.java.
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_system.h>

#include <android/log.h>
#endif

#include <filesystem>
#include <fstream>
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
    }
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
