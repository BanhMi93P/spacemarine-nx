# `spacemarine-nx` Bug & Fix Log

## 1. Switch `deko3d` Gameplay Red/Blue Channel Swap (3D Color Grading LUT)
- **Symptom:** Title screen initially rendered true colors, then on reload/Mission 1 combat the entire 3D scene swapped Red and Blue channels (Titus's Ultramarine blue armor turned orange-yellow, Ork red armor/blood turned blue) while the 2D HUD health bar remained true red.
- **Root Cause:**
  1. Space Marine renders its `32×32×32` 3D Color Grading LUT (`40F142E0`) into a `32×1024` 2D EDRAM resolve target (`40F15684`) and syncs it via `SyncResolve2DTo3DLocked` (`app/src/renut_engine/gpu/render/textures.cpp`).
  2. `src2d` (`ResolveTarget`) is a color render target stored in `RGBA` order (`view_swap_red_blue = true`), while `dst3d` (`BindTextureLocked`) is sampled as a guest `BGRA` texture (`view_swap_red_blue = false`, swizzle swaps R ↔ B in shader view).
  3. `SyncResolve2DTo3DLocked` copied raw `u32` texels without reconciling `src2d.view_swap_red_blue != dst3d.view_swap_red_blue`, did not materialise handed-over targets (`MaterialiseHandOverLocked(src2d)`), and `RefreshBindingLocked` allowed subsequent guest-memory re-checks (`fx.slot_texture = true`) to overwrite `dst3d` initially.
- **Fix:**
  - `app/src/renut_engine/gpu/render/textures.h`: added `bool resolve_3d_source = false` to `BindEffects` and declared `MaterialiseHandOverLocked(HostTexture &dest)`.
  - `app/src/renut_engine/gpu/render/draw.cpp`: implemented `MaterialiseHandOverLocked` calling `MaterialiseLocked(dest, false)`.
  - `app/src/renut_engine/gpu/render/textures.cpp`: called `MaterialiseHandOverLocked(src2d)` in `SyncResolve2DTo3DLocked`, swapped R/B bytes when `src2d.view_swap_red_blue != dst3d.view_swap_red_blue`, set `fx->resolve_3d_source = true` & `fx->slot_texture = !depth_source && !resolve_3d_source` in `BindTextureLocked`, and bypassed guest-RAM refresh in `RefreshBindingLocked` when `fx.resolve_3d_source` is true.
- **Verification:** `emu_rb_fix` logged `swap=1 -> swap=0, swap_rb=1, dst corners 000=FF030303 R=FFFC0303 G=FF03FC03 B=FF0303FC`; screenshots `captura_008_0121s.png` and `captura_009_0136s.png` show true Ultramarine blue armor, crimson blood, peach skin, green Orks, and red HUD.

## 2. Switch `deko3d` Diagonal Black/Olive Vertex Strips
- **Symptom:** Diagonal vertex-explosion strips across 3D geometry on Switch `deko3d`.
- **Root Cause:** Bisected to `sasrt_gpu_clip_spec = true` (`pass_clipspec`, shader specialization constant `929`).
- **Fix:** Set `sasrt_gpu_clip_spec = false` in `W:\output\spacemarine-nx\spacemarine-nx.toml` (and presets). Verified 0 strips in `emu_strip2`, `emu_rb_fix`, `emu_rb_handover`, and `emu_opt1`.

## 3. Startup Splash Using `installer.png` Instead of `startup.png`
- **Symptom:** On Switch launch, the 4-second `SmStartupDialog` intro screen showed `installer.png` (Update/DLC installer background) because `DrawIntro` and `DrawInstalling` shared `kSmInstallerPng`.
- **Fix:** Copied `W:\startup.png` (`1280×720`, `1,558,556` B) -> `app/assets_ui/startup.png`, updated `tools/gen_embedded_assets.py`, `app/CMakeLists.txt`, and `app/src/sm_startup_overlay.cpp` (`DrawIntro` now uses `sm_assets::kSmStartupPng`, `DrawInstalling` retains `sm_assets::kSmInstallerPng`), and regenerated `app/generated/sm_embedded_assets.{h,cpp}`.

## 4. `nacptool` UTF-8 Mangling (`"Bánh Mì"`) & Switch Profile Log Paths
- **Fix:** Added `tools/fix_nacp_utf8.py` invoked by `sdk/cmake/rexglue_switch.cmake` to patch all 12 NACP author entries with UTF-8 `"Bánh Mì"`; updated `tools/run_ryujinx.ps1` to archive `rex_profile.log`, `rex_stderr.log`, and `banjo_profiler.log` from `sdcard/switch/`.
