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

## Real Hardware Verification Next Step
Deploy `W:\output\spacemarine-nx\` to `sdmc:/switch/spacemarine-nx/`, temporarily rename `renut_ab.toml` to `spacemarine-nx.toml`, play combat at handheld stock clock, and collect `logs/spacemarine_switch.log` + `sdmc:/switch/rex_profile.log` (and optionally `banjo_profiler.log`) for Gate C confirmation and any hardware-specific hand-written ARM natives.
