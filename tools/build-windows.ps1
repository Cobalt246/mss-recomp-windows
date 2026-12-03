# Builds Mario Super Sluggers for Windows from your own disc image.
# Normally started from build-windows.bat (double-click it, or drop the disc image onto it).
#
#   1. installs MSYS2 (the compiler toolchain) with winget if it isn't there yet
#   2. adds the packages the build needs (gcc, make, SDL2, Python) inside MSYS2
#   3. asks for your disc image (.wbfs / .iso / .rvz) unless one was given
#   4. runs the one-step build: extract the disc, make symbols, recompile, compile
#
# Everything ends up in the build folder: build\mss.exe is the game.
param([string]$Game)

$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot

function Step($msg) { Write-Host "`n==> $msg" -ForegroundColor Cyan }
function Pause-End { if (-not $env:MSS_NO_PAUSE) { Read-Host 'Press Enter to close' | Out-Null } }
function Fail($msg) {
    Write-Host "`nError: $msg" -ForegroundColor Red
    Pause-End
    exit 1
}

# ---- winget (Windows' package manager, part of "App Installer"), used to install MSYS2
function Find-Winget {
    $c = Get-Command winget -ErrorAction SilentlyContinue
    if ($c) { return $c.Source }
    $p = Join-Path $env:LOCALAPPDATA 'Microsoft\WindowsApps\winget.exe'   # not on PATH yet in this window
    if (Test-Path $p) { return $p }
    return $null
}
function Install-Winget {
    # Windows 10 / 11 usually have App Installer but it isn't always registered for this user yet
    try { Add-AppxPackage -RegisterByFamilyName -MainPackage Microsoft.DesktopAppInstaller_8wekyb3d8bbwe -ErrorAction Stop } catch { }
    $w = Find-Winget
    if ($w) { return $w }
    Write-Host "`nwinget (Windows' package manager) isn't installed. It's needed to install MSYS2, the compiler." -ForegroundColor Yellow
    if ($env:MSS_NO_PAUSE) { Fail 'Install "App Installer" from the Microsoft Store (or MSYS2 from https://www.msys2.org) and run this again.' }
    Write-Host '  Y  install it now (App Installer, downloaded from Microsoft: https://aka.ms/getwinget)'
    Write-Host '  S  open its page in the Microsoft Store instead'
    Write-Host '  N  stop (you can install MSYS2 yourself from https://www.msys2.org and run this again)'
    $a = (Read-Host 'Install winget? [Y/S/N]').Trim().ToUpper()
    if ($a -eq 'Y') {
        Step 'Installing winget (App Installer)'
        $tmp = Join-Path $env:TEMP 'AppInstaller.msixbundle'
        try {
            $ProgressPreference = 'SilentlyContinue'
            Invoke-WebRequest -Uri 'https://aka.ms/getwinget' -OutFile $tmp -UseBasicParsing
            Add-AppxPackage -Path $tmp -ErrorAction Stop
        } catch {
            Write-Host "That didn't work ($($_.Exception.Message)). Opening the Microsoft Store page instead." -ForegroundColor Yellow
            $a = 'S'
        } finally { Remove-Item $tmp -ErrorAction SilentlyContinue }
    }
    if ($a -eq 'S') {
        Start-Process 'ms-windows-store://pdp/?productid=9NBLGGH4NNS1'
        Read-Host 'Install (or update) "App Installer" in the Store, then press Enter here' | Out-Null
    }
    if ($a -ne 'Y' -and $a -ne 'S') { Fail 'winget is needed to install MSYS2. Install MSYS2 from https://www.msys2.org and run this again.' }
    $w = Find-Winget
    if (-not $w) { Fail 'winget still isn''t available. Close this window and run the builder again (or install MSYS2 from https://www.msys2.org).' }
    return $w
}

# ---- 1. MSYS2
$msys = $null
foreach ($p in @($env:MSYS2_ROOT, 'C:\msys64', "$env:LOCALAPPDATA\msys64")) {
    if ($p -and (Test-Path (Join-Path $p 'usr\bin\bash.exe'))) { $msys = $p; break }
}
if (-not $msys) {
    Step 'Installing MSYS2 (the compiler toolchain; about 500 MB, one time only)'
    $winget = Find-Winget
    if (-not $winget) { $winget = Install-Winget }
    & $winget install --id MSYS2.MSYS2 -e --accept-package-agreements --accept-source-agreements
    if (Test-Path 'C:\msys64\usr\bin\bash.exe') { $msys = 'C:\msys64' }
    else { Fail 'MSYS2 did not install to C:\msys64. Install it from https://www.msys2.org and run this again.' }
}
$bash = Join-Path $msys 'usr\bin\bash.exe'
$env:MSYSTEM = 'UCRT64'
$env:CHERE_INVOKING = '1'

# ---- 2. build packages
$pkgs = 'make mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-python mingw-w64-ucrt-x86_64-python-numpy mingw-w64-ucrt-x86_64-python-pillow'
& $bash -lc "pacman -T $pkgs > /dev/null"
if ($LASTEXITCODE -ne 0) {
    Step 'Installing the build tools inside MSYS2 (one time only)'
    & $bash -lc "pacman -Sy --needed --noconfirm $pkgs"
    if ($LASTEXITCODE -ne 0) { Fail 'Installing the MSYS2 packages failed (see above).' }
}

# ---- 3. disc image (not needed again once build\disc exists)
$haveDisc = Test-Path (Join-Path $repo 'build\disc\sys\main.dol')
if (-not $Game -and -not $haveDisc) {
    Step 'Choose your Mario Super Sluggers disc image (USA, RMBE01)'
    Add-Type -AssemblyName System.Windows.Forms
    $dlg = New-Object System.Windows.Forms.OpenFileDialog
    $dlg.Title = 'Your Mario Super Sluggers disc image (USA)'
    $dlg.Filter = 'Wii disc images (*.wbfs;*.iso;*.rvz;*.wia;*.ciso;*.gcz)|*.wbfs;*.iso;*.rvz;*.wia;*.ciso;*.gcz|All files (*.*)|*.*'
    if ($dlg.ShowDialog() -ne 'OK') { Fail 'No disc image chosen.' }
    $Game = $dlg.FileName
}
if ($Game) {
    if (-not (Test-Path -LiteralPath $Game)) { Fail "Disc image not found: $Game" }
    $env:MSS_GAME = (Resolve-Path -LiteralPath $Game).Path -replace '\\', '/'
} else {
    $env:MSS_GAME = 'build/disc'   # already extracted: just rebuild
}

# ---- 4. build (paths go through environment variables, so spaces in them are fine)
Step 'Building (the first time takes a few minutes)'
$env:MSS_REPO = $repo
& $bash -l ((Join-Path $PSScriptRoot 'build-windows.sh') -replace '\\', '/')
if ($LASTEXITCODE -ne 0) { Fail 'The build failed (see above).' }

$exe = Join-Path $repo 'build\Launcher.exe'
Write-Host "`nDone! Start the game with $exe" -ForegroundColor Green
Write-Host 'Double-click it to set up your controls and options, then press Play.'
Write-Host 'The build folder is self-contained, so you can move it anywhere.'
Pause-End
