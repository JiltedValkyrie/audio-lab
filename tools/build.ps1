# Build the title-screen image: assets from the user's own disc (tools/build_assets.py), ELF with KOS, disc image with mkdcdisc.
# Reads config\config.local. Every child hidden, output to build\build.log. Image: $DC_OUT\dc-<PORT_NAME>-test.cdi.
# Numbered images come from the release process, not tools/build.ps1.
param([switch]$SkipAssets, [switch]$SkipChecks, [string]$Out = "", [string]$App = "main")   # -App t0_lock builds the T0 lock test (no title assets needed: use -SkipAssets)
$ErrorActionPreference = "Continue"   # native tools write progress to stderr; failures are caught by exit code
$root = Split-Path -Parent $PSScriptRoot
$cfg = @{}
foreach ($l in Get-Content (Join-Path $root "config\config.local")) { if ($l -match '^([A-Z0-9_]+)=(.+)$') { $cfg[$Matches[1]] = $Matches[2] } }
foreach ($k in @("PORT_NAME", "DC_TITLE", "DC_VOLUME_ID", "MSYS2_ROOT", "KOS_BASE", "KOS_CC_BASE", "MKDCDISC", "DC_OUT")) {
    if (-not $cfg[$k]) { throw "config key $k missing: see config/config.example.cfg" }
}
$name = $cfg["PORT_NAME"]
$log = Join-Path $root "build\build.log"
New-Item -ItemType Directory -Force (Join-Path $root "build") | Out-Null
# Check step: maths gate, style gate, host checks (tools/checks.py). Red = no image. -SkipChecks is for
# dev builds only and refuses a numbered image name (audio-v0.PP-bN.cdi).
if ($SkipChecks) {
    if ($Out -match '-v\d+\.\d+-b\d+') { throw "-SkipChecks never builds a numbered image: $Out" }
    Write-Host "checks skipped (dev build)"
} else {
    & python -I (Join-Path $root "tools\checks.py") 2>&1 | Tee-Object -FilePath $log
    if ($LASTEXITCODE) { throw "checks red: no image built, see build\build.log" }
}
if (-not $SkipAssets) { & python -I (Join-Path $root "tools\build_assets.py") 2>&1 | Tee-Object -FilePath $log; if ($LASTEXITCODE) { throw "assets failed" } }
$msys = $cfg["MSYS2_ROOT"]
function U($p) { $p = $p.Replace([string][char]92, '/'); if ($p -match '^([A-Za-z]):(.*)') { return '/' + $Matches[1].ToLower() + $Matches[2] } return $p }
$kos = U $cfg["KOS_BASE"]; $cc = U $cfg["KOS_CC_BASE"]; $proj = U $root
$sh = Join-Path $msys "usr\bin\bash.exe"
$cmd = "export PATH=/mingw64/bin:$cc/bin:`$PATH; export KOS_CC_BASE=$cc; source $kos/environ.sh; cd $proj && make -j2 PROJECT=$name APP=$App"
& $sh -lc $cmd *>> $log
if ($LASTEXITCODE) { throw "make failed, see build\build.log" }
$stage = Join-Path $root "build\disc"
New-Item -ItemType Directory -Force $stage | Out-Null   # -SkipAssets leaves no staging folder; T0 needs no files on the disc
if ($App -eq "knock" -or $App -eq "game_app") {   # the Knock demo reads KNOCK.PCM and DOOR.PCM from the disc root: our own synthesis, written to the staging folder, never in git
    & python (Join-Path $root "tools\stage_knock.py") $stage 2>&1 | Tee-Object -FilePath $log -Append
    if ($LASTEXITCODE) { throw "stage_knock failed, see build\build.log" }
}
if ($App -eq "game_app") {   # the level's detail tiles: made by level_tiles.py, packed by level_tex.py into TILES.BIN (twiddled RGB565, no mips) and HEIGHT.BIN (the normal map's height tiles) on the staging folder, never in git
    $tiles = Join-Path $root "build\tiles"
    New-Item -ItemType Directory -Force $tiles | Out-Null
    & python (Join-Path $root "tools\level_tiles.py") $tiles 2>&1 | Tee-Object -FilePath $log -Append
    if ($LASTEXITCODE) { throw "level_tiles failed, see build\build.log" }
    & python (Join-Path $root "tools\level_tex.py") $tiles (Join-Path $stage "TILES.BIN") (Join-Path $stage "HEIGHT.BIN") 2>&1 | Tee-Object -FilePath $log -Append
    if ($LASTEXITCODE) { throw "level_tex failed, see build\build.log" }
    & python (Join-Path $root "tools\sky_pack.py") (Join-Path $stage "SKY.BIN") 2>&1 | Tee-Object -FilePath $log -Append   # the yard's night sky from level_sky.py: geometry and window tile
    if ($LASTEXITCODE) { throw "sky_pack failed, see build\build.log" }
}
$dcout = $cfg["DC_OUT"]; New-Item -ItemType Directory -Force $dcout | Out-Null
if (-not $Out) { $Out = Join-Path $dcout "dc-$name-test.cdi" }
& $cfg["MKDCDISC"] -e (Join-Path $root "build\$name.elf") -D $stage -o $Out -n $cfg["DC_TITLE"] -s $cfg["DC_VOLUME_ID"] -N --allow-overwrite *>> $log   # -N: no padding to a full CD (images run from a GDemu SD card, small file)
if ($LASTEXITCODE) { throw "mkdcdisc failed, see build\build.log" }
Write-Host "image: $Out"
