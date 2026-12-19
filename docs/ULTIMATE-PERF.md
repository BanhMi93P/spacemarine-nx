# ULTIMATE-PERFORMANCE — Phase 2 (CPU & Render Thread)

Offline experimental branch isolating Phase 2 CPU, codegen, localized-copy, and render/stage-thread optimizations for **Warhammer 40,000: Space Marine (TU4)** on Nintendo Switch. No changes have been made to `main` (`v1.0.0`), `backup/backup1.zip`, or any remote repository.

## Offline Workspace & Commits

- **Offline repo clone:** `W:\spacemarine-nx-ultimate` (`E:\!port\Warhammer 40,000 - Space Marine\spacemarine-nx-ultimate`)
- **Branch:** `ultimate-performance` (branched from `main` @ `395c3a59`)
- **Author:** `BanhMi93P <344638654+BanhMi93P@users.noreply.github.com>`
- **Staged Switch output (for A/B testing):** `W:\output\spacemarine-nx-ult-cpu\`
- **Commits on `ultimate-performance`:**
  1. `f0aad6f5` — `perf(cpu): Port 904 shared REX_ADDR_D + Port 906 codegen_batch8 (22,644 sites)`
  2. `0cdaab63` — `perf(rt): port 5 exact render-thread and stage-thread opts (Ports 571/572/706/713)`
  3. `d0711aac` — `perf(cpu): expand localized_bulk.txt (+233 hot gameplay functions) and regenerate 519 copies`
  4. `15b95793` — `fix(cpu): define REX_LOAD_UNALIGNED for codegen_batch8 i355`

## Optimizations Included (All Bit/Pixel-Exact, Independently Toggleable)

### 1. Codegen & Addressing (Step 2A + `REX_LOAD_UNALIGNED` fix)
- **Port 904 — Shared `REX_ADDR_D` base+reg addressing** (`sdk/resources/templates/codegen/pch_h.inja`, `app/generated/renut_pch.h`):
  - CMake toggle: `-DULTIMATE_PERF_ADDR_D=ON|OFF` (defines `REX_ADDR_SHARED_OFF` when `OFF`).
  - Upgraded by `codegen_batch8.py` (`i310`) to share `base + r1` across negative stack displacements via `RexR1U32` / `REX_R1(l_r1.u32)`.
  - Includes `#include <type_traits>` and fallback `#define REX_R1(x) ((u32)(x))` under `REX_ADDR_SHARED_OFF`.
- **Port 906 — Game-code Batch 8 (`tools/codegen_batch8.py`, wired into `tools/post_codegen.py`)**:
  - Env toggles: `RENUT_CODEGEN_BATCH8=0` (disable all), `RENUT_CODEGEN_BATCH8=i310,...` (select subset), `RENUT_CODEGEN_BATCH8_OFF=i412,...` (skip specific edits).
  - Final pass on 519 localized copies wrote **515 files / 37,651 sites**:
    - `i310_r1_neg_shared`: `10,179`
    - `i319_zero_disp_plain`: `4,599`
    - `i295_fwd_all`: `283`
    - `i297_card_base_groups`: `1,937`
    - `i350_shuffle_rev_dup`: `16`
    - `i351_shuffle_ext_zip`: `1,260`
    - `i352_blend_two_lanes`: `90`
    - `i353_dp3_mask_insert`: `1,950`
    - `i354_vperm_lvsl_control`: `26`
    - `i355_lvsl_pair_unaligned_load`: `6` (with `REX_LOAD_UNALIGNED` macro added to `renut_pch.h`, `pch_h.inja`, and `codegen_batch8.py`)
    - `i356_bswap128_load_two_permutes`: `11,078`
    - `i362_shift8_masked`: `4`
    - `i412_card_merge_both`: `194`
    - `i451_zero_compare_neutral`: `4,592`
    - `i449_fp_compare_taken`: `1,043`
    - `i454_cas_retry_expect`: `294`
    - (`i380`, `i384`, `i414` skipped cleanly because their PCH anchors are absent in this tree.)
- **Generated code math flag:** `-DBANJO_GENERATED_NO_TRAPPING_MATH=ON` (17 FPSCR-writing files automatically keep `-ftrapping-math`).

### 2. Localized Bulk Expansion (Step 2B)
- **`tools/sm_expand_bulk.py`** expanded `app/src/cpu/hot/localized_bulk.txt` from **`286` → `519` (+233 hot functions)** from `W:\temp\build_pc_renut\logs\pc_profile.log` (`min_samples=10`, `max_add=250`, preserving all existing entries and applying `switch_hot_bulk.py` safety filters).
- Full `tools/post_codegen.py` refresh completed cleanly (exit `0`), updating `direct_calls`, `reg_liveness`, `r1_local`, `store_cards`, `card_groups`, `vec_dcbz_zva`, and re-running `codegen_batch8.py`.

### 3. Render-Thread & Command-Stage Optimizations (Step 2C)
All 5 CVars default to `true` (`kInitOnly`) and can be set to `false` in `spacemarine-nx.toml` for A/B isolation:

| CVar | Port | File | Purpose |
| :--- | :--- | :--- | :--- |
| `renut_reset_bound_in_place` | 706 | `gpu/render/draw.cpp` | Value-initialize `g_bound` in place instead of a ~25 KB stack temporary |
| `renut_push_constants_skip_compare` | 571 | `gpu/render/draw.cpp` | Push dirty float-constant groups directly when `<10%` match over 1,024 compares (1-in-32 still compared) |
| `renut_capture_give_batch_128` | 706 | `gpu/backend/queued.cpp` | Render thread returns draw captures 128 at a time instead of 32 |
| `renut_render_hold_state_lock` | 572 | `gpu/backend/render_thread.cpp` | Hold `State().mutex` across up to 8 consecutive ready locked items; always released before unlocked items or waits |
| `renut_stage_peek_lead` / `renut_stage_peek_lead_far` | 713 | `gpu/banjo_renut_record.cpp` | Prefetch stream lines 384 and 768 bytes past the peek cursor `q` |

*(Confirmed already covered in Space Marine and therefore skipped: `renut_zero_stream_once` via `SetVertexBuffer` deduplication, and `renut_delta_out_prefetch_off` since `PrefetchDeltaLines` does not write-prefetch the delta output buffer.)*

## Build & Verification Metrics

- **Build folder:** `W:\temp\build_switch_ult_cpu` (GCC 15.1.0, devkitA64, `LIBNX_ROOT=W:/temp/libnx_410`, `BANJO_SWITCH_LTO=ON`, `BANJO_SWITCH_LTO_JOBS=10`, `BANJO_SWITCH_SDK_OPT=ON`, `BANJO_SWITCH_SDK_OBJECT_OPT=ON`, `SASRT_HOT_IN_PLACE=ON`, `SASRT_HOT_GUARD_FORMS=OFF`, `BLUR_FPCR_ONE_MODE=ON`, `BANJO_PGO=use` with `pgo-inplace/`).
- **PGO status:** Compiled with `-Wno-coverage-mismatch` (repo default for `BANJO_PGO=use`); **`0` coverage mismatch warnings** emitted in `W:\temp\build_ult_cpu.log`.
- **NRO size:** `119,675,588` B (vs `v1.0.0` `114,633,412` B; `+5,042,176` B / `+4.4%` from +233 in-place localized copies + Batch 8).
- **Mandatory Binary Gates (ALL PASSED):**
  1. **TLS `0x180`:** `threadTlsGet` at `0x5a7ded0` uses `ldr x0, [x0, #384]` (`0x180`); `__aarch64_read_tp` (`[x0, #504]`) matches `v1.0.0` byte-for-byte.
  2. **`deko3d`-only + `libnx_410` + no `gcov_info`:** `vk_syms=0`, `dk_syms=3`, `gcov_syms=0`, `libnx_syms=2`, `ult_perf_syms=84` (linked against `W:/temp/libnx_410/lib/libnx.a`).
  3. **NACP Author UTF-8:** `12/12` entries == `"Bánh Mì"` (`42-c3-a1-6e-68-20-4d-c3-ac`).
  4. **Clean output folder:** `W:\output\spacemarine-nx-ult-cpu\` contains only:
     - `spacemarine-nx.nro` (`119,675,588` B)
     - `deko3d_shaders.bin` (`32,949,892` B, copied unchanged from `v1.0.0`)
     - `spacemarine-nx.toml` (`2,431` B, copied unchanged from `v1.0.0`)
     - No `renut.elf` present.

## Real-Switch A/B Test Instructions

1. Back up `/switch/spacemarine-nx/spacemarine-nx.nro` (`v1.0.0`) on your SD card.
2. Copy `W:\output\spacemarine-nx-ult-cpu\spacemarine-nx.nro` to `/switch/spacemarine-nx/spacemarine-nx.nro` (shaders and `spacemarine-nx.toml` stay identical for a fair A/B test).
3. Test the same scene at stock clocks (handheld) and compare FPS / frametime / RT busy / core CPU load against `v1.0.0`.
4. To isolate any Step 2C optimization without rebuilding, set any of the 5 CVars above to `false` in `spacemarine-nx.toml`.
5. To revert, restore `W:\output\spacemarine-nx\spacemarine-nx.nro`.
6. Once validated on hardware, proceed to **Phase 3 (GPU + Maxwell Shaders: `fetchconv_hi` slots 8–15 for 732/869 PS, dirty-rect resolve, `pass_fltneg`/`pass_preshader`, `rawvin`, DKSH v2 zstd dict)** and **Phase 4–5 (fresh Switch PGO-gen → PGO-use + LTO retrain)**.

---

## Phase 2 Real-Switch Results (`W:\output\spacemarine-nx-ult-cpu\l\`)

Tested on real Nintendo Switch hardware at **stock handheld clocks** (`CPU 1020 / GPU 460.8 / EMC 1331.2 MHz`), **17 min / 37.45M draws / 0 crashes**:

- **Render-thread busy:** `22.99 ms/f` → median **`12.26 ms/f`** (**-47%**; `11.84 ms` at 648p, `12.65 ms` at 540p).
- **Core 3 Command Stage:** `0.0 ms` wait / `0` drains / `0` wakes (2.0–2.4M cmds/10s).
- **Shader stalls:** `0` blocking compiles (`0 ms`), `824` DKSH hits, `45` new background compiles, `0` failed.
- **`renut_push_constants_skip_compare`:** only `0.1–0.3%` dirty groups matched → skips 31/32 compares cleanly.
- **`g_rt_alt`:** `another host format` remakes dropped to `0–4 / 10s` steady-state.
- **Measured FPS (handheld stock clock):**
  - **540p + FSR 1 Lite** (51 × 10s windows): median **`29.50 fps`** (`18.75–41.79`), RT `12.65 ms`, GPU **`30.49 ms`**.
  - **648p + FSR 1 Lite** (25 × 10s windows): median **`25.14 fps`** (`19.59–29.15`), RT `11.84 ms`, GPU **`39.16 ms`**.
- **Remaining bottlenecks:** `64/85` (75%) gameplay windows are **GPU-bound** (`GPU 30.5–48.9 ms/f`); `22/85` heavy combat windows hit `CPU 339–343%/400%` (the +233 newly localized functions still use old PGO `.gcda` → queued for Phase 4 retrain); pipeline cache saw `4,434–5,953 conflicts / 10s` (addressed in Phase 3 via `kFastPipelines = 32768`).

---

## ULTIMATE-PERFORMANCE — Phase 3 (GPU & Maxwell Shaders)

- **Staged Switch output (for A/B testing):** `W:\output\spacemarine-nx-ult-gpu\`
- **Commits on `ultimate-performance`:**
  5. `1255c4b4` — `docs: add Phase 2 ULTIMATE-PERF report and Switch A/B instructions`
  6. `628f7f22` — `perf(gpu): PipelineKey v9, fetchconv_hi (slots 8-15), scalespec, fltneg (1403), kFastPipelines=32768`
  7. `dd207486` — `perf(gpu): add fetchconv_hi (slots 8-15), scalespec, and fltneg to deko3d_glsl_opt`
  8. *(this commit)* — `tools/sm_enrich_predicted_v9.py` + Phase 2 results & Phase 3 report in `docs/ULTIMATE-PERF.md`

### 1. Runtime & Pipeline Specializations (Independently Toggleable)

All 3 new CVars default to `true` (`kInitOnly`) and can be set to `false` in `spacemarine-nx.toml` for A/B isolation:

| CVar | Spec Constants | File | Purpose |
| :--- | :--- | :--- | :--- |
| `ssasr_gpu_fetch_conversion_hi` | `1308–1315`, `1324–1331`, `1340–1347` | `gpu/render/draw.cpp`, `pipeline.cpp` | Specializes fetch conversion metadata for texture slots 8–15 (`sasrt_words[20..27]`) |
| `ssasr_gpu_fetch_scale_spec` | `1350–1355` | `gpu/render/draw.cpp`, `pipeline.cpp` | Specializes fetch scale codes `0,3,4,5,6` (`sasrt_words[28..33]`) |
| `ssasr_gpu_flt_max_neg` | `1403` (VS + PS) | `gpu/render/draw.cpp`, `pipeline.cpp` | Reads `-FLT_MAX` from `SharedConstants.pad_1512[1]` (`g_UboShared.v[94u].w`) instead of shader literal (`sasrt_words[35] \|= 2u`) |

- **`PipelineKey` v9:** `472` B (`sasrt_words[36]`, `bound_fetch_words[16]`, `fetch_types_hi[12]`); `kListVersion = 9`, `kListV7KeySize = 296` (upgrades existing Switch v7 `pipeline_list.bin` to v9 in place).
- **`kFastPipelines`:** `16384 → 32768` to eliminate the `4,434–5,953 conflicts / 10s` pipeline cache thrashing observed in Phase 2 logs.

### 2. Maxwell Shader Optimization & Precompiled DKSH Cache

- **`tools/deko3d_glsl_opt.py`** (preserving all existing passes: `negabs`, `pwl_exact`, `invariant`, `jumpsel`, `clamp7e3`, `nan7e3`) across `1,982` shaders (`869` PS + `1,113` VS):
  - **`fetchconv_hi` (`1308–1347`):** **`732/869` PS (`84.2%`)**
  - **`scalespec` (`1350–1355`):** **`11/869` PS**
  - **`fltneg` (`1403`):** **`695/869` PS + `366/1,113` VS = `1,061` total**
  - 30 `uam.exe` spot-compiles (default + specialized): **`0` failed**.
  - Repackaged `app/out/renut_switch/deko3d_glsl.bin`: **`1,172,456` B** (`1,982` shaders).
- **`tools/sm_enrich_predicted_v9.py` + `tools/deko3d_variant_cache.py`** (`--no-census-halves --jobs 6`):
  - Input: `W:\temp\predicted_ult_gpu_v9.txt` (`68,565` lines; added `1403=1`: `31,626`, `hi_plain` `1308..1315=32768`: `6,364`).
  - Compiled: `75,074` pipelines → **`10,006` stage variants**, `0` stages without GLSL, **`0` failed**.
  - Output: `W:\temp\deko3d_shaders_ult_gpu.bin` (**`37,970,976` B** / `37,081 KB`, vs `v1.0.0` `32,949,892` B; `kCacheTag == "uam110-sw8-bnx7"`).

### 3. Build & Mandatory Binary Gates (ALL PASSED)

- **NRO size:** `131,775,172` B (vs Phase 2 `119,675,588` B, `+12,099,584` B / `+11.5 MB`).
  - *Cleanup note for next rebuild (Phase 3b / Phase 4):* `g_fast_pipelines[32768]` (`18,350,080` B) currently sits in `.data` because `FastPipeline` initializes `bool blend_used = true; bool provisional = true;`. Changing both defaults to `false` (both are always written on populate) moves it into `.bss` and saves **`18.35 MB`** of NRO disk size with identical runtime memory footprint.
- **Gate 1 (TLS `0x180`):** `threadTlsGet` (`0x5a83010`) uses `ldr x0, [x0, #384]`; `__aarch64_read_tp` (`0x5a99f08`) uses `ldr x0, [x0, #504]`.
- **Gate 2 (`deko3d`-only + `libnx_410` + no `gcov_info`):** `real_vk_syms=0` (`vkCreateInstance`/`vkCreateDevice`/`vkQueueSubmit`/`vkCmdDraw`/`VulkanInterface`), `stub_vk_syms=1` (intentional no-op `vkDestroyInstance` stub in `sdk/src/ui/switch_vulkan_stubs.c`), `dk_syms=3`, `gcov_syms=0`, `libnx_syms=2`, `phase2_cvar_syms=84`, `phase3_cvar_syms=42`.
- **Gate 3 (NACP Author UTF-8):** `12/12` entries == `"Bánh Mì"`.
- **Gate 4 (Clean staging folder):** `W:\output\spacemarine-nx-ult-gpu\` contains only **3 files** (no `renut.elf`):
  - `spacemarine-nx.nro` (`131,775,172` B)
  - `deko3d_shaders.bin` (`37,970,976` B)
  - `spacemarine-nx.toml` (`2,431` B, copied unchanged from `v1.0.0`)

### 4. Real-Switch A/B Test Instructions (Phase 3)

1. Back up `/switch/spacemarine-nx/spacemarine-nx.nro` and `/switch/spacemarine-nx/deko3d_shaders.bin` on your SD card.
2. Copy **BOTH** `spacemarine-nx.nro` **AND** `deko3d_shaders.bin` from `W:\output\spacemarine-nx-ult-gpu\` to `/switch/spacemarine-nx/` (matching the v9 specialization constants prevents first-frame shader compiles). Your existing `pipeline_list.bin` upgrades from v7 → v9 automatically in place.
3. Test the same scene at stock handheld clocks (`540p` and `648p` + FSR 1 Lite) and compare GPU time, FPS, and pipeline-cache conflicts against Phase 2 (`ult-cpu`).
4. To isolate any Phase 3 specialization without rebuilding, set any of `ssasr_gpu_fetch_conversion_hi`, `ssasr_gpu_fetch_scale_spec`, or `ssasr_gpu_flt_max_neg` to `false` in `spacemarine-nx.toml`.
5. Keep `W:\output\spacemarine-nx-ult-cpu\` and `W:\output\spacemarine-nx\` (`v1.0.0`) for rollback.
6. Next queued phases: **Phase 3b** (optional: `ssasr_resolve_dirty_rect` + `ssasr_scanout_rows_handover` Port 462, `pass_preshader`, `pgr3_gpu_raw_vertex_inputs`, `banjo_deko3d_uam_pressure` A/B [`827 → 765` GPRs on 15 largest PS], DKSH v2 zstd dict, `g_fast_pipelines` `.data → .bss` cleanup) and **Phase 4** (fresh Switch PGO-gen → PGO-use + LTO retrain covering the +233 newly localized functions).

---

## Phase 3 v1 Real-Switch Regression Analysis (`W:\output\spacemarine-nx-ult-gpu\log\`)

The initial `ult-gpu` build (`dd207486`) regressed FPS on real Switch (`19.0–22.4 fps` in heavy combat, 11 hitches up to `721 ms` / `530 ms`, RT climbing from `12.26 ms/f` → `15.37–23.84 ms/f`). Four root causes were confirmed from logs and `uam.exe` benchmarks:

1. **Massive DKSH cache misses:** Slots `9, 10, 13, 14` are 81–100% non-plain (sRGB/signed normals), but `sm_enrich_predicted_v9.py` only emitted `0x8000` (plain), and the build omitted `sm_extra_variants.txt` (`7,304` lines) and `build_pc_renut\pipeline_list.bin`.
2. **Synchronous `uam` compile stalls:** `plume_deko3d.cpp`'s `genericDrops()` did not drop `926`, `932..945`, `950..973`, `1300..1355`, or `1403`, so missing variants fell back to a generic variant that also missed cache and compiled synchronously on Switch.
3. **RT/L2 cache regression:** `kFastPipelines=32768` × `560 B` (`18.35 MB`, 9× the Cortex-A57 2 MB L2) in `.data` thrashed L2; unconditional `s.w[35] |= 2u` (`1403`) mismatched existing v7 `pipeline_list.bin` entries.
4. **Maxwell GPR pressure without `uam_pressure`:** `fetchconv_hi` without `UAM_BANJO_FLAGS=77247` cut code size `-34%` but *increased* GPRs (`706 → 714` on 15 largest PS, pushing `48r → 49r`).

---

## ULTIMATE-PERFORMANCE — Phase 3-fix (`ult-gpu-v2`)

- **Staged Switch output (for A/B testing):** `W:\output\spacemarine-nx-ult-gpu-v2\`
- **Offline commit:** `81305edd` — `fix(gpu): fix genericDrops, enable uam_pressure + default fltneg, restore v7 PipelineKey & .bss g_fast_pipelines`

### 1. Fixes & Proven GPU Optimizations

- **`plume_deko3d.cpp` (`genericDrops`):** now drops `926`, `932..945`, `950..973`, `1300..1355`, and `1403` so missing specializations never stall on synchronous `uam` compiles.
- **`banjo_deko3d_uam_pressure = true`** (`UAM_BANJO_FLAGS=77247`, `kInitOnly`, loads `deko3d_shaders_f77247.bin`): benchmarked on the top 40 largest Space Marine PS (**`0` fails, `0` scratch**):
  - `old (1471)`: `388,608 B` / **`1,908` GPRs**
  - `old (77247)`: `390,656 B` / **`1,748` GPRs** (`-160`)
  - **`+fltneg default-ON (77247)`**: `390,144 B` / **`1,736` GPRs (`-172` GPRs; 37 better, 2 same, 1 worse)**
- **Compact `PipelineKey` v7 (`296 B`) + `.bss` `g_fast_pipelines[16384]`:** removed `1308..1355` runtime loops and the 3 Phase 3 CVars, reverted `kListVersion = 7` (matches the user's real-Switch `pipeline_list.bin` byte-for-byte), changed `FastPipeline::blend_used/provisional` defaults to `false` → `g_fast_pipelines` moved from `.data` (`18.35 MB`) to **`.bss` (`6.0 MB`)**, shrinking `.data` `21.16 → 2.81 MB` and `spacemarine-nx.nro` `131.78 → 113.38 MB` (**`-18.40 MB`**).
- **`pass_fltneg` (`1403`) default ON (`1u`) in GLSL:** all `1,061` matching shaders (`695` PS + `366` VS) read `-FLT_MAX` from `g_UboShared.v[94u].w` (`SharedConstants::pad_1512[1]`) with **0 spec constants and 0 extra variants**. `deko3d_glsl.bin`: `1,142,912` B (`1,982` shaders, `hi_1308_1355=0`, `flt_1403=1061`, `flt_non_1u=0`, 20 `uam.exe` `77247` spot-compiles `0` fails).

### 2. Precompiled `deko3d_shaders_f77247.bin` (`UAM_BANJO_FLAGS=77247`)

- Predictor (`ult_variant_predict.py`): `3,849` records from all 3 lists (**real-Switch** `W:\output\spacemarine-nx-ult-gpu\log\pipeline_list.bin` [`1,464`], Ryu [`1,834 KB`], PC [`1,090 KB`]; `127/869` PS) → `38,901` predicted pipelines (`W:\temp\predicted_ult_gpu_v7.txt`).
- Compiler (`deko3d_variant_cache.py --no-census-halves --jobs 6`): `62,318` pipelines (all 3 lists + `sm_extra_variants.txt` + predicted) → **`6,876` stage variants**, `0` missing GLSL, **`0` failed**.
- Output: `W:\temp\deko3d_shaders_f77247.bin` (**`25,648,488` B** / `25,047 KB`).

### 3. Build & Mandatory Binary Gates (ALL PASSED)

- **NRO size:** `113,375,940` B (smaller than `v1.0.0` `114,633,412` B and `-18.40 MB` vs Phase 3 v1).
- **Gate 1 (TLS `0x180`):** `threadTlsGet` (`0x5a7fa10`) uses `ldr x0, [x0, #384]`; `__aarch64_read_tp` (`0x5a96908`) uses `ldr x0, [x0, #504]`.
- **Gate 2 (`deko3d`-only + `libnx_410` + no `gcov`):** `real_vk_syms=0`, `stub_vk_syms=1` (`vkDestroyInstance` stub), `dk_syms=3`, `gcov_syms=0`, `libnx_syms=2`, `old_p3_cvars=0`, `g_fast_pipelines` verified in **`.bss` (`b`, `0x600000` B)**.
- **Gate 3 (NACP Author UTF-8):** `12/12` entries == `"Bánh Mì"`.
- **Gate 4 (Clean staging folder):** `W:\output\spacemarine-nx-ult-gpu-v2\` contains only **3 files** (no `renut.elf`):
  - `spacemarine-nx.nro` (`113,375,940` B)
  - `deko3d_shaders_f77247.bin` (`25,648,488` B)
  - `spacemarine-nx.toml` (`2,464` B — `v1.0.0` + `banjo_deko3d_uam_pressure = true` + `log_level = "info"`)

### 4. Real-Switch A/B Test Instructions (`ult-gpu-v2`)

1. Copy **ALL 3 files** from `W:\output\spacemarine-nx-ult-gpu-v2\` (`spacemarine-nx.nro`, `deko3d_shaders_f77247.bin`, `spacemarine-nx.toml`) into `/switch/spacemarine-nx/`. (`deko3d_shaders_f77247.bin` coexists alongside `deko3d_shaders.bin` without overwriting `v1.0.0`'s cache.)
2. Test the same scene at stock handheld clocks (`540p` and `648p` + FSR 1 Lite). Because `log_level = "info"` is enabled, the 10 s log will print exact GPU ms/f, RT ms/f, and DKSH hit/miss stats.
3. To revert instantly to `v1.0.0` / Phase 2 (`ult-cpu`), set `banjo_deko3d_uam_pressure = false` or restore `spacemarine-nx.nro` + `spacemarine-nx.toml`.

---

## Phase 3-fix (`ult-gpu-v2`) Real-Switch Results (`W:\output\spacemarine-nx-ult-gpu-v2\logs\`)

- **DKSH cache (`deko3d_shaders_f77247.bin`):** **`441/441` hits**, **`0` compiles**, **`0` failed**, **`0` blocking stalls (`0 ms`)**.
- **GPU time (heavy combat, `1,560–2,291` draws/f):** **`30.46–37.30 ms/f`** (steady **`33.58 ms/f`** ≈ 30 FPS GPU ceiling at stock `460.8 MHz`).
- **Render thread:** `15.50–20.17 ms/f`; **Core 3 Command Stage:** `0.0 ms` wait / `0` drains / `0` wakes.
- **Bottleneck confirmed:** **100% guest CPU** (`waits = 0.0 / 0.0 / 0.0 / 0.0` on every slow `58–61 ms` frame; `CPU 336–340%/400%`, `c3_idle = 9.4–11.2%`; `Main XThread 52.4%`, `XThread1DF65B80 49.7%`, `SimulationThread 42.3%`, `Task workers 122.6%`) — caused by the +233 newly localized functions still using the pre-Phase-2 PGO `.gcda` profile.

---

## ULTIMATE-PERFORMANCE — Phase 4 (Fresh Switch PGO-gen → PGO-use + LTO)

- **Staged Switch output (final A/B build):** `W:\output\spacemarine-nx-ult-final\`
- **PGO-gen build:** `W:\temp\build_switch_ult_pgo_gen` (`BANJO_PGO=generate`, `BANJO_SWITCH_LTO=OFF`, `KATAMARI_RENUT_HOOKS=ON`, `SASRT_HOT_IN_PLACE=ON`; **`679`** instrumented objects via `__start_gcov_info..__stop_gcov_info = 0x1538`).
- **Fresh Switch profile:** `W:\output\spacemarine-nx-ult-pgo-gen\log\banjo_pgo_1.stream` (`11.0 MB`, recorded on real Switch hardware).
- **Merge (`tools/pgo_merge.py`):** old `pgo-inplace/` moved to `W:\temp\pgo-inplace-v1-bak`; merged **`679` `.gcda` files** (`summary runs = 1, sum_max = 830,231,444`; `679` patched).
- **Final rebuild:** `ninja -t clean` + `ninja -j 10` in `W:\temp\build_switch_ult_cpu` (`BANJO_PGO=use`, `BANJO_SWITCH_LTO=ON`, `BANJO_SWITCH_LTO_JOBS=10`, `ULTIMATE_PERF_ADDR_D=ON`, `BANJO_GENERATED_NO_TRAPPING_MATH=ON`, `LIBNX_ROOT=W:/temp/libnx_410`, `KATAMARI_RENUT_HOOKS=ON`).
- **Coverage mismatches:** **`0`** (the 13 `mismatch` lines in `build_ult_pgo_final.log` are unrelated Vulkan-Headers ODR enum notes).
- **NRO size:** **`112,741,060` B** (`-635 KB` vs `ult-gpu-v2` `113,375,940` B, `-1.89 MB` vs `v1.0.0` `114,633,412` B, `-19.03 MB` vs Phase 3 v1 `131,775,172` B).

### Mandatory Binary Gates (ALL PASSED)

1. **Gate 1 (TLS `0x180`):** `threadTlsGet` (`0x59e53b0`) uses `ldr x0, [x0, #384]`; `__aarch64_read_tp` (`0x59fc2a8`) uses `ldr x0, [x0, #504]`.
2. **Gate 2 (`deko3d`-only + `libnx_410` + NO `gcov_info` + `.bss`):** `real_vk_syms=0`, `stub_vk_syms=1` (`vkDestroyInstance` stub), `dk_syms=3`, **`gcov_syms=0`**, `libnx_syms=2`, `g_fast_pipelines` in **`.bss` (`b`, `0x600000`)**.
3. **Gate 3 (NACP Author UTF-8):** `12/12` entries == `"Bánh Mì"`.
4. **Gate 4 (Clean staging folder):** `W:\output\spacemarine-nx-ult-final\` contains only **3 files** (no `renut.elf`):
   - `spacemarine-nx.nro` (`112,741,060` B)
   - `deko3d_shaders_f77247.bin` (`25,648,488` B)
   - `spacemarine-nx.toml` (`2,464` B — `banjo_deko3d_uam_pressure = true`, `log_level = "info"` for direct A/B comparison against `ult-gpu-v2`; switch `log_level = "warn"` for release)

### Real-Switch A/B Test Instructions (`ult-final`)

1. Copy **3 files** from `W:\output\spacemarine-nx-ult-final\` (`spacemarine-nx.nro`, `deko3d_shaders_f77247.bin`, `spacemarine-nx.toml`) to `/switch/spacemarine-nx/`. (If `deko3d_shaders_f77247.bin` and `spacemarine-nx.toml` are already there from `ult-gpu-v2`, only `spacemarine-nx.nro` needs replacing.)
2. Test the exact same heavy combat scene at stock handheld clocks (`540p` + FSR 1 Lite) and compare `frame time`, `CPU total %`, `Main XThread %`, `Task worker %`, and `FPS` directly against `ult-gpu-v2` (`19.9–26.7 fps`, `37.4–50.2 ms/f`, `GPU 30.5–37.3 ms/f`).
3. Once verified, change `log_level = "warn"` before preparing a release branch / PR.
