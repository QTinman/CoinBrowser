# Builds CoinBrowser and wraps it in a Windows installer.
#
#     powershell -ExecutionPolicy Bypass -File packaging\Build-Installer.ps1
#     powershell -ExecutionPolicy Bypass -File packaging\Build-Installer.ps1 -Version 0.1.1
#
# Needs the Qt 6.5.2 MinGW kit, Qt's own OpenSSL and Inno Setup 6
# (winget install -e --id JRSoftware.InnoSetup). Output: packaging\dist.
param(
    [string]$Version = "0.1.0",
    [string]$Qt = "C:\Qt\6.5.2\mingw_64",
    [string]$Tools = "C:\Qt\Tools"
)

$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
$build = Join-Path $root "build-release"
$stage = Join-Path $PSScriptRoot "stage"
$openssl = Join-Path $Tools "OpenSSLv3\Win_x64"

if ($Version -notmatch '^\d+(\.\d+){1,3}$') { throw "Version '$Version' must be numeric, like 0.1.1." }
$env:PATH = "$Qt\bin;$Tools\mingw1120_64\bin;$Tools\CMake_64\bin;$Tools\Ninja;" + $env:PATH

Write-Host "CoinBrowser $Version" -ForegroundColor Cyan

# ------------------------------------------------------------------ compile
& cmake -S $root -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release `
    "-DCMAKE_PREFIX_PATH=$Qt" "-DOPENSSL_ROOT_DIR=$openssl" | Out-Null
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed." }
& cmake --build $build
if ($LASTEXITCODE -ne 0) { throw "Build failed." }

# -------------------------------------------------------------------- stage
if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
New-Item -ItemType Directory $stage | Out-Null
Copy-Item (Join-Path $build "coinbrowser.exe") $stage

# No --release: windeployqt misreads MinGW plugins as debug builds and then
# deploys none of them, leaving a program that cannot find its platform plugin.
& "$Qt\bin\windeployqt.exe" --qtpaths "$Qt\bin\qtpaths.exe" --no-translations `
    --no-system-d3d-compiler --no-opengl-sw --compiler-runtime (Join-Path $stage "coinbrowser.exe") | Out-Null
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed." }

# The exchanges are reached over TLS with Qt's own OpenSSL.
Copy-Item "$openssl\bin\libssl-3-x64.dll", "$openssl\bin\libcrypto-3-x64.dll" $stage

# A package without these starts and then cannot open its database or a window.
foreach ($f in "coinbrowser.exe", "Qt6Core.dll", "platforms\qwindows.dll", "sqldrivers\qsqlite.dll",
               "libssl-3-x64.dll", "libcrypto-3-x64.dll", "libstdc++-6.dll") {
    if (-not (Test-Path (Join-Path $stage $f))) { throw "Staging is missing $f - not packaging it." }
}

# ---------------------------------------------------------------- installer
$iscc = @("${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe", "$env:ProgramFiles\Inno Setup 6\ISCC.exe",
          "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe") | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $iscc) { throw "Inno Setup 6 was not found. Install it with: winget install -e --id JRSoftware.InnoSetup" }

& $iscc /Q "/DAppVersion=$Version" (Join-Path $PSScriptRoot "CoinBrowser.iss")
if ($LASTEXITCODE -ne 0) { throw "Inno Setup failed with exit code $LASTEXITCODE." }

$out = Join-Path $PSScriptRoot "dist\CoinBrowser-Setup-$Version.exe"
Write-Host ""
Write-Host ("{0}  ({1:N1} MB)" -f $out, ((Get-Item $out).Length / 1MB)) -ForegroundColor Green
Write-Host "SHA-256: $((Get-FileHash $out -Algorithm SHA256).Hash)"
Write-Host "Unsigned, so Windows SmartScreen will warn about it."
