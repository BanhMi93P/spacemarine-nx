# spacemarine-nx: one emulator run of the NRO in the patched Ryujinx with this port's own isolated data folder.
# Started minimised; refuses to start while any Ryujinx runs or when the free commit memory is under -MinCommitGB;
# stops only the process it started.
#   powershell -File tools/run_ryujinx.ps1 -Seconds 180 -Name emu1 [-Toml <a spacemarine-nx.toml>]
param([int]$Seconds = 240, [string]$Name = "emu", [string]$Toml = "", [double]$MinCommitGB = 4, [string]$Build = "switch_deko3d")
$root = Split-Path -Parent $PSScriptRoot
$wsRoot = Split-Path -Parent $root
$ryu = "G:\!Project\!port\Asuras Wrath\temp\ryujinx\build\Ryujinx.exe"
$data = Join-Path $wsRoot "temp\ryu-data\spacemarine"
# Ryujinx starts an NRO without argv: the app then takes REX_SWITCH_FALLBACK_EXE (app/CMakeLists.txt) as its own path.
$sd = Join-Path $data "sdcard\switch\spacemarine-nx"
$nro = Join-Path $sd "spacemarine-nx.nro"
$out = Join-Path $root "out\emu_runs\$Name"
if (-not (Test-Path $ryu)) { Write-Output "missing Ryujinx at $ryu"; exit 5 }
if (Get-Process -Name Ryujinx -ErrorAction SilentlyContinue) { Write-Output "a Ryujinx is running (another port's?): not starting"; exit 2 }
$os = Get-CimInstance Win32_OperatingSystem
$freeCommit = $os.FreeVirtualMemory / 1MB
if ($freeCommit -lt $MinCommitGB) { Write-Output ("free commit memory {0:N1} GB < {1} GB: not starting" -f $freeCommit, $MinCommitGB); exit 3 }
$built = Join-Path $wsRoot "temp\build_$Build\renut.nro"
if (-not (Test-Path $built)) { $built = Join-Path $root "app\out\$Build\renut.nro" }
if (-not (Test-Path $built)) { Write-Output "no NRO at $built"; exit 4 }
New-Item -ItemType Directory -Force $sd | Out-Null
Copy-Item $built $nro -Force
if ($Toml) { Copy-Item $Toml (Join-Path $sd "spacemarine-nx.toml") -Force }
# Guard/verify keys still report notes if the build cache is available and disables them.
$cache = Join-Path $wsRoot "temp\build_$Build\CMakeCache.txt"
if (-not (Test-Path $cache)) { $cache = Join-Path $root "app\out\$Build\CMakeCache.txt" }
# renut-ultimate (2026-11-11, port 81; sasrt-nx's machine copies in place): an NRO with the copies in place (the
# everyday and release builds) reads no copy's key and runs no guard, no counting form and no A/B target 70.
$inPlace = (Test-Path $cache) -and (Select-String -Path $cache -Pattern '^SASRT_HOT_IN_PLACE:BOOL=(ON|1|TRUE|YES|Y)$' -Quiet)
if ($Toml -and $inPlace -and
    (Select-String -Path $Toml -Pattern ('^\s*(banjo_hot_guard_calls|banjo_hot_guard_period)\s*=\s*[1-9]|' +
        '^\s*(banjo_cpu_verify|banjo_hot_count)\s*=\s*true|^\s*banjo_cpu_native_\w+\s*=\s*false|' +
        '^\s*banjo_renut_ab_targets?\s*=.*\b70\b') -Quiet)) {
    Write-Output ("note: app\out\$Build has the copies in place (SASRT_HOT_IN_PLACE ON): the toml's copy keys, guard / " +
                  "verify keys, banjo_hot_count and A/B target 70 do nothing there (tools\build_switch_guard.bat, then " +
                  "-Build switch-guard)")
}
if ($Toml -and -not $inPlace -and (Test-Path $cache) -and
    (Select-String -Path $cache -Pattern '^SASRT_HOT_GUARD_FORMS:BOOL=(OFF|0|FALSE|NO|N)$' -Quiet) -and
    (Select-String -Path $Toml -Pattern '^\s*(banjo_hot_guard_calls|banjo_hot_guard_period)\s*=\s*[1-9]|^\s*banjo_cpu_verify\s*=\s*true' -Quiet)) {
    Write-Output ("note: app\out\$Build has no guard forms (SASRT_HOT_GUARD_FORMS OFF): the toml's guard / verify " +
                  "keys check no native copy (tools\build_switch_guard.bat, then -Build switch-guard)")
}
New-Item -ItemType Directory -Force $out | Out-Null
$logs = Join-Path $sd "logs"
$sdLogsRoot = Join-Path $data "sdcard\logs"
$dekoLog = Join-Path $sd "deko3d.log"
$rexStderr = Join-Path $data "sdcard\switch\rex_stderr.log"
$rexProf = Join-Path $data "sdcard\switch\rex_profile.log"
$banjoProf = Join-Path $data "sdcard\switch\banjo_profiler.log"
if (Test-Path $logs) { Remove-Item -Recurse -Force $logs -ErrorAction SilentlyContinue }
if (Test-Path $sdLogsRoot) { Remove-Item -Recurse -Force $sdLogsRoot -ErrorAction SilentlyContinue }
Remove-Item $dekoLog, $rexStderr, $rexProf, $banjoProf -ErrorAction SilentlyContinue
Remove-Item (Join-Path $out "ryujinx_stdout.txt"), (Join-Path $out "ryujinx_stderr.txt") -ErrorAction SilentlyContinue
# System dotnet is on PATH; only set DOTNET_ROOT if explicitly needed.
$started = Get-Date
$p = Start-Process -FilePath $ryu -ArgumentList @("-r", "`"$data`"", "`"$nro`"") -PassThru -WindowStyle Minimized `
     -RedirectStandardOutput (Join-Path $out "ryujinx_stdout.txt") -RedirectStandardError (Join-Path $out "ryujinx_stderr.txt")
Write-Output ("started Ryujinx pid {0} (free commit {1:N1} GB)" -f $p.Id, $freeCommit)
$deadline = (Get-Date).AddSeconds($Seconds)
while ((Get-Date) -lt $deadline -and -not $p.HasExited) { Start-Sleep -Seconds 3 }
if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force; Write-Output "stopped pid $($p.Id) after $Seconds s" }
else { Write-Output "Ryujinx exited by itself (code $($p.ExitCode))" }
Start-Sleep -Seconds 2
$outLogs = Join-Path $out "logs"
New-Item -ItemType Directory -Force $outLogs | Out-Null
if (Test-Path $logs) { Copy-Item (Join-Path $logs "*") $outLogs -Recurse -Force }
if (Test-Path $sdLogsRoot) { Copy-Item (Join-Path $sdLogsRoot "*") $outLogs -Recurse -Force }
if (Test-Path $dekoLog) { Copy-Item $dekoLog (Join-Path $outLogs "deko3d.log") -Force }
if (Test-Path $rexStderr) { Copy-Item $rexStderr (Join-Path $outLogs "rex_stderr.log") -Force }
if (Test-Path $rexProf) { Copy-Item $rexProf (Join-Path $outLogs "rex_profile.log") -Force }
if (Test-Path $banjoProf) { Copy-Item $banjoProf (Join-Path $outLogs "banjo_profiler.log") -Force }
# Collect only top-level SD and sd/capturas PNGs (never recurse into game/ or Update/ junctions).
$capDirs = @($sd, (Join-Path $sd "capturas")) | Where-Object { Test-Path $_ }
foreach ($d in $capDirs) {
    Get-ChildItem $d -Filter "*.png" -File -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -ge $started } |
        Move-Item -Destination $out -Force
}
Get-ChildItem $out -Recurse | Select-Object FullName, Length
