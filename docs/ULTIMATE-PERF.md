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
