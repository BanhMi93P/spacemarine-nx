Warhammer 40,000: Space Marine — Nintendo Switch (deko3d, v1.0.2 Release)

1. Extract this archive so the folder sits at:
   sdmc:/switch/spacemarine-nx/
   (Default: 540p + MAKO Scaler FP16, LSFG 30 x2 at 540p Performance/Quarter flow when Lossless.dll is present,
    and crash-only logging to logs/rex/rex_crash.log.)
2. Optional LSFG Frame Generation:
   Place your own Lossless.dll in:
   - sdmc:/config/lsfg/Lossless.dll (shared), OR
   - sdmc:/switch/spacemarine-nx/lsfg/Lossless.dll
   It auto-compiles once on Switch. If absent, LSFG is bypassed cleanly with zero throttle.
3. Copy your legally dumped Xbox 360 game files (USA/Europe, Title ID 5451082C, Media ID 2122F82E):
   - game/default.xex + data/ ... -> sdmc:/switch/spacemarine-nx/game/
   - Title Update 4 (TU4, tu00000003_00000000 or default.xexp) -> sdmc:/switch/spacemarine-nx/update/
   - Optional DLC (Exterminatus STFS 7C978B825C62D7D9CA0369D568AF3DA0654C897E54) -> sdmc:/switch/spacemarine-nx/dlc/
4. Launch via a Sphaira 39-bit NSP Forwarder (recommended; unlocks 4 cores after the 2nd launch).
5. Hold + and - (400 ms) any time in-game to open the live Settings & Graphics menu.
