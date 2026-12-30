// UEFA Euro 2008 PC port, public (offline) build: see offline_setup.h.
#include "offline_setup.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <string>
#include <system_error>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/logging.h>
#include <rex/rex_app.h>
#include <rex/system/gpu_plugin.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

// The settings the ReGPU glue (regpu/src/regpu_graphics_system.cpp) reads by name. Change them in euro2008.toml.
REXCVAR_DEFINE_STRING(euro2008_render, "auto", "Euro2008", "Render resolution: auto, 720p, 1080p, 1440p or 4k");
REXCVAR_DEFINE_INT32(euro2008_msaa, 1, "Euro2008", "Anti-aliasing (MSAA) samples per pixel: 1 (off), 2, 4 or 8 (ReGPU)");
REXCVAR_DEFINE_INT32(euro2008_frame_rate, 60, "Euro2008", "Frame rate limit: 30, 60, 120, 144, 165, 180 or 240");
REXCVAR_DEFINE_BOOL(euro2008_vsync, true, "Euro2008", "VSync: the screen's refresh rate caps the frame rate");
REXCVAR_DEFINE_STRING(euro2008_upscaler, "off", "Euro2008",
                      "Upscaling: off, dlaa, dlss_quality, dlss_balanced, dlss_performance (NVIDIA), fsr_native, fsr_quality, fsr_balanced, fsr_performance (AMD)");
REXCVAR_DEFINE_STRING(euro2008_neural, "off", "Euro2008",
                      "DLSS 5 neural rendering: off, on (fast model) or full (nvngx_dlssnr.dll beside the exe, NVIDIA RTX)");
REXCVAR_DEFINE_STRING(euro2008_framegen, "off", "Euro2008", "Frame generation: off, fsr or dlss (their runtimes beside the exe)");
REXCVAR_DEFINE_STRING(euro2008_wide, "full", "Euro2008", "Screens wider than 16:9: full (the whole screen, a wider view) or 16:9 (between black bars)");
REXCVAR_DEFINE_STRING(euro2008_game_path, "", "Euro2008", "The game files: a folder with default.xex (empty: <exe folder>\\Game)");

namespace euro {
namespace {
std::filesystem::path g_root;

std::string Utf8(const std::filesystem::path& p) {
  const auto u8 = p.u8string();
  return std::string(u8.begin(), u8.end());
}

bool HasGame(const std::filesystem::path& p) {
  std::error_code ec;
  return !p.empty() && std::filesystem::is_regular_file(p / "default.xex", ec);
}

// Is this key set in euro2008.toml (by the player)?
bool InToml(const std::string& key) {
  static const std::string text = [] {
    std::ifstream in(rex::filesystem::GetExecutableFolder() / "euro2008.toml");
    std::string all = "\n";
    for (std::string l; std::getline(in, l);) all += l + "\n";
    return all;
  }();
  return text.find("\n" + key + " ") != std::string::npos || text.find("\n" + key + "=") != std::string::npos;
}

// Keyboard: a football layout for every key the player did not set (keybind_<id> in euro2008.toml). The controller works beside it.
void ApplyKeys() {
  static const char* const kKeys[][2] = {
      {"lstick_up", "W,Up"}, {"lstick_down", "S,Down"}, {"lstick_left", "A,Left"}, {"lstick_right", "D,Right"},
      {"a", "J"}, {"b", "K"}, {"x", "L"}, {"y", "I"}, {"right_trigger", "Space"}, {"left_trigger", "Q"},
      {"left_shoulder", "E"}, {"right_shoulder", "R"}, {"dpad_up", "1"}, {"dpad_down", "2"}, {"dpad_left", "3"}, {"dpad_right", "4"},
      {"lstick_press", "F"}, {"rstick_press", "H"}, {"start", "Return"}, {"back", "Backspace"},
      {"rstick_up", "Numpad8"}, {"rstick_down", "Numpad2"}, {"rstick_left", "Numpad4"}, {"rstick_right", "Numpad6"}};
  if (!InToml("mnk_mode")) rex::cvar::SetFlagByName("mnk_mode", "true");
  for (const auto& k : kKeys)
    if (const std::string id = std::string("keybind_") + k[0]; !InToml(id)) rex::cvar::SetFlagByName(id, k[1]);
}

// Render size (euro2008_render): the renderer starts at 1x / 2x / 3x of 1280x720; "auto" goes by the screen's height.
void ApplyRender() {
  std::string r = REXCVAR_GET(euro2008_render);
#if defined(_WIN32)
  if (r != "720p" && r != "1080p" && r != "1440p" && r != "4k") {
    DEVMODEW m{};
    m.dmSize = sizeof m;
    const int h = EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &m) ? int(m.dmPelsHeight) : 1080;
    r = h <= 900 ? "720p" : h <= 1600 ? "1440p" : "4k";
  }
#endif
  rex::cvar::SetFlagByName("resolution_scale", r == "720p" ? "1" : r == "4k" ? "3" : "2");
}
}  // namespace

void SetSetupFonts(ImFont*, ImFont*) {}
void LoadUiFonts(ImFontAtlas*, ImFont** body, ImFont** title) {
  if (body) *body = nullptr;   // ImGui's own font
  if (title) *title = nullptr;
}

void ConfigurePaths(rex::PathConfig& paths) {
  g_root = rex::filesystem::GetExecutableFolder();
  if (paths.game_data_root.empty()) {   // --game_data_root on the command line wins
    std::filesystem::path game = std::filesystem::u8path(std::string(REXCVAR_GET(euro2008_game_path)));
    if (!HasGame(game)) game = g_root / "Game";
    paths.game_data_root = game;
  }
  if (rex::cvar::Query<std::string>("user_data_root").empty()) paths.user_data_root = g_root / "userdata";
  if (rex::cvar::Query<std::string>("cache_root").empty()) paths.cache_root = paths.user_data_root / "cache";
  // ReGPU reads its cache folder from these cvars
  rex::cvar::SetFlagByName("user_data_root", Utf8(paths.user_data_root));
  rex::cvar::SetFlagByName("cache_root", Utf8(paths.cache_root));
}

void ApplyStartSettings(rex::RuntimeConfig& config) {
#if defined(_WIN32)
  _putenv_s("REGPU_NO_OVERLAY", "1");   // ReGPU's shader compiler panel stays off
  // Flags share one texture slot: every dword of a texture is hashed, or the last country's flag stays on the screen
  if (!std::getenv("REGPU_FULL_CONTENT_HASH")) _putenv_s("REGPU_FULL_CONTENT_HASH", "1");
  std::error_code ec;
  const bool regpu = std::filesystem::exists(rex::filesystem::GetExecutableFolder() / "rexgpu-regpu.dll", ec);
  if (regpu && (config.gpu_plugin.empty() || config.gpu_plugin == "regpu")) {
    config.gpu_plugin = "regpu";
    rex::cvar::SetFlagByName("gpu_plugin", "regpu");
    rex::cvar::SetFlagByName("gpu_backend", "d3d12");
  }
#endif
  if (config.gpu_plugin.empty()) config.gpu_plugin = "xenos";
  // ReGPU's own cvars (resolution_scale, anisotropic_override) exist once its DLL is loaded
  if (config.gpu_plugin == "regpu" && !config.graphics) {
    config.graphics = rex::system::LoadGpuPlugin("regpu", "d3d12");
    if (config.graphics) {
      ApplyRender();
      if (!InToml("anisotropic_override")) rex::cvar::SetFlagByName("anisotropic_override", "5");   // 16x
    } else {
      REXLOG_ERROR("[euro2008] rexgpu-regpu.dll did not load");
    }
  }
  ApplyKeys();
  rex::cvar::SetFlagByName("vsync", REXCVAR_GET(euro2008_vsync) ? "true" : "false");
  rex::cvar::SetFlagByName("video_mode_refresh_rate", std::to_string(std::clamp(int(REXCVAR_GET(euro2008_frame_rate)), 30, 240)));
  REXLOG_INFO("[euro2008] offline build: renderer {}", config.gpu_plugin);
}

rex::PathConfig FinalizePaths(const rex::PathConfig& defaults) {
  rex::PathConfig paths = defaults;
  if (!HasGame(paths.game_data_root))
    REXLOG_ERROR("[euro2008] no default.xex in {}: put the game's files there (README.md)", Utf8(paths.game_data_root));
  else
    REXLOG_INFO("[euro2008] game files: {}", Utf8(paths.game_data_root));
  rex::cvar::SetFlagByName("euro2008_game_path", Utf8(paths.game_data_root));
#if defined(_WIN32)
  // the ReGPU glue's first-start shader search reads the game from here
  SetEnvironmentVariableW(L"EURO2008_GAME_DIR", paths.game_data_root.wstring().c_str());
#endif
  return paths;
}

void CreateSetupUi(rex::ui::ImGuiDrawer*, std::function<rex::input::InputSystem*()>, std::function<void()>) {}
bool SetupUiBlocksInput() { return false; }
void NotePresent() {}

}  // namespace euro
