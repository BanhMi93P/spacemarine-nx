#pragma once

#include <string>
#include <vector>

#include <rex/cvar.h>

#include "game_menu.h"
#include "game_menu_text.h"

namespace sm {

inline void BuildGameMenuRows(std::vector<blur::GameMenuDialog::Setting>& settings, int /*language_row*/,
                              const std::string& /*file*/) {
  for (blur::GameMenuDialog::Setting& s : settings) {
    if (s.key == "banjo_renut_dynamic_resolution_docked") {
      s.default_choice = 1;  // Off by default (locked resolution)
    }
  }

  auto on_off = [] {
    return std::vector<blur::GameMenuDialog::Choice>{
        {blur::GameMenuText(blur::C_ON), "true", "true"},
        {blur::GameMenuText(blur::C_OFF), "false", "false"},
    };
  };

  auto add_row = [&](std::string label, std::string key, bool restart,
                     std::vector<blur::GameMenuDialog::Choice> choices, int default_choice, std::string help,
                     bool always_in_file = true) {
    if (!rex::cvar::GetFlagInfo(key)) {
      return;
    }
    blur::GameMenuDialog::Setting x;
    x.label = std::move(label);
    x.key = std::move(key);
    x.restart = restart;
    x.always_in_file = always_in_file;
    x.choices = std::move(choices);
    x.default_choice = default_choice;
    x.help = std::move(help);
    settings.push_back(std::move(x));
  };

  add_row("FPS Overlay", "banjo_show_fps", false, on_off(), 0,
          "Show the live FPS counter at the top-left corner.");
  add_row("CPU/GPU Profiler", "banjo_show_profiler", false, on_off(), 1,
          "Show the live CPU/GPU frame-time graph and thread usage overlay.");
  add_row("GPU Pass Profiler", "renut_gpu_profile", false,
          {{"Off", "0.0", "0.0"}, {"10s", "10.0", "10.0"}}, 0,
          "Log per-pass GPU timings every 10s to spacemarine_switch.log.");
  add_row("GPU Tiled Cache", "sasrt_gpu_tiled_cache", true, on_off(), 0,
          "Maxwell tiled caching/binning for 720p HDR and depth bandwidth.");
  add_row("Lazy Depth Decompress", "sasrt_gpu_lazy_depth_resolve", true, on_off(), 0,
          "Decompresses depth targets only right before they are read.");
  add_row("XMA Lock-Free", "audio_xma_kick_without_lock", true, on_off(), 0,
          "Lock-free XMA kicks to reduce audio thread contention.");
  add_row("Log Level", "log_level", true,
          {{"Info", "info", "\"info\""}, {"Warn", "warn", "\"warn\""}}, 0,
          "Info writes telemetry logs (async); Warn reduces SD card log volume.");
  add_row("Skip Startup Splash", "sm_skip_startup_intro", true, on_off(), 1,
          "Skip the 4-second splash screen on launch.");
}

inline void RegisterGameMenuRows() {
  blur::SetGameMenuRows(&BuildGameMenuRows);
}

}  // namespace sm
