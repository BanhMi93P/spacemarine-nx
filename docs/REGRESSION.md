# `spacemarine-nx` Regression Checklist & Capture Log

## Final Switch Handheld `720p` (`deko3d`-only) Verification

| Check | Run | Build / Config | Result | Evidence |
|---|---|---|---|---|
| **No NVK / UTF-8 NACP** | Build `W:\temp\build_switch_deko3d` | `PLUME_DEKO3D=ON`, `REXGLUE_SWITCH_NVK=OFF`, `SASRT_HOT_IN_PLACE=ON`, `BANJO_SWITCH_LTO=ON` | **PASS** — `0` `libvulkan.a` in `renut.map`, `nacp_author=Bánh Mì`, `108,010,180` B | `renut.map`, `renut.nacp` |
| **3D LUT R/B Fix** | `emu_rb_fix` (`165 s`) | `1280×720` handheld, SMAA, `clip_spec=false` | **PASS** — `swap=1 -> swap=0`, `swap_rb=1`, `0` stack-fwd diffs (`5,859,724`), true Ultramarine blue armor & red blood | `out/emu_runs/emu_rb_fix/` |
| **Colour Hand-Over A/B** | `emu_rb_handover` (`165 s`) | `banjo_deko3d_color_handover = true` + X/Y melee | **PASS** — `5,706` resolves skipped/10s, `0` lost, `0` flashes, true colors | `out/emu_runs/emu_rb_handover/` |
| **DKSH Cache Merge** | `tools/deko3d_variant_cache.py` | Merged `pipeline_list.bin` + 4 runtime `deko3d.log`s | **PASS** — `1,407` variants (`6,771 KB`), `0` failed, `0` stages without GLSL | `W:\output\spacemarine-nx\deko3d_shaders.bin` |
| **PC Guard Verify** | `pc_guard_verify` (`145 s`) | `SASRT_HOT_GUARD_FORMS=ON`, `286` bulk copies | **PASS** — `51 of 286` reached, **`18,583,124` calls -> `0 differences`**, `14,996,714` stack fwds (`0` diff) | `W:\temp\logs\pc_guard_verify.log` |
| **Post-Opt Combat** | `emu_opt1` (`165 s`) | Final NRO + `1,407` DKSH + `color_handover=true` + X/Y melee | **PASS** — `35.35 fps (emulator)`, `0` `uam` compiles (`735` DKSH hits), SMAA `354/354` frames, true blue armor in open courtyard combat | [Title](regression/switch_deko3d_opt1/captura_003_0045s.png), [Close](regression/switch_deko3d_opt1/captura_008_0121s.png), [Courtyard](regression/switch_deko3d_opt1/captura_009_0136s.png) |
| **4 s Startup Splash (`startup.png`)** | `emu_splash` (`25 s`) | `sm_skip_startup_intro = false` | **PASS** — `SmStartupDialog` ran 4 s (`04:39:09 -> 04:39:13`), transitioned cleanly to Base `0.0.0.3` + TU `0.0.4.3` & D3D init | `out/emu_runs/emu_splash/logs/spacemarine_switch.log` |
| **PC Vulkan Baseline** | `Gate B` (user approved) | `W:\temp\build_pc_renut\renut.exe` | **PASS** — User confirmed (`"xác nhận bản pc ok."`), rebuilt with 3D LUT + `startup.png` fixes | `play_pc.bat`, `play_pc.ps1` |
