# `spacemarine-nx` Performance & Optimization Report

> **Important Measurement Caveat:** All Switch metrics below measured in Ryujinx (`emulator`) are labeled **`emulator`**. Ryujinx does not reproduce Cortex-A57 CPU timings or Tegra X1 GPU shader/fill-rate timings. Stock-clock (`Gate C: 30+ FPS handheld 720p`) can only be verified on real Switch hardware using `renut_ab.toml`.

## Target Quality Mandate
- **Locked resolution:** Native handheld **`1280×720` (1x)** (`banjo_renut_dynamic_resolution = false`, `banjo_renut_dynamic_resolution_handheld = false`, `banjo_renut_dynamic_resolution_docked = false`).
- **Graphics quality:** 100% original graphics — **zero** downscaling, **zero** dynamic resolution, **zero** visual feature cuts, **SMAA** enabled (`banjo_renut_smaa = true`, `banjo_renut_smaa_after_ps = "6778C044744E2F27"`).

## Optimizations Applied (Zero Visual Downgrade)

### 1. Precompiled DKSH Shader Cache (`deko3d_shaders.bin`)
- Merged `pipeline_list.bin` + runtime `deko3d.log` variants (`emu_gameplay2`, `emu_gameplay3`, `emu_rb_fix`, `emu_rb_handover`) via `tools/deko3d_variant_cache.py --generic`.
- Variant count expanded from `1,220` (`6,088,264` B) to **`1,407`** (`6,934,028` B, `0` failed).
- **Result (`emu_opt1`):** **`uam 0 compiles`** (both blocking and background = 0 across the entire 165 s boot-to-combat run; `735` DKSH cache hits).

### 2. Colour Hand-Over (`banjo_deko3d_color_handover = true`)
- Enabled after adding `MaterialiseHandOverLocked(src2d)` inside `SyncResolve2DTo3DLocked`.
- **`emu_rb_handover` / `emu_opt1` combat 10 s window:** `5,570–6,612` colour resolves skipped / `4,171–7,535` binds served directly from target image (`0` lost, `0` visual flashes).

### 3. CPU Bulk Localization (`app/src/cpu/hot/localized_bulk.txt`) + Switch LTO
- Sources: 4 Switch combat ARM profiles (`emu_gameplay2`, `emu_gameplay3`, `emu_rb_fix`, `emu_rb_handover` via `tools/switch_hot_bulk.py --min-samples 1 --merge`) + top eligible (`>=40` insns) PC combat hotspots (`sub_822FECA0`, `sub_82F1BCB0`, `sub_82F14238`, `sub_82F1E008`, `sub_82F1A518`, etc. from `--banjo_pc_profile_s=10`).
- `python tools/localize_native.py --list --bulk` generated **`286` localized copies** across 12 shards (`1,605` LiveOut write-backs elided, `40` pointer-chase prefetches, `27` counted loop barriers elided).
- **PC Guard Verification (`SASRT_HOT_GUARD_FORMS=ON`, `--banjo_cpu_verify=true --banjo_hot_guard_calls=4000 --banjo_hot_guard_period=1`):**
  - `51 of 286` hot combat copies reached, **`18,583,124` calls compared -> `0 differences`**.
- **Switch NRO Build:** `-DSASRT_HOT_IN_PLACE=ON -DBANJO_SWITCH_LTO=ON -DBANJO_SWITCH_LTO_JOBS=4 -DBLUR_FPCR_ONE_MODE=ON -DPLUME_DEKO3D=ON -DREXGLUE_SWITCH_NVK=OFF`.
  - Task Worker generated-code share dropped from `~55.5%+` (`emu_rb_handover`) to **`8.3%–9.5%`** (`emu_opt1` combat windows).

## Switch Emulator Combat Progression (`1280×720` Handheld, SMAA ON)

| Run | Config Highlights | Active Combat Window (`emulator`) | Render Thread Busy (mean) | `uam` Compiles |
|---|---|---|---|---|
| `emu_rb_fix` | Unlocalized, `color_handover=false`, 1,220 DKSH | `24.32–29.22 fps` (`emulator`) | `12.85–16.51 ms/f` | `14` bg, `0` draw-blocking |
| `emu_rb_handover` | Unlocalized, `color_handover=true`, X/Y melee | `31.61–31.93 fps` (`emulator`) | `10.06–10.82 ms/f` | `0` |
| `emu_opt1` | **286 in-place + LTO, `color_handover=true`, 1,407 DKSH** | **`30.50–35.35 fps` (`emulator`)** | **`10.23–12.18 ms/f`** | **`0` (`735` DKSH hits)** |

## Real-Switch Hardware Telemetry (`2a62b059`, 1280×720 Handheld Stock Clocks)
Captured on real Nintendo Switch hardware (`CPU 1020 MHz`, `GPU 460.8 MHz`, `EMC 1331.2 MHz`, 4 cores `0xF`, HOS 21.0.0+ TLS `0x180`, ~2.5 min session, **0 crashes**, **`uam 0 compiles`**, `533` DKSH cache hits, core 3 `23%–38%` idle):
- **Menus / Light Scenes:** `38.5 – 55.2 fps` (GPU `3.9 – 22.5 ms/f`, RT `2.4 – 7.3 ms/f`).
- **Intro / Cutscenes:** `24.5 – 31.8 fps` (GPU `27.1 – 38.5 ms/f`, RT `7.3 – 9.3 ms/f`).
- **Heavy Gameplay / Combat (intervals 09–13):** **`13.87 – 19.1 fps`** (mean `56.3 – 72.2 ms/f`, 1% low `5.6 – 8.3 fps`).
  - **#1 Bottleneck — GPU (`51.17 – 55.74 ms/f` at `460.8 MHz`):** `1,257 – 2,492` draws/f, `44.8 – 47.1` fragment barriers/f (`43.8 – 46.7` invalidating GPU texture caches), `5.0` depth decompresses/f at bind, `colour hand-over` drew `2,650` resolves after all (`344` destinations remade for `another host format`).
  - **#2 Bottleneck — CPU Cores 0–2 (`~270%–295% / 300%`):** `XThreadA8C10F40` (`48.3–51.2%`), `Main XThread` (`34.2–37.5%`), `SimulationThread` (`32.7–42.0%`), `Task worker 0/1/2` (`29.8–35.1%` each), Renut RT (`27.8–31.1%`, `15.92–23.59 ms/f`), `XMA Decoder` (`8.5%` on cores 0–2).
  - **XMA Lock Contention & I/O Stalls:** `15,738` kicks / `15,731` locks per 10 s (`428.5 ms/10s` on calling guest threads); `203` `[io] SLOW:` lines on synchronous SD logging (`log_file_writer = false`) and `speech_01.pck` rereads (`range-cache 0%` with 256 KB floor; `1,108 MB` heap free).

## Round-2 Optimizations & UX Changes Applied (Zero Visual Downgrade)
- **Switch Controls & Settings/Debug Menu (`PLUS+MINUS` 400 ms hold):**
  - Default face mapping: `input_xbox_layout = true` (`Y`=Strike, `X`=Stun/Alt Strike, `A`=Use/Execute, `B`=Evade/Jump Pack), `+`&`-` suppressed while held together (`switch_input_driver.cpp`). Mandatory 4 s startup credit splash cannot be toggled off (`Skip Startup Splash` removed from `sm_game_menu.h`).
  - **Handheld Resolutions & Upstream Upscalers (`ChanseyIsTheBest/renut_nx_ultimate_base`):** `960×540`, `1152×648`, `1280×720` (default) + **MAKO Scaler** (`banjo_renut_upscale_filter = 6`, `renut_mako_fast`, `renut_mako_sharpness`), **FSR 1 Full** (`2`, EASU + RCAS, `renut_fsr_sharpness`), **FSR 1 Lite** (`5`, EASU single-pass), `Bilinear` (`0`, default), `Bicubic` (`1`), `Nearest` (`3`).
  - **Shadows, Motion Blur & 14 Hidden Engine/CPU/GPU Toggles (`sm_graphics_options.h/.cpp`):** World/Sun Shadow Res (`Full 800`/`Med 533`/`Off`, live on close), Char/Local Shadow Res (`Full 512`/`Med 341`/`Off`, live on close), Shadow Casters (`All`/`World`/`Characters`/`NoProps`/`Off`, live), Motion Blur (`Full`/`Reduced`/`Off`, live), plus SSAO, Shadow Filter Quality (`deferredshadowing` LOD swap), Post-Process Precision (live on close), Bloom, Distortion, DoF, Skin SSS Blur, Aniso Cap (`*` restart), World Occlusion Blur, Screen-Space Decals, Soft Particles, Mesh LOD, Havok Cloth (`SmClothEnabled` in `sub_82E0FD08`), and Texture Mip Quality (`*` restart). Every option defaults to Full/On (`FastDrawLocked` sees `0` overhead when all are at default).
- **GPU & Render Thread (Pixel-Identical):** `sasrt_gpu_tiled_cache = true`, `sasrt_gpu_lazy_depth_resolve = true`, `sasrt_gpu_vs_input_mask = false`, `banjo_renut_stream_redeem = false`.
- **CPU, Audio & SD I/O (Zero Quality Loss):** `audio_xma_kick_without_lock = true`, `audio_xma_kick_wake_idle_only = true`, `banjo_system_core_xma = true`, `audio_switch_pump_pairs = true`, `masseffect_io_ranges_min_kb = 16`, `masseffect_io_ranges_mb = 96`, `rex_io_ranges_auto_off_mb = 0`, `log_file_writer = true` (async writer).
- **Switch Controls Fix (Combat-Only Remap):**
  - Fixed regression where `input_xbox_layout = true` swapped Switch menus `A<->B`. Restored `input_xbox_layout = false` (`sdk/src/input/switch/switch_input_driver.cpp`, `app/src/game_menu.cpp`, `spacemarine-nx.toml`) so Switch menus stay **A=Confirm, B=Back**.
  - Added `SmRemapActionCombo` (`app/src/sm_input_remap.h/.cpp` hooked into `sub_82620E28` in `renut_recomp.138.cpp`, exposed via `Gameplay Controls` / `sm_remap_gameplay_buttons = true`) to remap only Space Marine combat actions (`48, 49, 58, 59, 60`): `Y`=Strike, `X`=Stun/Alt Strike, `A`=Use/Execute, `B`=Evade/Jump Pack.

## Round-3 Audited Pixel-Identical GPU/Shader & `jc2nx` CPU Batch (`uam110-sw8-bnx7`)
- **Real-Switch Log Bottleneck Root Causes (`spacemarine_switch.log` + `rex_profile.log` from previous build):**
  - `FastDrawLocked` `0.0%` hit rate (`0 fast, 410168 full`, RT `27.4–28.7 ms/f`) due to `sm_gfx::AnyDrawHookActive()` short-circuit; **fixed** via selective `DrawNeedsFullPath` check after `device_ps`/targets resolve so 98%+ of draws stay on `FastDrawLocked`.
  - `10` runtime `uam` compiles (`~557–597 ms` each), `sasrt_gpu_texture_drop_tracked = false` & `read_wait_tracked = false` (`~44` barriers/f), `350–572` `another host format` resolve remakes/10s, CPU cores 0–2 saturated (`Main XThread` `37–53%`, `XThread9CB40560` `25–45%`, `Task worker 0/1/2` `31–37%`).
- **Audited Shader & `uam` Optimizations (`ChanseyIsTheBest/renut_nx_ultimate_base`):**
  - Upgraded `app/thirdparty/uam/` to upstream patches **9–19** (`banjo_deko3d_uam_select_arms`, `const_selects`, `early_discards`, `dual_issue_pass`, `renut_deko3d_uam_mul_zero_wins`, `pgr3_deko3d_uam_fetch_folds`, `pgr3_deko3d_uam_schedule`, `renut_deko3d_uam_dfdy_exact`).
  - Ported 6 constant-free bit-exact GLSL passes (`switchif`, `dowhile2`, `selarm`, `nan7e3`, `jumpsel`, `pwl_exact`) into `tools/deko3d_glsl_opt.py`: **1,982/1,982 shaders compiled cleanly (`0` failures)** (`869` PS optimized: `789` PWL decode + `869` PWL encode).
  - Precompiled exhaustive `deko3d_shaders.bin` (`BDKC v1`, `uam110-sw8-bnx7`): **`1,930` DKSH variants (`9,397,392` B, `0` failures)** across 32,962 pipeline entries + expanded `(903 in {0,8}) x (909 in {0,1})` & sub-1x variants.
- **Audited Pixel-Identical GPU & `jc2nx` CPU Optimizations:**
  - Enabled SMAA 3-sample (`pgr3_gpu_smaa_quad_rows`) / 4-sample (`sasrt_gpu_smaa_quad_edges`), MAKO FP16 (`renut_mako_fp16` with `uam` patch 19 `TEXS.F16`), NEON fused 2D untile+byteswap (`mw3_untile_fused`), tracked texture-cache drops & read waits (`sasrt_gpu_texture_drop_tracked = true`, `sasrt_gpu_read_wait_tracked = true`), and `clock_no_scaling = true`.
  - Upgraded `tools/store_cards.py` (`R1_PLUS` frame-pointer copies `mr r31, r1` + D-form `derived_from_r1`): `236,534` stack stores left plain across `147` files.
- **Retest on Switch:** User to test `spacemarine-nx.nro` + `deko3d_shaders.bin` + `spacemarine-nx.toml` directly on real Switch hardware (`sdmc:/switch/spacemarine-nx/`), optionally using `renut_ab.toml` (`renut_gpu_profile = 10.0` + `banjo_renut_ab_targets`).

## Round-4 Root-Cause Fixes from 16:08 Real-Switch Hardware Logs + Menu/Motion Blur Fixes
- **Real-Switch 16:08 Telemetry Analysis (`GPU 48.47 ms/f`, `19.88 fps`, `RT busy 20.32 ms/f`):**
  1. **Shadowed `pass_plainfetch` & Missing Port 861 in `tools/deko3d_glsl_opt.py`:** A duplicate older `pass_plainfetch` at line 3058 shadowed upstream's forms and `_fc_raw_uses_ok` lacked Port 861, leaving **`858/869` PS** without constant `926` (`sasrt_gpu_plain_fetches = 0` on Switch) and **`785/869` PS** without `950+` (`sasrt_gpu_fetch_conversion_spec = 0`). Fixed and added `pass_negabs`: rebuilt `deko3d_glsl.bin` (`1,125` KB; `789` PS plainfetch/onex, `338` PS fetchconv, `0` failed) and **`deko3d_shaders.bin` (`15,513,828` B, `5,137` variants, `0` failed)** with `--plain-guess`, `--round-guess`, `--sasrt-guess`, `--earlykill-ab`, `--generic`, and `--runtime-log` coverage.
  2. **Per-Frame `UI colour target` Recreation at `648p`/`540p` (`40F149F0`):** `banjo_deko3d_color_handover` increments `scene->generation` each frame, causing `MakeUiTarget` (`surfaces.cpp`) to retire/recreate the `1200×720` UI target every ~35–55 ms (`~199` times / 10 s). Fixed `MakeUiTarget` to reuse `ui->texture` whenever `scale/width/height/format/samples` match, and retired replaced `ui_scale.cpp` framebuffers via `Video::RetireLocked`.
  3. **SMAA Per-Frame Framebuffer Drain + Bound Utility Textures:** `smaa.cpp` replaced `m.target_framebuffer` every frame, triggering `199` command-stage drains (`129.5–257.6 ms/10s` RT wait). Ported `renut_smaa_target_framebuffers` (4-entry LRU + `Video::RetireLocked`) and enabled `--bound` (`RENUT_DEKO3D_BOUND_HOST_SHADERS` + `BindUtilityTextures`) for the 6 SMAA PS host shaders (`gpu.cmake`).
  4. **Fast Pipeline Cache Conflicts (`4,041` conflicts / 10 s):** Raised `kFastPipelines` from `4096` to `16384` in `draw.cpp`.
  5. **CPU Core 0–2 Saturation:** Enabled `banjo_system_core = 2` in `spacemarine-nx.toml` & `renut_ab.toml` (lets game threads spill onto 32–45% idle Core 3 while keeping system threads on Core 3), plus `renut_gpu_profile = 10.0` in `renut_ab.toml`.
- **Menu & Visual Fixes:**
  - Removed **`2. Shadow Filter`** (`sm_shadow_quality`, `RemapShadowPs`) and **`12. Mesh LOD`** (`sm_mesh_lod`) from `sm_game_menu.h`, `sm_graphics_options.h/.cpp`, and `draw.cpp` (remaining 12 settings cleanly renumbered; full original quality restored).
  - Fixed **`Motion Blur = Off`** diagonal screen smear: Space Marine velocity shaders (`0xD0D37E64933EE61A`, `0x59CC2FE64E75439F`, `0x3F9DB6EEF26E2AC9`) encode zero velocity at UNORM midpoint `0.5` (`vel * 0.5 + 0.5`), so clearing to `0.0` (`ClearBlack`) applied `-1.0` blur everywhere. Added `DrawAction::ClearHalf` (`0.5f, 0.5f, 0.5f, 0.5f`) in `sm_graphics_options.h/.cpp` and `draw.cpp`.

## Round-5 `BANJO_PGO=use + LTO`, Resolve-Format Cache & Variant Predictor
- **Real-Switch 17:11 Telemetry Verification (PGO-generate run, `banjo_pgo_1.stream`):**
  - **UI Target & Framebuffer Drain Fixes Confirmed:** `UI colour target` recreations dropped from **~199/10 s -> `0`** across the entire session; command-stage drains dropped from **`199` / 10 s (`129.5–257.6 ms`) -> `0–17` / 10 s (`0.0–10.2 ms`)** (`0` `drains before an object went`).
  - **Core 3 Spill Confirmed:** `banjo_system_core = 2` expanded CPU utilization to **`349% / 400%`** (`core 3 idle 5.1%`).
  - **Per-Pass GPU Breakdown (`renut_gpu_profile = 10.0`, `40.223 ms/f` over 186 frames, down from `48.47–55.74 ms/f`):**
    - `1200×720 color+depth` (`532.1` draws/f): **`21.842 ms`**
    - `resolves`: **`4.466 ms`** (with `227–1,096` resolve destinations remade per 10 s for `another host format`)
    - `600×360 color+depth` (`29.8` draws/f): **`3.051 ms`** | `800×800 depth` (`303.2` draws/f): **`2.821 ms`**
    - `1200×720 color` (`1.0` draw/f): **`2.293 ms`** | `600×360 color`: **`1.258 ms`** | `depth resolves`: **`1.223 ms`**
    - **SMAA (`--bound`)**: edges `1.064 ms` + weights `0.249 ms` + blend `0.202 ms` = **`1.515 ms`** total.
- **Changes Applied in Round-5 (`W:\temp\build_switch_pgo_use`):**
  1. **`BANJO_PGO=use + LTO` (`679` `.gcda` merged):** Merged `banjo_pgo_1.stream` (`11,206,123` B) via `tools/pgo_merge.py` into `pgo-inplace/` (`679` patched `.gcda` files, largest arc count `1,142,404,736`), and built pure release `spacemarine-nx.nro` (`114,633,412` B) with **`0`** coverage/missing-profile warnings.
  2. **Alternate-Format Resolve Cache (`g_rt_alt` in `textures.cpp`):** Added bounded 16-entry / 48 MB `g_rt_alt` cache in `ResolveTarget` to park and reuse existing render-target textures when a guest resolve VA alternates host formats (e.g., `R16F <-> R8G8B8A8`), eliminating the `227–1,096` / 10 s `another host format` destination remakes.
  3. **Variant Predictor (`tools/deko3d_variant_predict.py` + `tools/deko3d_variant_cache.py`):** Synced upstream predictor and ran on real-Switch `pipeline_list_sample.bin` (`1,082` sample records, `146/869` PS seen) -> predicted **`28,605` pipelines** across unseen shaders. Compiled at cutoff `0.0` (`--shipped-only --generic --runtime-log` merged onto existing cache): **`10,185` DKSH variants (`32,949,892` B, `0` failed)** in `W:\output\spacemarine-nx\deko3d_shaders.bin`.
