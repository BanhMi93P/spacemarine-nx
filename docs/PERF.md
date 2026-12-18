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
- **Retest on Switch:** User to test `spacemarine-nx.nro` + `spacemarine-nx.toml` directly on real Switch hardware (`sdmc:/switch/spacemarine-nx/`), optionally toggling any live/restart option in `PLUS+MINUS` or enabling **GPU Pass Profiler (`10s`)** for hardware telemetry.
