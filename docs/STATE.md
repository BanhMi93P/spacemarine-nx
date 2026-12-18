# `spacemarine-nx` Project State

**Game:** Warhammer 40,000: Space Marine (`TitleID = 0x5451082C`, `MediaID = 0x2122F82E`, XDK `2.0.20500.16384` `D3D9LTCG`)  
**Versions:** Base `0.0.0.3` + Title Update `0.0.4.3` (`default.xexp`) + STFS DLC Installer (*Exterminatus*)  
**Author:** Bánh Mì  

## Platform Targets & Gates

| Target | Backend | Build Dir | Status | Notes |
|---|---|---|---|---|
| **PC (Windows x64)** | Renut Vulkan (`banjo_renderer = "renut"`, `renut_gpu_backend = "vulkan"`) | `W:\temp\build_pc_renut` | **Gate B Approved** | Verified visuals (`REG-01..REG-08`), SMAA, XMA audio, and PC guard `0 differences` across `18,583,124` calls (`51 of 286` bulk copies reached). |
| **Nintendo Switch** | Renut `deko3d`-only (`PLUME_DEKO3D=ON`, `REXGLUE_SWITCH_NVK=OFF`, `libnx 4.10+`) | `W:\temp\build_switch_pgo_use` | **`BANJO_PGO=use + LTO` + Predicted Shader Cache Ready** | Real-Switch PGO profile merged (`679` `.gcda` from `banjo_pgo_1.stream`, `0` coverage warnings), `g_rt_alt` alternate-format resolve cache (`textures.cpp`), **`10,185` DKSH variants (`32,949,892` B, `0` failed; includes `28,605` predicted pipelines from `pipeline_list_sample.bin`)**, `--bound` SMAA PS + `renut_smaa_target_framebuffers`, `tls_array` at `0x180` (`libnx_410`), `0` `libvulkan.a` symbols, UTF-8 `Bánh Mì` (`12` entries), `gcov_info` absent, `kFastPipelines=16384`, `banjo_system_core=2`, `286` bulk copies in-place, Switch menus preserved (`input_xbox_layout = false`) + combat-only action remap (`sm_remap_gameplay_buttons = true`). |

## Output Artifact Layout (`W:\output\spacemarine-nx\`)
- `spacemarine-nx.nro` (`114,633,412` B) — `BANJO_PGO=use + LTO` `deko3d`-only Switch NRO (`libnx 4.10+`, HOS 21.0.0+ TLS `0x180` safe; symbolicated ELF stays on PC at `W:\temp\build_switch_pgo_use\renut`)
- `deko3d_shaders.bin` (`32,949,892` B) — `10,185` precompiled + predicted DKSH variants (`uam110-sw8-bnx7`)
- `spacemarine-nx.toml`, `renut_play.toml`, `renut_ab.toml`, `renut_safe.toml`
- `README.md`, plus `game/`, `Update/`, `dlc/`, `logs/` folders

## CG-13 & Codegen Integrity
- Denormal / FP flush mode sites (8 sites audited on Base+TU `0.0.4.3`, `BLUR_FPCR_ONE_MODE=ON` on Switch).
- `built_ptr_scan`: `0` missing candidates; `switch_check.py`: `0` truncated / `0` wrong targets / `0` missed.
- `stack_forward.py` runtime check: `0 differences` across `14,996,714` checked loads (PC guard) and `5,859,724+` checked loads (Switch `emu_rb_fix`).
