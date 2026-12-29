# No game files, Steam or network required. Use a fresh directory per run
# so a previous log or an installed mod cannot make a check pass.
param([string]$Config = "Release")
$ErrorActionPreference = "Stop"
$bin = Join-Path $PSScriptRoot "..\build\tests\$Config"
$work = Join-Path $bin ("compat-" + [Guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $work | Out-Null
foreach ($file in "tmnt.exe", "tmntnet.asi", "game_text_test.exe") {
  Copy-Item -LiteralPath (Join-Path $bin $file) -Destination $work
}
function Run-Hidden($exe, $arguments) {
  $p = Start-Process -FilePath "$work\$exe" -ArgumentList $arguments -WorkingDirectory $work -PassThru -WindowStyle Hidden
  if (-not $p.WaitForExit(15000)) { $p.Kill(); throw "timeout: $exe" }
  if ($p.ExitCode -ne 0) { throw "$exe $arguments failed ($($p.ExitCode))" }
}
Run-Hidden "game_text_test.exe" "auto en"
Run-Hidden "game_text_test.exe" "ru ru"
"PASS: system lettering without game data"
Set-Content "$work\savegame.dat.netplay" "original" -Encoding ASCII
foreach ($forced in 1, 0) {
  if (-not $forced) { New-Item -ItemType File -Path "$work\TMNT.DAT" | Out-Null }
  Set-Content "$work\tmntnet.ini" "[mod]`r`nvideo_only=$forced`r`n[net]`r`ntransport=enet" -Encoding ASCII
  Run-Hidden "tmnt.exe" "--init-only"
  $log = Get-Content "$work\tmntnet.log" -Raw
  if ($log -notmatch 'video only: display and graphics' -or
      $log -match 'P2 binds:|game text:|role=|hooked DirectInput|SteamAPI|DirectSound') {
    throw "unexpected startup for video_only=$forced (see $work)"
  }
  if (($log -match 'compatibility: unsupported gameplay layout') -ne ($forced -eq 0)) { throw "wrong fallback" }
  if ((Get-Content "$work\savegame.dat.netplay") -ne "original") { throw "changed backup" }
  "PASS: video_only=$forced"
}
foreach ($file in "tmnt.exe", "tmntnet.asi", "game_text_test.exe") {
  Remove-Item -LiteralPath (Join-Path $work $file)
}
