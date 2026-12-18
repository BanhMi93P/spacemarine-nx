# `spacemarine-nx` Project State

**Game:** Warhammer 40,000: Space Marine (`TitleID = 0x5451082C`, `MediaID = 0x2122F82E`, XDK `2.0.20500.16384` `D3D9LTCG`)  
**Versions:** Base `0.0.0.3` + Title Update `0.0.4.3` (`default.xexp`) + STFS DLC Installer (*Exterminatus*)  
**Author:** Bánh Mì  

## Platform Targets & Gates

| Target | Backend | Build Dir | Status | Notes |
|---|---|---|---|---|
| **PC (Windows x64)** | Renut Vulkan (`banjo_renderer = "renut"`, `renut_gpu_backend = "vulkan"`) | `W:\temp\build_pc_renut` | **Gate B Approved** | Verified visuals (`REG-01..REG-08`), SMAA, XMA audio, and PC guard `0 differences` across `18,583,124` calls (`51 of 286` bulk copies reached). |
| **Nintendo Switch** | Renut `deko3d`-only (`PLUME_DEKO3D=ON`, `REXGLUE_SWITCH_NVK=OFF`, `libnx 4.10+`) | `W:\temp\build_switch_deko3d` | **Round-3 Controls, Upscalers & 14 Hidden Settings Ready** (`Gate C` optimization pass) | Default boots locked native `1280×720` handheld, SMAA active (`6778C044744E2F27`), `tls_array` at `0x180` (`libnx_410`), `0` `libvulkan.a` in `renut.map`, UTF-8 `Bánh Mì` in `renut.nacp`, `1,407` DKSH shader variants (`0` `uam` compiles on real Switch), `286` bulk copies in-place, face layout (`input_xbox_layout = true`: `Y`=Strike, `X`=Stun, `A`=Use/Execute, `B`=Evade/Jump Pack), hold `+`&`-` (400 ms) Settings/Debug menu (540p/648p/720p, upstream MAKO Scaler & FSR 1 Full/Lite, World/Char shadow resolution & caster filters, Motion Blur, 14 live/restart graphics & Havok cloth toggles, splash toggle removed). |

## Output Artifact Layout (`W:\output\spacemarine-nx\`)
- `spacemarine-nx.nro` (`108,174,020` B) — `deko3d`-only optimized Switch NRO (`libnx 4.10+`, HOS 21.0.0+ TLS `0x180` safe; symbolicated ELF stays on PC at `W:\temp\build_switch_deko3d\renut`)
- `deko3d_shaders.bin` (`6,934,028` B) — `1,407` precompiled DKSH variants
- `spacemarine-nx.toml`, `renut_play.toml`, `renut_ab.toml`, `renut_safe.toml`
- `README.md`, plus `game/`, `Update/`, `dlc/`, `logs/` folders

## CG-13 & Codegen Integrity
- Denormal / FP flush mode sites (8 sites audited on Base+TU `0.0.4.3`, `BLUR_FPCR_ONE_MODE=ON` on Switch).
- `built_ptr_scan`: `0` missing candidates; `switch_check.py`: `0` truncated / `0` wrong targets / `0` missed.
- `stack_forward.py` runtime check: `0 differences` across `14,996,714` checked loads (PC guard) and `5,859,724+` checked loads (Switch `emu_rb_fix`).
