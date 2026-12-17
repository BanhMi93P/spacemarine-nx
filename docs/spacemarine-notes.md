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
