<p align="center">
  <a href="https://ko-fi.com/banhmi93p"><img src="https://ko-fi.com/img/githubbutton_sm.svg" alt="Support me on Ko-fi"></a>
</p>

<div align=center>

<img src="tools/switch/icon/icon.jpg" alt="Warhammer 40,000: Space Marine" width="30%">

</div>

<h1 align=center>Warhammer 40,000: Space Marine — Nintendo Switch (deko3d)</h1>

<p align=center>Static recompilation of <b>Warhammer 40,000: Space Marine (Xbox 360, TU4 / Title Update 4)</b> running natively on Nintendo Switch via <b>ReXGlue</b> and <b>reNut's deko3d backend</b> (<code>spacemarine-nx.nro</code>) with built-in TU4 &amp; Exterminatus DLC STFS installer, PGO+LTO optimization, and precompiled + predicted Maxwell shaders.</p>

> [!NOTE]
> **You need your own copy of the game.** This repository contains no game files, no decrypted executables, no shaders compiled from copyrighted sources, and no recompiled code generated from the game. Everything derived from your copy is generated on your own PC when building.

---

## Table of Contents

1. [How to Install](#how-to-install)
2. [Sphaira 39-Bit NSP Forwarder & 4-Core Unlock](#sphaira-39-bit-nsp-forwarder--4-core-unlock)
3. [Title Update 4 (TU4) & Optional Exterminatus DLC Installer](#title-update-4-tu4--optional-exterminatus-dlc-installer)
4. [Verified File Sizes & Checksums](#verified-file-sizes--checksums)
5. [Controls (Optimized for Nintendo Switch)](#controls-optimized-for-nintendo-switch)
6. [In-Game Settings Menu & Graphics Options](#in-game-settings-menu--graphics-options)
7. [Performance, Clocks & Recommended Overclock](#performance-clocks--recommended-overclock)
8. [How It Works](#how-it-works)
9. [Build](#build)
10. [Contributors](#contributors)
11. [Legal](#legal)

---

## How to Install

> [!IMPORTANT]
> **Required Xbox 360 Game Version:** Use the matching retail release below — builds with another `Title ID` / `Media ID` have different executables and will **not** work:
> - **Release / Region:** `Warhammer 40,000 - Space Marine (USA, Europe)` — Xbox 360 Retail
> - **Title ID:** `5451082C`
> - **Media ID:** `2122F82E`
> - **Base Executable:** `default.xex` (Base `0.0.0.3`)
> - **Required Title Update:** **Title Update 4 (TU4, `0.0.4.3`)** — `tu00000003_00000000` (`5451082C`) or extracted `default.xexp`
>
> Verify your files against [Verified File Sizes & Checksums](#verified-file-sizes--checksums) below.

Extract the release archive to the root of your Switch SD card (`sdmc:/`), then copy your extracted Xbox 360 **Warhammer 40,000: Space Marine** game files into `sdmc:/switch/spacemarine-nx/game/` (or `game_root/`):

```text
sdmc:/switch/spacemarine-nx/
  spacemarine-nx.nro         <- Main recompiled Nintendo Switch executable (PGO + LTO Release)
  spacemarine-nx.toml        <- Release settings (540p + MAKO Scaler FP16, optional LSFG 30 x2, crash-only logging)
  deko3d_shaders_f77247.bin  <- Precompiled + predicted Maxwell DKSH shader cache (6,876 variants, flags 77247)
  game/                      <- Your extracted Xbox 360 dump (default.xex, data/, ...)
  update/                    <- Required TU4 STFS package (tu00000003_00000000) or extracted default.xexp
  dlc/                       <- Optional: Exterminatus DLC STFS package (7C978B825C62D7D9CA0369D568AF3DA0654C897E54)
```

> [!NOTE]
> `spacemarine-nx.toml` ships with `log_level = "off"`, `renut_gpu_profile = 0.0`, `banjo_show_profiler = false`, and `switch_perf_count_calls = false` — no runtime logs are written during gameplay (fatal crashes still write to `logs/rex/rex_crash.log`). Optional **LSFG Frame Generation** (`renut_lsfg_mode = 1`, `30 x2` at `540p` Performance + Quarter flow) activates automatically if you place your own `Lossless.dll` at `sdmc:/config/lsfg/Lossless.dll` or `sdmc:/switch/spacemarine-nx/lsfg/Lossless.dll` (otherwise bypassed with zero throttle). If upgrading from `v1.0.0`, delete the old `deko3d_shaders.bin` file (`v1.0.1`+ uses `deko3d_shaders_f77247.bin`).

---

## Sphaira 39-Bit NSP Forwarder & 4-Core Unlock

**Album applet mode does not have enough memory.** Launch the port via a **39-bit NSP forwarder created with Sphaira** (recommended — unlocks 4-core CPU mode) or full-RAM Title Takeover (`R` + launch any installed game -> hbmenu, 3 cores).

### Step-by-Step Sphaira Setup (39-Bit + 4-Core Unlock)

1. Open **Sphaira** on your Nintendo Switch (via Title Takeover or Homebrew Menu).
2. Navigate to `sdmc:/switch/spacemarine-nx/` and select `spacemarine-nx.nro`.
3. Open **Options -> Install Forwarder** (NSP forwarder creator):
   - Make sure **39-bit address space** is enabled (required for Xbox 360 virtual memory mapping).
   - Set the title name (e.g. `Warhammer 40,000: Space Marine`) and install to your Home Menu.
4. **Activate 4-Core Mode (Two-Launch Flow):**
   - `spacemarine-nx.toml` runs with `banjo_system_core = 2` (`banjo_system_core_xma = true`), keeping XMA audio and background work on Core `3` while allowing game threads to use Core `3` alongside Cores `0–2`.
   - **1st launch:** Start the forwarder from the Home Menu. The runtime detects its forwarder Title ID and automatically writes `sdmc:/atmosphere/contents/<ForwarderTitleID>/exefs/main.npdm` granting access to CPU Cores `0–3`.
   - **Close and relaunch once:** Exit the app and launch the forwarder a **2nd time** so Atmosphère loads the newly written `main.npdm`.
   - All launches from the 2nd launch onward run across **4 CPU cores** (`0xF`).
   - *Note:* If you run through standard hbmenu / Title Takeover instead of a Sphaira forwarder, the port still boots cleanly in 3-core mode.

---

## Title Update 4 (TU4) & Optional Exterminatus DLC Installer

- **Required Title Update:** **Title Update 4 (TU4 / `0.0.4.3`, Title ID `5451082C`)** — required for executable hooks, stability, and DLC compatibility.
- **How to install TU4:** Place either the raw Xbox 360 TU4 STFS package (`tu00000003_00000000`) OR the extracted patch files (`default.xexp`, `update/` data) inside `sdmc:/switch/spacemarine-nx/update/` (or `Update/`).
- **Optional DLC (`dlc/`):** Drop the raw Xbox 360 STFS *Exterminatus* DLC package (`7C978B825C62D7D9CA0369D568AF3DA0654C897E54`) into `sdmc:/switch/spacemarine-nx/dlc/`.
- **Automatic on startup:** On boot, the 4-second startup splash and built-in STFS installer unpacks any queued `update/` and `dlc/` STFS packages cleanly before launching the game.

---

## Verified File Sizes & Checksums

Use the tables below to verify that your release files and Xbox 360 inputs match the tested build.

### Release Distribution Files (`switch/spacemarine-nx/`)

<div align="center">

| File | Size | SHA-256 | MD5 |
| --- | --- | --- | --- |
| `spacemarine-nx-v1.0.2.zip` | `61,267,470 B` (`58.43 MiB`) | `b9274d272a53b870d4f281557e838b686000c0794f3138d59985f38431deeb82` | `d9553590e6a37a5ecd59dc2a8c13cd15` |
| `spacemarine-nx.nro` (`v1.0.2 GCC 16.1 PGO+LTO`) | `107,039,428 B` (`102.08 MiB`) | `b2f1b7e1dfb3383c71ce648095ff0608d8341652a1066f45b47f22088284dc16` | `ec3d6cbdaed217697543c520db4db344` |
| `spacemarine-nx.toml` (release defaults) | `3,137 B` | `0b62ca23db3d7a29e4c4dfa6d90342c339afaf7d09662ac66feb594fe80ab538` | `45a002615b3503087727545224fe544f` |
| `deko3d_shaders_f77247.bin` (`6,876` Maxwell DKSH variants, flags `77247`) | `25,648,488 B` (`24.46 MiB`) | `355d243cc485c16a8dabdf813cd8be297d58f55d66040c4e95583c80fbf78129` | `feb2b359d2368a1034c1c0b29848fd71` |

</div>

### Tested Base Executable (`game/`), Title Update 4 (`update/`) & DLC (`dlc/`)

<div align="center">

| File | Version / ID | Size | SHA-256 | MD5 |
| --- | --- | --- | --- | --- |
| `game/default.xex` | Base `0.0.0.3` (`5451082C` / `2122F82E`) | `18,989,056 B` (`18.11 MiB`) | `0d16360741f908b1e8210b1868eecaab0753eb80985812076e1bf8e10500dd4a` | `951a42c7238609c5e2e2e6488e4feb6f` |
| `update/tu00000003_00000000` | Title Update 4 STFS (`5451082C`, `0.0.4.3`) | `16,769,024 B` (`15.99 MiB`) | `ef2b45251635475524e72135a19d44a5d80f031ab571a032c52cb18371e61eb9` | `43b5b5ae3e8aba367f35345f4eb08085` |
| `update/default.xexp` *(extracted TU4)* | Title Update 4 Patch (`5451082C`, `0.0.4.3`) | `2,050,048 B` (`1.96 MiB`) | `65dd93fcc8bf85d039cab2280e63f40a3d2c2aba3e5bda2135bf4c72eb857b1e` | `530a0796dab4c55d5d03ae4a05b867f8` |
| `dlc/7C978B825C62D7D9CA0369D568AF3DA0654C897E54` | *Exterminatus* DLC STFS (`5451082C`) | `352,854,016 B` (`336.51 MiB`) | `8fc0ce47b55dcb01f9113b2cf57cbf52fc37839999bfc2337fba090a3d8424d3` | `5ff84c35416768dfa869a07cc4cf1d8e` |

</div>

---

## Controls (Optimized for Nintendo Switch)

Menus preserve standard Nintendo Switch navigation (`input_xbox_layout = false`: **`A` = Confirm**, **`B` = Back**), while gameplay actions are selectively remapped (`sm_remap_gameplay_buttons = true` via `Gameplay Controls`) so Space Marine's combat feels native on Switch face buttons:

<div align="center">

| Switch Input | Menu / Pause Screen | In-Game Combat / Action |
| --- | --- | --- |
| **`Y`** *(Left)* | — | **Melee Strike** |
| **`X`** *(Top)* | — | **Stun / Alt Strike** |
| **`A`** *(Right)* | **Confirm / Select** | **Use / Execute / Fury** |
| **`B`** *(Bottom)* | **Back / Cancel** | **Evade / Jump Pack** |
| **`ZL`** / **`ZR`** | Page / Trigger | Aim / Zoom &amp; Fire |
| **`L`** / **`R`** | Tab / Bumper | Swap / Grenade |
| **Left / Right Stick** | Navigation / Camera | Move (Sprint on `LS` click) / Camera |
| **D-Pad** | Navigation | Weapon Selection (`1–4`) |
| **`+` (Plus)** | Pause / Confirm | Pause Menu |
| **`−` (Minus)** | — | Objectives / Status |
| **`+` + `−`** *(Hold 400 ms)* | **Open / Close In-Game Settings &amp; Graphics Menu** | **Open / Close In-Game Settings &amp; Graphics Menu** |

</div>

> [!TIP]
> Prefer original Xbox combat bindings? Disable `Gameplay Controls` live in `+` + `−` (or set `sm_remap_gameplay_buttons = false` in `spacemarine-nx.toml`; takes effect on restart). Menus stay Switch-native `A=Confirm / B=Back` unless you also change `Controls Layout` (`input_xbox_layout = true`).

---

## In-Game Settings Menu & Graphics Options

Hold **`+` + `−`** (400 ms) at any time to open the live overlay menu (settings save automatically to `spacemarine-nx.toml`).

### Release Defaults & Display Scaling
- **Internal Resolution (`banjo_renut_render_height_handheld`):** **`540p (960×540)` *(Release Default)***, `648p (1152×648)`, or `720p (1280×720)` — switches cleanly in real time on menu close.
- **Upscaling Filter (`banjo_renut_upscale_filter`):** `Bilinear` (`0`), `Bicubic` (`1`), `FSR 1 Full` (`2`), `Nearest` (`3`), `FSR 1 Lite` (`5`), or **`MAKO` (`6`, *Release Default — FP16 via `renut_mako_fp16 = true`*)**.
- **Anti-Aliasing (`banjo_renut_smaa`):** **`Off` *(Release Default*)** / `On` (3-sample quad-row SMAA when enabled).
- **World / Character Shadow Resolution (`sm_world_shadow_res`, `sm_local_shadow_res`):** **`Medium` (`533` / `341`, *Release Default*)**, `Full` (`800` / `512`), or `Off` (live on close).
- **Shadow Casters (`sm_shadow_casters`):** **`All` *(Default*)**, `World Only`, `Characters`, `No Small Props`, or `Off` (live).
- **Motion Blur (`sm_motion_blur`):** `Full`, **`Reduced` *(Release Default — object velocity off*)**, or `Off` (live).

### 12 Engine / GPU / CPU Optimization Toggles (SpaceMarine/Graphics)
All 12 toggles default to **`On` / `Full` / `Game`** for full visual fidelity and can be tuned in real time (except items marked `*`):
1. **`1. SSAO`** (`sm_ssao`): Screen-space ambient occlusion pass *(live, high GPU gain when Off)*.
2. **`2. Post Precision`** (`renut_post_process_precision`): `High (16-bit)` / `Game (8-bit)` *(live on menu close)*.
3. **`3. Bloom`** (`sm_bloom`): `Full` / `Reduced` / `Off` *(live)*.
4. **`4. Distortion FX`** (`sm_distortion`): Heat haze &amp; plasma distortion *(live)*.
5. **`5. Depth of Field`** (`sm_dof`): DoF blur pass *(live)*.
6. **`6. Skin SSS Blur`** (`sm_skin_blur`): Character skin subsurface scattering blur *(live)*.
7. **`7. Aniso Filter`** (`banjo_renut_anisotropy_cap`): `Game` / `4x` / `2x` / `Off` *(`*` restart required)*.
8. **`8. World Occ Blur`** (`sm_wocc_blur`): World ambient occlusion blur pass *(live)*.
9. **`9. Decals`** (`sm_decals`): Screen-space projected blood &amp; scorch decals *(live)*.
10. **`10. Soft Particles`** (`sm_particles`): `Full` / `Reduced` / `Off` *(live, heavy explosion gain)*.
11. **`11. Cloth Physics`** (`sm_cloth`): Havok character/banner cloth simulation jobs *(live, CPU gain)*.
12. **`12. Texture Quality`** (`sm_texture_quality`): `Full` / `Half` mip drop *(`*` restart required)*.

- **LSFG Frame Generation (`renut_lsfg_mode`):** Live toggle (`Off`, `30 x2`, `25 x2`, `20 x2`), quality (`Performance` / `Quality`), motion flow (`Full` / `Half` / `Quarter`), and handheld/docked output size (`360p`–`1080p`). Auto-compiles user-supplied `Lossless.dll` once on Switch; bypassed cleanly if absent.
- **Overlay &amp; Debug Options:** **`FPS Counter`** (`banjo_show_fps = true` default), `CPU/GPU Profiler`, `GPU Pass Profiler`, `Menu Opacity` (`0` default), `Log Level` (`off` default — crash logs only), and `Gameplay Controls`.

---

## Performance, Clocks & Recommended Overclock

- **Stock Clocks Performance (Playable):** With the default release settings (`540p` + `MAKO Scaler FP16`, `SMAA Off`, `Medium` shadows, `Reduced` motion blur, `banjo_deko3d_uam_pressure = true`, 4-core forwarder) and **stock Switch clocks (no overclock)**, the game is **playable**, though **frame rate dips will still occur in wide open areas and heavy enemy combat scenes**. On identical heavy-combat Switch hardware logs (`1020 / 460.8 / 1331.2 MHz`), **`v1.0.1`** improves mean FPS **`23.73 → 24.81–25.16 fps` (`+4.6%–+5.4%`; matched 50 s combat window `25.72 → 27.32 fps`, `+6.2%`)**, cuts render-thread time **`-5.7%`** (`15.43 → 14.55 ms/f`), cuts Task Worker CPU **`-8.3%`** (`132.7% → 124.4%`), and shrinks the NRO by **`-1.89 MB`** (`114.63 → 112.74 MB`) with `0 ms` shader blocking stalls.
- **Recommended Mild Overclock (OC):** Applying a **mild overclock (OC)** to CPU, GPU, and RAM is **encouraged for a much steadier FPS** across large arenas and Horde/combat encounters:

> [!IMPORTANT]
> **Recommended Mild Overclock (Nintendo Switch):**
>
> <div align="center">
>
> | Component | Recommended Clock | Notes |
> | --- | --- | --- |
> | **CPU** | **`1224–1581 MHz`** | Smooths heavy AI, Havok physics, and multi-enemy combat bottlenecks |
> | **GPU** | **`460–768 MHz`** | `460.8 MHz` handheld is active automatically (`614–768 MHz` gives strong headroom for `648p`/`720p` and SMAA) |
> | **RAM** | **`1331–1600 MHz`** | Reduces memory-bandwidth pressure on shadow resolves, post-FX, and 3D scene targets |
>
> </div>

<details>
<summary>Nintendo Switch Overclocking &amp; Voltage Safety Guide (from switch-oc-suite / EOS)</summary>

Higher CPU/GPU/RAM clocks on Switch typically require **Nintendo Switch OC Suite / EOS** or **`sys-clk`**:
- **switch-oc-suite / EOS** (includes undervolt &amp; higher Mariko/Erista clocks): [switch-oc-suite](https://github.com/hanai3Bi/Switch-OC-Suite) / [EOS Overclocking Guide](https://www.switch-eos.org/Guide/Overclocking/)
- **sys-clk:** [RetroNX/sys-clk](https://github.com/retronx-team/sys-clk)

> [!CAUTION]
> **Overclock at your own risk.** Never exceed safe voltage/frequency limits for your Switch revision (Erista vs Mariko / OLED), monitor battery/SoC temperatures, and remember modded consoles risk bans if connected online without protection.

</details>

---

## How It Works

- **Static Recompilation + PGO + LTO (`renut_nx_ultimate_base`):** [ReXGlue](https://github.com/rexglue/rexglue-sdk) statically recompiles **Warhammer 40,000: Space Marine (Base `0.0.0.3` + TU4)** PowerPC code into ARM64 C++ paired with **`519`** register-localized hot functions (`SASRT_HOT_IN_PLACE=ON`, expanded `+233` via `tools/sm_expand_bulk.py`), Port 904 shared `REX_ADDR_D`, Port 906 **`codegen_batch8.py`** (`37,651` sites across `515` files, plus `REX_LOAD_UNALIGNED` for `i355`), fresh Profile-Guided Optimization (**`679` `.gcda` files** merged from real Nintendo Switch gameplay, **`0` coverage mismatch warnings**), and **10-job ARM64 LTO**.
- **Native `deko3d`-Only Renderer &amp; Horizon Fixes:** Uses **reNut** directly on `deko3d` (no NVK/Vulkan runtime) with `libnx 4.10+` (`tls_array` at `0x180` for Horizon OS 21.0.0+ safety), lock-free XMA kicks (`banjo_system_core = 2`, XMA decoding on Core `3`), `store_cards` frame-pointer exclusion (`236,534` stack stores left plain), and Ports 571/572/706/713 render/stage-thread opts (`renut_reset_bound_in_place`, `renut_push_constants_skip_compare`, `renut_capture_give_batch_128`, `renut_render_hold_state_lock`, `renut_stage_peek_lead`).
- **Space Marine Visual &amp; Bottleneck Fixes:**
  - Fixed 3D colour LUT R/B channel swap on deko3d, bloom/resolve wipe ordering (`blur_renut_wipe_overwritten = true`), selective `DrawNeedsFullPath` fast-draw dispatch (`99.8%–99.9%` `FastDrawLocked` hit rate), and `Motion Blur = Off` UNORM `0.5` zero-velocity clearing (`DrawAction::ClearHalf`).
  - Eliminated per-frame `1200×720` `UI colour target` recreation at `540p`/`648p` (`MakeUiTarget`), per-frame SMAA framebuffer command-stage drains (`renut_smaa_target_framebuffers` + `--bound` utility textures), alternate-format resolve destination thrashing (`g_rt_alt` cache in `textures.cpp`), `genericDrops` synchronous `uam` stalls (`926`/`932..945`/`950..973`/`1300..1355`/`1403`), and moved `g_fast_pipelines[16384]` from `.data` to **`.bss`** (`-18.35 MB` NRO binary size).
- **Offline Maxwell Shader Passes &amp; Variant Prediction:** All **`1,982`** game/TU/DLC shaders (`869` PS + `1,113` VS) are optimized offline (`plainfetch` across `789` PS, `fetchconv` across `338` PS, default-ON `pass_fltneg` `1403=1u` across `1,061` shaders, `pwl_exact`, `nan7e3`, `jumpsel`, `negabs`, `selarm`, `dowhile2`, `switchif` with `uam110-sw8-bnx7` patches 9–19 and **`banjo_deko3d_uam_pressure = true`**, flags `77247`: **`-172` GPRs** on top 40 PS, `0` scratch) and precompiled with **`deko3d_variant_predict.py`** (`38,901` predicted pipelines from real-Switch + Ryu + PC lists -> **`6,876` DKSH variants** in `deko3d_shaders_f77247.bin`, `0` compile errors).

---

## Build

Requires a Windows toolchain setup with LLVM Clang, [devkitPro](https://devkitpro.org) (`devkitA64`, `libnx` 4.10+, `deko3d`), Python 3.11+, and your own legally dumped Xbox 360 copy of **Warhammer 40,000: Space Marine** + Title Update 4 (TU4). See [docs/building.md](docs/building.md) and [docs/PERF.md](docs/PERF.md) for full details.

<div align="center">

| Folder | Contents |
| --- | --- |
| `app/` | Space Marine runtime hooks, `sm_game_menu` &amp; `sm_graphics_options` live menu, `sm_input_remap`, `sm_startup_overlay` TU/DLC STFS installer, reNut `deko3d` renderer, and hot codegen configs (`519` in-place functions) |
| `sdk/` | ReXGlue SDK with Nintendo Switch (`Horizon OS` / `libnx 4.10+`) layer and PPC-to-C++ code generator |
| `tools/` | `deko3d` GLSL optimizer (`deko3d_glsl_opt.py`), DKSH cache &amp; variant predictor (`deko3d_variant_cache.py`, `deko3d_variant_predict.py`), PGO tools (`pgo_merge.py`), and asset embedder (`gen_embedded_assets.py`) |
| `pgo-inplace/` | Real-Switch PGO profile counts (`679` `.gcda` files — branch counts only, zero game code or data) |
| `dist/` | Release configuration templates (`spacemarine-nx.toml`, SD quick-start `README.txt`) |
| `docs/` | Port performance logs, build guide, and renderer references |

</div>

---

## Contributors

- **[BanhMi93P](https://github.com/BanhMi93P)**

### Upstream Projects &amp; Libraries

- **[ReXGlue SDK](https://github.com/rexglue/rexglue-sdk)** (Tom Clay) &amp; **[Xenia](https://xenia.jp)** — Xbox 360 static recompilation SDK &amp; OS emulation foundation.
- **[reNut (`renut_nx_ultimate_base`)](https://github.com/ChanseyIsTheBest/renut_nx_ultimate_base)**, **[plume](https://github.com/renderbag/plume)**, **[XenosRecomp](https://github.com/hedge-dev/XenosRecomp)** — Direct3D9/Xenos renderer &amp; shader translation.
- **[devkitPro](https://devkitpro.org)**, **[deko3d](https://github.com/devkitPro/deko3d)**, **[uam](https://github.com/devkitPro/uam)**, **[libnx](https://github.com/switchbrew/libnx)** — Nintendo Switch toolchain &amp; Maxwell GPU libraries.
- **`lsfg-deko3d`** (PalindromicBreadLoaf), **`blacklight_reswitch`** (lemasterxar5), **[StevensND/nfsmw-nx](https://github.com/StevensND/nfsmw-nx)**, and **[SPIRV-Cross](https://github.com/KhronosGroup/SPIRV-Cross)** — optional LSFG frame generation runtime &amp; on-Switch shader compiler.
- See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for complete license notices.

---

## Legal

This project has no affiliation with Relic Entertainment, THQ, SEGA, Games Workshop, Microsoft, or Nintendo. This repository contains **no game files, no decrypted executables, no copyrighted assets, and no recompiled game code**. Users must supply their own legally obtained copy of **Warhammer 40,000: Space Marine** for Xbox 360 (plus Title Update 4 / TU4). Running homebrew on Nintendo Switch requires custom firmware; you are solely responsible for how you use it.

Source code is licensed under **GPL-3.0** ([LICENSE](LICENSE)); the SDK retains its **BSD-3-Clause** license and shader tools keep **MIT** licensing (see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)).
