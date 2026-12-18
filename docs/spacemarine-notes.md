# Space Marine (`spacemarine-nx`) Technical Notes

**Title ID:** `5451082C` | **Media ID:** `2122F82E` | **XDK:** `2.0.20500.16384` (`D3D9LTCG`)  
**Base Version:** `0.0.0.3` -> **TU Patched Version:** `0.0.4.3` (`default.xexp`)

---

## 1. Environment & Base Cleanup (Phase 2A)
- Virtual drive **`W:`** mapped to `E:\!port\Warhammer 40,000 - Space Marine` via `tools/env_init.ps1` (`T:` was already in use on this host); all temp/cache paths (`TEMP`, `TMP`, `PIP_CACHE_DIR`, `PYTHONPYCACHEPREFIX`, `CCACHE_DIR`, `SCCACHE_DIR`, `VCPKG_DEFAULT_BINARY_CACHE`, `CARGO_TARGET_DIR`) redirected to `W:\temp\...` (0 bytes written to `C:`).
- Toolchain verified: Clang `23.1.3` (`C:\Program Files\LLVM\bin`), MSVC `14.44.35207` (`D:\Visual Studio`), VS CMake + Ninja, Python `3.11`, devkitA64 r28 GCC `15.1.0`.
- Base Katamari removal:
  - Deleted Katamari-only configs, hooks, hot lists, WMV/stage-diag C++, PGO profiles, and Katamari tools.
  - Replaced `katamari_keys.cpp` -> `app/src/spacemarine_keys.cpp` (retaining shared CVARs/frame limiter symbols).
  - Kept `KATAMARI_RENUT_HOOKS=OFF` in `app/cmake/banjo_renut_gpu.cmake` for initial PC Vulkan bring-up before remapping XDK `2.0.20500` D3D hooks.
  - Disabled `non_volatile_as_local`, `elide_lr_stores`, `non_argument_as_local`, and Katamari `setjmp_address`/`longjmp_address` in `app/renut_config.toml` until Space Marine's CRT/liveness audits complete.
  - Fixed Python 3.11 compatibility in `tools/xex_info.py` and `tools/deko3d_package_extract.py` (`zstandard` fallback).
  - Embedded `256×256` baseline JPEG icon (`app/icon/spacemarine_icon.jpg`, `31,372` B from `icon.jpg`) and `app/assets_ui/installer.png` (`1280×720` PNG).

---

## 2. XEX, Title Update Patch & Code Generation
- **Patched Image (`out/renut_image.bin`):**
  - Base `default.xex`: `ImageBase = 0x82000000`, `ImageSize = 0x014A0000`, `EntryPoint = 0x8223F1B0`, `Ver = 0.0.0.3`, dynamic imports `xam.xex` (214 records) & `xboxkrnl.exe` (355 records), `569` import records total.
  - TU `default.xexp`: `delta_patch_descriptor` `digest_source = 5e2dca6f19379bd5006931538832d2dc8cbf6b6e`. Applied cleanly at codegen (`0.0.0.3 -> 0.0.4.3`, patched `ImageSize = 0x01520000` [`82000000+1520000`]).
  - PE Sections (patched): `.rdata 0x82000400..0x82190D3C`, `.pdata 0x82190E00..0x821F37D0`, `.text 0x82200000..0x8313E6E4`, `PSFD00 0x8313E800..0x831438EC`, `.data 0x83150000..0x8342E978`, `.tls 0x8342EA00..0x8342EA35`.
- **Function Boundaries (`app/config/renut_funcs.toml`):**
  - First codegen hit 3 `UnresolvedCall` errors; each verified in `out/renut_image.bin`:
    1. `0x82B75DF8..0x82B75E68` — mid-function `blr` at `0x82B75E5C` split trailing `0x82B75E60 mr r8,r10; b 0x82B75E34` from its owner.
    2. `0x82BB11F8..0x82BB12E8` — mid-function `blr` at `0x82BB1290` split trailing `0x82BB12DC b 0x82BB1288` / `0x82BB12E0 li r3,0; blr`.
    3. `0x82F4E9A8..0x82F4E9E8` — 16-instruction leaf initializer tail-called from `0x83111F20`.
  - Second codegen (`545` files written, `86,590` functions, `3,955,058` guest instructions) succeeded in `236.8s`.
  - **Pending codegen items for Phase 2B:**
    - `Unresolved conditional branch to 0x824A388C from 0x824A38BC` — mid-function `blr` at `0x824A3890`; fix with `"0x824A3880" = { end = 0x824A38DC }`.
    - 21 `Unexpected float16_4 pack instruction` warnings around `0x82BC37BC..0x82BC4348`.

---

## 3. Codegen Audits & Censuses (Phase 2A)
- **`built_ptr_scan.py`:** `30` candidates across `86,870` registered / `50,490` `.pdata` functions (`0x822B1268` .. `0x830A4C38`). Pending per-candidate disassembly check & registration in `app/overrides.toml` in Phase 2B.
- **`switch_check.py` (`--code 82200000:8313E6E4`):**
  - `bctr`: `{'indirect': 2098, 'half': 24, 'absolute': 437, 'byte': 18}`; generated: `476` switches, `1763` indirect.
  - **`truncated: 1`** (`sub_82ED44D8 bctr 0x82ED4760`, bound 20, generated 1 case)
  - **`wrong targets: 1`** (`sub_8238D800 bctr 0x8238DA7C`, bound 79, generated switch on `r6` instead of `r11`)
  - `table jumps with no generated code: 1` (`bctr 0x8306287C`, bound 17)
  - `odd shapes: 4` (`0x82B712C8`, `0x82B71338`, `0x83038CD8`, `0x8303A228`)
  - `extra cases: 1`, `missed: 0`, `rewritten index: 0`, `no bound: 0`.
- **`post_codegen.py`:** Completed cleanly (exit `0`). Note `leaf_dead_stores` still saw stale Katamari `82xxxxxx` references in unbuilt/commented shared files (`state.cpp` 17, `widescreen.cpp` 4, `banjo_pool_lock.cpp` 3, etc.).
- **`cc_entry_census.py`:**
  - `pointer-reached functions reading v0 or v32-v63 on entry`: **`v60`** (`1`: `82260EC0`), **`v63`** (`1`: `82593198`).
  - Needs `app/config/scratch_vectors_read_on_entry.txt` (or `SASRT_REG_LIVENESS_HOOKS_ABI=0`) before enabling liveness-based machine copies.
- **`cc_exit_census.py` & `cc_exit_reads.py`:**
  - `123` of `42,453` indirect call sites read an `EXIT_DEAD` register after the call (`182` reads / `11` forms).
  - Includes value-dependent reads at `823845B8@165/@361` (`cmplwi cr6,r10,16` reading `r10`) and `8260EAF0@313` (`lwz`/`cmpld` reading `r6, r7, r8`). Inspect in Phase 2B or set `SASRT_REG_LIVENESS_EXIT_ABI=0`.

---

## 4. Complete Shader Container Census (`0x102A1100` PS / `0x102A1101` VS)
| Source | Total PS | Unique PS | Total VS | Unique VS | Notes |
|---|---:|---:|---:|---:|---|
| `W:\game\data\game.xsc` | 886 | 851 | 2,509 | 1,108 | Uncompressed `\x01LSX` v45 container |
| `W:\spacemarine-nx\out\renut_image.bin` | 20 | 18 | 5 | 5 | Embedded in patched `0.0.4.3` XEX |
| `W:\game\**\*.op360` + other files | 0 | 0 | 0 | 0 | Scanned all `2,312` `.op360` (`2,312` zlib streams) + raw |
| `W:\dlc-update\update\**\*.op360` + other | 0 | 0 | 0 | 0 | Scanned all `28` `.op360` (`28` zlib streams) + raw |
| `W:\dlc-update\dlc\**\*.op360` + other | 0 | 0 | 0 | 0 | Scanned all `21` `.op360` (`21` zlib streams) + raw |
| **Grand Total (SHA-1 Deduplicated)** | — | **869** | — | **1,113** | **`1,982` unique shaders total** |

---

## 5. Phase 2B-1 Verification, Shader Dump & D3D9LTCG Matching (2026-12-17)
- **Clean Codegen & Overrides:**
  - Added `"0x824A3880" = { end = 0x824A38DC }` in `app/config/renut_funcs.toml`.
  - Added `"0x83062840" = { end = 0x830629B8 }` (vtable ref at `0x8215E850`, owns `bctr 0x8306287C`), all `30` verified `built_ptr_scan` callbacks, and both `[[switch_tables]]` overrides (`0x8238DA7C` bound 79 on `r11`, `0x82ED4760` bound 20 on `r11`) to `app/overrides.toml`.
  - Added `v63` (`sub_82593198` stores uninitialized `v63` before load) to `app/config/scratch_vectors_read_on_entry.txt`. Verified `sub_82260EC0` `v60` is a false positive (`vpkuwus128` writes full 128 bits before `vpkuhum128` reads `v60`). Keep `SASRT_REG_LIVENESS_EXIT_ABI=0` until `sub_823845B8` / `sub_8260EAF0` are audited.
  - Re-ran `codegen.ps1` (exit `0`, `0` `UnresolvedCall`, `0` `Unresolved conditional branch`) and `post_codegen.py` (exit `0`, `86,614` functions).
  - Re-verified `switch_check.py --code 82200000:8313E6E4`: **`truncated: 0`, `wrong targets: 0`, `missed: 0`, `table jumps with no generated code: 0`** (`477` switches, `1,786` indirect, `4` benign fn-ptr-table odd shapes).
  - **Pending codegen items / gap pointers resolved in Phase 2B:** Fixed `0x824A3880..0x824A38DC`, `0x83062840`, `30` `built_ptr_scan` callbacks, `2` `switch_tables`, plus `136` gap data pointers via `tools/pointer_fixpoint.py` (`86,737` functions, `3,956,124` instructions; `0` unresolved calls/branches, `0` truncated/wrong switches, `0` `built_ptr_scan` candidates).
  - Detailed XDK `2.0.20500.16384 D3D9LTCG` audit saved in `W:\temp\phase2b_sm_d3d_audit.txt` and `W:\temp\phase2b_rs_ss.txt` (`sub_82232610` `Direct3D_CreateDevice`, `sub_8223D700` `CDevice_Initialize`, `sub_8223CDF0` `InitializeApiState`, `101` RS + `20` SS setters, `kDeviceOffset*` offsets shifted `-128` bytes vs TEW in `0x318C..0x3290`, `Constants` at `+0x480`).
- **Shader Dump (`tools/renut_shader_dump.py --extra-files`):**
  - Dumped `W:\spacemarine-nx\out\renut_shader_dump`: **`869` `ps_*.bin` + `1,113` `vs_*.bin` = `1,982` unique containers**.
- **Emulated PC Reference (`W:\temp\build_pc_emu\renut.exe`, `-DBANJO_RENUT_RENDERER=OFF`):**
  - Configured with `C:/tools/bin/glslangValidator.exe` (`BANJO_GLSLANG_VALIDATOR`), added `#if BANJO_RENUT_RENDERER` guards + `OnGameThreadWait` stub in `app/src/spacemarine_keys.cpp`.
  - Booted `0.0.4.3` with `--game_data_root=W:/game --update_data_root=W:/dlc-update/update`: mounted `2,567` base + `104` TU entries, applied `default.xexp`, passed `44534/44534` self-checks, initialized `5451082C` shader storage & Xenos Vulkan pipeline creation (`Creating graphics pipeline state with VS 1E6883FCCDE1F688`), then hit `[FATAL] Call to invalid or unregistered function at guest address 0x82BDE238` (vtable method at `0x820C4678` inside gap `0x82BDE208..0x82BDE310`).
  - `tools/pointer_scan.py` on `app/generated` gaps identified **`74` data-pointer targets in unclaimed gaps** (including `0x82BDE238` and `0x82572280`); `tools/pointer_fixpoint.py` should resolve all vtable/callback gaps in Phase 2B-2.
- **XDK `2.0.20500` `D3D9LTCG` Function Matching (`W:\temp\phase2b_d3d_match.txt` vs TEW `2.0.21256`):**
  - `GuestGetCurrentThreadId`: `0x8221EA98` (`816D0100 806B014C 4E800020`).
  - `VdGlobalDevice` pointer load in `sub_8223D700` (`CDevice_Initialize`): `0x8200068C` (title process) / `0x82000688` (non-title); `CriticalSection0/1` at `+15220` / `+15248`.
  - Core D3D matches (`0.80..1.00`): `CDevice_Initialize` `0x8223D700` (`0.93`), `D3DDevice_Swap` `0x8223B328` (`0.89`), `D3DDevice_DrawIndexedVertices` `0x8221A5E0` (`0.97`), `D3DDevice_DrawVertices` `0x82218F00` (`0.80`), `D3DDevice_Resolve` `0x822175D0` (`0.82`), `D3D_ClearF` `0x8221DC88` (`0.99`), `CDevice_KickOff` `0x8220D480` (`1.00`), `BlockOnFence` `0x822086E0` (`1.00`), plus `24` state/shader/resource helpers at `0.86..1.00`.


---

## 6. Switch `deko3d`-Only Bring-Up, Fixes & Phase 4 Optimization (2026-12-18)
- **Renderer / Package (`W:\output\spacemarine-nx\`):**
  - `spacemarine-nx.nro` (`108,010,180` B): `PLUME_DEKO3D=ON`, `REXGLUE_SWITCH_NVK=OFF` (`0` `libvulkan.a` references in `renut.map`), `BLUR_FPCR_ONE_MODE=ON`, `SASRT_HOT_IN_PLACE=ON`, `BANJO_SWITCH_LTO=ON` (4 jobs), UTF-8 NACP author `"Bánh Mì"`.
  - `deko3d_shaders.bin` (`6,934,028` B): `1,407` precompiled DKSH variants (`0` `uam` compiles across 165 s `emu_opt1` combat run).
  - Locked `1280×720` handheld with SMAA (`banjo_renut_smaa_after_ps = "6778C044744E2F27"`), `sasrt_gpu_clip_spec = false`, `banjo_deko3d_color_handover = true`, `blur_renut_wipe_overwritten = true`, and separate `startup.png` (`kSmStartupPng`, 4 s intro) vs `installer.png` (`kSmInstallerPng`, STFS Update/DLC installer).
- **3D LUT Red/Blue Channel Swap Fix:**
  - Fixed `SyncResolve2DTo3DLocked` (`app/src/renut_engine/gpu/render/textures.cpp`), `MaterialiseHandOverLocked` (`draw.cpp`), and `BindEffects::resolve_3d_source` / `RefreshBindingLocked` so `40F15684 (32×1024, swap=1) -> 40F142E0 (32×32×32, swap=0)` reconciles R/B channel order and is never clobbered back from stale guest RAM.
- **CPU Bulk Localization:**
  - `app/src/cpu/hot/localized_bulk.txt`: `286` bulk copies across 12 shards from 4 Switch combat ARM profiles + top PC combat hotspots.
  - PC guard verification (`SASRT_HOT_GUARD_FORMS=ON`, `--banjo_cpu_verify=true`): `0 differences` across `18,583,124` compared calls (`51 of 286` reached), plus `0 differences` across `14,996,714` stack forwards.
  - Post-opt `emu_opt1` combat: `35.35 fps (emulator)`, `10.23–12.18 ms/frame` render thread busy, Task Worker generated-code share reduced to `8.3%–9.5%`. Stock-clock Gate C verification requires real Switch hardware logs via `renut_ab.toml`.
