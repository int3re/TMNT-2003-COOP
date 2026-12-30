# Tests a fresh launcher profile, silent setup and a local copy of a release feed.
# No user settings, installed game or network access required. ASCII for PowerShell 5.1.
param([string]$Config = "Release")
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot -Parent
$bin = Join-Path $repo "build\$Config"
$work = Join-Path $repo ("build\tests\$Config\language-" + [Guid]::NewGuid().ToString("N"))
$game = Join-Path $work "game folder"
$profileFile = Join-Path $work "launcher.ini"
$gameIni = Join-Path $game "tmntnet.ini"
New-Item -ItemType Directory -Path $game | Out-Null
Copy-Item -LiteralPath "$bin\tmntnet-launcher.exe", "$bin\tmntnet-setup.exe" -Destination $work
Copy-Item -LiteralPath "$bin\tmntnet-launcher.exe" -Destination "$game\TMNT.EXE"
@("[launcher]", "game_dir=$game", "language=ru", "base=http://127.0.0.1:1",
  "check_at_start=0", "no_play=1", "auto_self=0", "proxy=none") | Out-File $profileFile -Encoding Unicode

function Invoke-Hidden([string]$app, [string]$name, [string]$options) {
  $log = Join-Path $work "$name.log"
  $params = '/ini "' + $profileFile + '" ' + $options
  if ($app -eq 'setup') {
    $env:TMNTNET_SETUP_LOG = $log
    $params += ' /quiet /host "' + $game + '"'
  } else {
    $params += ' /log "' + $log + '"'
    if ($options -notmatch '/feed') { $params += ' /snap "' + $work + '\' + $name + '.png" /after 1500' }
  }
  $p = Start-Process -FilePath "$work\tmntnet-$app.exe" -ArgumentList $params -WorkingDirectory $work -PassThru -WindowStyle Hidden
  if (-not $p.WaitForExit(20000)) { $p.Kill(); throw "timeout in $name" }
  if ($p.ExitCode -ne 0) { throw "$name exited $($p.ExitCode), see $work" }
  Get-Content -LiteralPath $log -Raw -Encoding UTF8
}
function Confirm-Result([string]$what, [bool]$ok) {
  if (-not $ok) { throw "FAIL $what, see $work" }
  Write-Host "PASS $what"
}
$beforeCache = $env:TMNTNET_LAUNCHER_CACHE
$beforeLog = $env:TMNTNET_SETUP_LOG
try {
  $env:TMNTNET_LAUNCHER_CACHE = (New-Item -ItemType Directory -Path "$work\cache").FullName
  $ru = Invoke-Hidden setup ru ''
  Confirm-Result 'setup uses Russian' ($ru -match '^[\u0400-\u04ff]+ [\u0400-\u04ff]+\.')
  $first = Invoke-Hidden launcher change '/do en@150 /do settings@400 /do f2@750'
  Confirm-Result 'switch to English, enable F2' ($first -match '(?s)language=ru.*language=en.*F2=on')
  $en = Invoke-Hidden setup en ''
  Confirm-Result 'setup reads the shared language after restart' ($en -match 'Mod installed\.')
  $cfg = Get-Content -LiteralPath $gameIni -Raw
  Confirm-Result 'upgrade keeps F2 and independent game language' ($cfg -match 'debug_window=1' -and $cfg -match 'language=auto')
  $again = Invoke-Hidden launcher restart '/do ru@250 /do settings@500 /do f2@900'
  Confirm-Result 'English persists, switch back to Russian' ($again -match '(?s)language=en.*language=ru.*F2=off')
  $profileText = Get-Content -LiteralPath $profileFile -Raw
  Confirm-Result 'profile preserved' ($profileText.Contains("game_dir=$game") -and $profileText.Contains("language=ru"))
  $feed = @'
<feed><entry><link href="/releases/tag/v1.2.3"/><updated>2026-12-30T12:00:00Z</updated>
<content type="html">&lt;code&gt;tmntnet-release 1
title=original
note=first
title_en=translation
note_en=second
&lt;/code&gt;</content></entry></feed>
'@
  Set-Content -LiteralPath "$work\feed.atom" -Value $feed -Encoding ASCII
  $original = Invoke-Hidden launcher original '/feed feed.atom v1.2.3'
  $english = Invoke-Hidden launcher translation '/lang en /feed feed.atom v1.2.3'
  Confirm-Result 'Russian release notes' ($original -match 'title "original"' -and $original -match 'note "first"' -and $original -notmatch 'December')
  Confirm-Result 'English notes and date' ($english -match 'title "translation"' -and $english -match 'note "second"' -and $english -match '30 December 2026')
  Set-Content -LiteralPath "$work\feed.atom" -Value ($feed -replace '(?m)^.+_en=.*$', '') -Encoding ASCII
  $legacy = Invoke-Hidden launcher legacy '/lang en /feed feed.atom v1.2.3'
  Confirm-Result 'older releases without a translation' ($legacy -match 'title "original"' -and $legacy -match 'note "first"')
  'ALL OK'
} finally {
  $env:TMNTNET_LAUNCHER_CACHE = $beforeCache
  $env:TMNTNET_SETUP_LOG = $beforeLog
}
