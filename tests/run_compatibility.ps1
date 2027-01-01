# No game files, Steam or network required. Use a fresh directory per run
# so a previous log or an installed mod cannot make a check pass.
param([string]$Config = "Release")
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
$bin = Join-Path $repo "build\tests\$Config"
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
# Match the installed executable as well as the version in the startup log.
$launcher = "tmntnet-launcher.exe"
Copy-Item -LiteralPath (Join-Path $repo "build\$Config\$launcher") -Destination $work
$profileFile = Join-Path $work "launcher.ini"
@("[launcher]", "game_dir=$work", "no_play=1", "check_at_start=0", "auto_self=0", "language=en",
  "base=http://127.0.0.1:1", "proxy=none") | Out-File $profileFile -Encoding Unicode
function Confirm-Mode([string]$name, [int]$mode, [bool]$intro) {
  $cfg = Join-Path $work "tmntnet.ini"
  $before = (Get-FileHash -LiteralPath $cfg).Hash
  $opts = '/ini "' + $profileFile + '" /log ' + $name + '.log /snap ' + $name + '.png /after 1500'
  $opts += ' /do settings@150 /do tab_sound@400 /do intro.b1@700 /do movies.next@950'
  Run-Hidden $launcher $opts
  $result = Get-Content -LiteralPath "$work\$name.log" -Raw -Encoding UTF8
  if ($result -notmatch "compatibility mode $mode," -or $result -match 'the game is running' -or
      $result -notmatch 'press intro\.b1' -or $result -notmatch 'press movies\.next' -or
      ($result -match 'press intro\.b1.*NOT on the screen') -eq $intro) { throw "bad $name mode, see $work" }
  if (-not $intro -and $mode -ge 2 -and $before -ne (Get-FileHash -LiteralPath $cfg).Hash) { throw "disabled row written: $name" }
  if (($result -match 'press movies\.next.*NOT on the screen') -ne ($mode -ge 2)) { throw "bad movie control: $name" }
  "PASS: $name"
}
foreach ($forced in 1, 0) {
  if (-not $forced) { New-Item -ItemType File -Path "$work\TMNT.DAT" | Out-Null }
  @('[mod]', "video_only=$forced", "local_only=$forced", '[net]', 'transport=enet',
    '[audio]', 'intro=play', '[ui]', 'debug_window=1') | Set-Content -LiteralPath "$work\tmntnet.ini" -Encoding ASCII
  Run-Hidden "tmnt.exe" "--init-only"
  $log = Get-Content "$work\tmntnet.log" -Raw
  if ($log -match 'P2 binds:|role=|SteamAPI|hooked save_serialize|native NETWORK|DirectSound') {
    throw "unexpected game functions for video_only=$forced (see $work)"
  }
  if ($forced) {
    if ($log -notmatch 'compatibility: mode=video intro=0' -or
        $log -match 'game text:|GetDeviceState|menu_entry') { throw 'video isolation' }
    Confirm-Mode video 3 $false
  } else {
    if ($log -notmatch 'compatibility: unsupported gameplay layout' -or
        $log -notmatch 'compatibility: mode=local intro=0 source=auto' -or
        $log -notmatch 'local: F2 display') { throw 'wrong fallback' }
    Confirm-Mode fallback 2 $false
  }
  if ((Get-Content "$work\savegame.dat.netplay") -ne "original") { throw "changed backup" }
  "PASS: video_only=$forced"
}
# Exercise positive and stale capability reports without modifying the executable.
$report = Get-Content -LiteralPath "$work\tmntnet.log" -Raw -Encoding UTF8
$path = Join-Path $work "tmntnet.log"
$report.Replace("intro=0", "intro=1") | Set-Content -LiteralPath $path -Encoding UTF8
Confirm-Mode detected 2 $true
if ((Get-Content "$work\tmntnet.ini" -Raw) -notmatch 'intro=skip') { throw 'intro did not save' }
$report.Replace("mode=local", "mode=full") | Set-Content -LiteralPath $path -Encoding UTF8
Confirm-Mode standard 1 $false
$report.Replace("source=auto", "source=config") | Set-Content -LiteralPath $path -Encoding UTF8
Confirm-Mode cleared_local 0 $true
$report.Replace("tmnt.exe sha256 ", "tmnt.exe sha256 old") | Set-Content -LiteralPath $path -Encoding UTF8
Confirm-Mode changed_exe 0 $true
Set-Content -LiteralPath "$work\tmntnet-install.txt" -Value '# tmntnet 100.0.0 host install.' -Encoding ASCII
Set-Content -LiteralPath $path -Value $report -Encoding UTF8
Confirm-Mode changed_version 0 $true
"ALL OK"
foreach ($file in "tmnt.exe", "tmntnet.asi", "game_text_test.exe", $launcher) {
  Remove-Item -LiteralPath (Join-Path $work $file)
}
