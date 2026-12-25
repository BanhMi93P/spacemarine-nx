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

  auto full_med_off = [] {
    return std::vector<blur::GameMenuDialog::Choice>{
        {"Full", "Full", "\"Full\""},
        {"Reduced", "Reduced", "\"Reduced\""},
        {blur::GameMenuText(blur::C_OFF), "Off", "\"Off\""},
    };
  };

  auto add_row = [&](std::string label, std::string key, bool restart,
                     std::vector<blur::GameMenuDialog::Choice> choices, int default_choice, std::string help,
                     bool always_in_file = false, bool apply_on_close = false) {
    if (!rex::cvar::GetFlagInfo(key)) {
      return;
    }
    blur::GameMenuDialog::Setting x;
    x.label = std::move(label);
    x.key = std::move(key);
    x.restart = restart;
    x.apply_on_close = apply_on_close;
    x.always_in_file = always_in_file;
    x.choices = std::move(choices);
    x.default_choice = default_choice;
    x.help = std::move(help);
    settings.push_back(std::move(x));
  };

  // --- Resolution Scaling & Upstream Upscalers ---
  add_row("Upscaler", "banjo_renut_upscale_filter", false,
          {{"Bilinear", "0", "0"},
           {"MAKO", "6", "6"},
           {"FSR 1 Full", "2", "2"},
           {"FSR 1 Lite", "5", "5"},
           {"Bicubic", "1", "1"},
           {"Nearest", "3", "3"}},
          0, "3D internal resolution upscale filter to 720p/1080p display (live).");

  add_row("MAKO Fast Mode", "renut_mako_fast", false, on_off(), 0,
          "MAKO 8-tap fast mode with flat-region bypass (live).");

  add_row("MAKO Sharpness", "renut_mako_sharpness", false,
          {{"0.0", "0.0", "0.0"}, {"0.1", "0.1", "0.1"}, {"0.2", "0.2", "0.2"}, {"0.3", "0.3", "0.3"},
           {"0.4", "0.4", "0.4"}, {"0.5", "0.5", "0.5"}, {"0.6", "0.6", "0.6"}, {"0.7", "0.7", "0.7"},
           {"0.8", "0.8", "0.8"}, {"0.9", "0.9", "0.9"}, {"1.0", "1.0", "1.0"}},
          8, "MAKO Scaler sharpening strength (0.0 to 1.0, live).");

  add_row("FSR Sharpness", "renut_fsr_sharpness", false,
          {{"0.0", "0.0", "0.0"}, {"0.2", "0.2", "0.2"}, {"0.4", "0.4", "0.4"},
           {"0.6", "0.6", "0.6"}, {"0.8", "0.8", "0.8"}, {"1.0", "1.0", "1.0"}},
          1, "FSR 1 RCAS sharpness attenuation in stops (0.0 = max crisp, live).");

  // --- Frame Generation (LSFG / lsfg-deko3d) ---
  add_row("LSFG Frame Gen", "renut_lsfg_mode", false,
          {{"Off", "0", "0"},
           {"30 x2 (60fps)", "1", "1"},
           {"25 x2 (50fps)", "2", "2"},
           {"20 x2 (40fps)", "3", "3"}},
          0, "Lossless Scaling x2 frame gen (live; requires Frame Cap Off/60). Auto-compiles Lossless.dll once.",
          true);

  add_row("LSFG Quality", "renut_lsfg_performance", false,
          {{"Performance", "true", "true"}, {"Quality", "false", "false"}},
          0, "Performance (recommended; Quality is heavy and needs GPU OC) (live).");

  add_row("LSFG Motion Detail", "renut_lsfg_flow", false,
          {{"Full", "1", "1"}, {"Half", "2", "2"}, {"Quarter", "4", "4"}},
          2, "Optical flow resolution scale: Quarter is fastest on Switch (live).");

  add_row("LSFG Size (Handheld)", "renut_lsfg_height_handheld", false,
          {{"640x360", "360", "360"},
           {"852x480", "480", "480"},
           {"960x540", "540", "540"},
           {"1280x720", "720", "720"}},
          2, "Handheld generated frame size: 540p matches native render (4.0ms); 480p/360p also supported (live).");

  add_row("LSFG Size (Docked)", "renut_lsfg_height_docked", false,
          {{"640x360", "360", "360"},
           {"960x540", "540", "540"},
           {"1280x720", "720", "720"},
           {"1920x1080", "1080", "1080"}},
          2, "Docked generated frame resolution (live).");

  // --- Shadows & Motion Blur ---
  add_row("World Shadow Res", "sm_world_shadow_res", false,
          {{"Full (800)", "Full", "\"Full\""}, {"Med (533)", "Medium", "\"Medium\""}, {"Off", "Off", "\"Off\""}},
          0, "Sun/world shadow cascade resolution (applies live on menu close).", false, true);

  add_row("Char Shadow Res", "sm_local_shadow_res", false,
          {{"Full (512)", "Full", "\"Full\""}, {"Med (341)", "Medium", "\"Medium\""}, {"Off", "Off", "\"Off\""}},
          0, "Character/NPC/local shadow resolution (applies live on menu close).", false, true);

  add_row("Shadow Casters", "sm_shadow_casters", false,
          {{"All", "All", "\"All\""},
           {"World Only", "World", "\"World\""},
           {"Characters", "Characters", "\"Characters\""},
           {"No Small Props", "NoProps", "\"NoProps\""},
           {"Off", "Off", "\"Off\""}},
          0, "Which objects cast dynamic shadows (live).");

  add_row("Motion Blur", "sm_motion_blur", false, full_med_off(), 0,
          "Camera & object motion blur (Reduced skips per-object blur, live).");

  // --- 12 Hidden Graphics / CPU / GPU Optimizations ---
  add_row("1. SSAO", "sm_ssao", false, on_off(), 0,
          "Screen-space ambient occlusion pass (live, high GPU gain).");

  add_row("2. Post Precision", "renut_post_process_precision", false,
          {{"High (16-bit)", "High", "\"High\""}, {"Game (8-bit)", "Game", "\"Game\""}},
          0, "Post-processing precision (applies live on menu close).", false, true);

  add_row("3. Bloom", "sm_bloom", false, full_med_off(), 0,
          "HDR bloom & glare pass (live).");

  add_row("4. Distortion FX", "sm_distortion", false, on_off(), 0,
          "Screen-space heat haze & plasma distortion effects (live).");

  add_row("5. Depth of Field", "sm_dof", false, on_off(), 0,
          "Depth of field blur pass (live).");

  add_row("6. Skin SSS Blur", "sm_skin_blur", false, on_off(), 0,
          "Character skin subsurface scattering blur pass (live).");

  add_row("7. Aniso Filter", "banjo_renut_anisotropy_cap", true,
          {{"Game", "0", "0"}, {"4x", "4", "4"}, {"2x", "2", "2"}, {"Off", "1", "1"}},
          0, "Cap maximum anisotropic texture filtering (* restart required).");

  add_row("8. World Occ Blur", "sm_wocc_blur", false, on_off(), 0,
          "World ambient occlusion blur pass (live).");

  add_row("9. Decals", "sm_decals", false, on_off(), 0,
          "Screen-space projected blood & scorch decals (live).");

  add_row("10. Soft Particles", "sm_particles", false, full_med_off(), 0,
          "Soft particle & explosion FX complexity (live, heavy explosion gain).");

  add_row("11. Cloth Physics", "sm_cloth", false, on_off(), 0,
          "Havok character/banner cloth simulation jobs (live, strong CPU gain).");

  add_row("12. Texture Quality", "sm_texture_quality", true,
          {{"Full", "Full", "\"Full\""}, {"Half", "Half", "\"Half\""}},
          0, "Drop mip 0 on mipmapped textures to save bandwidth (* restart required).");

  // --- Debug & Performance Overlays ---
  add_row("FPS Overlay", "banjo_show_fps", false, on_off(), 0,
          "Show the live FPS counter at the top-left corner.", true);
  add_row("CPU/GPU Profiler", "banjo_show_profiler", false, on_off(), 1,
          "Show the live CPU/GPU frame-time graph and thread usage overlay.", true);
  add_row("GPU Pass Profiler", "renut_gpu_profile", false,
          {{"Off", "0.0", "0.0"}, {"10s", "10.0", "10.0"}}, 0,
          "Log per-pass GPU timings every 10s to spacemarine_switch.log.", true);
  add_row("GPU Tiled Cache", "sasrt_gpu_tiled_cache", true, on_off(), 0,
          "Maxwell tiled caching/binning for 720p HDR and depth bandwidth (* restart).", true);
  add_row("Lazy Depth Decompress", "sasrt_gpu_lazy_depth_resolve", true, on_off(), 0,
          "Decompresses depth targets only right before they are read (* restart).", true);
  add_row("XMA Lock-Free", "audio_xma_kick_without_lock", true, on_off(), 0,
          "Lock-free XMA kicks to reduce audio thread contention (* restart).", true);
  add_row("Gameplay Controls", "sm_remap_gameplay_buttons", true,
          {{"Switch Combat", "true", "true"}, {"Xbox Combat", "false", "false"}}, 0,
          "Y=Strike, X=Stun, A=Use/Execute, B=Evade/Jump Pack; keeps Switch A=Confirm/B=Back in menus (* restart).",
          true);
  add_row("Log Level", "log_level", true,
          {{"Info", "info", "\"info\""}, {"Warn", "warn", "\"warn\""}}, 0,
          "Info writes telemetry logs (async); Warn reduces SD card log volume (* restart).", true);
}

inline void RegisterGameMenuRows() {
  blur::SetGameMenuRows(&BuildGameMenuRows);
}

}  // namespace sm
