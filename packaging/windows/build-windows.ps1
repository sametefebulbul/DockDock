param(
    [string]$BuildDir = (Join-Path $PSScriptRoot "..\..\build-windows"),
    [string]$QtBinDir = "",
    [switch]$SkipTests
)

$ErrorActionPreference = "Stop"
$Root = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
$BuildDir = [System.IO.Path]::GetFullPath($BuildDir)
$DistDir = Join-Path $Root "dist"
$StageDir = Join-Path $DistDir "DockDock"

Write-Host "== Configuring DockDock (Release) =="
& cmake -S $Root -B $BuildDir -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed" }

Write-Host "== Building DockDock =="
& cmake --build $BuildDir
if ($LASTEXITCODE -ne 0) { throw "Build failed" }

if (-not $SkipTests) {
    Write-Host "== Running tests =="
    $env:QT_QPA_PLATFORM = "offscreen"
    $env:QT_ASSUME_STDERR_HAS_CONSOLE = "1"
    & ctest --test-dir $BuildDir --output-on-failure
    if ($LASTEXITCODE -ne 0) { throw "Tests failed" }
}

$exe = Join-Path $BuildDir "app\dockdock.exe"
if (-not (Test-Path $exe)) {
    $found = Get-ChildItem -Path $BuildDir -Recurse -Filter "dockdock.exe" |
        Where-Object { $_.FullName -notmatch "CMakeFiles" } |
        Select-Object -First 1
    if ($null -eq $found) { throw "dockdock.exe was not produced by the build" }
    $exe = $found.FullName
}

if (-not $SkipTests) {
    $env:QT_QPA_PLATFORM = "offscreen"
    & $exe --check-qml
    if ($LASTEXITCODE -ne 0) { throw "QML smoke check failed" }
}

if (Test-Path $StageDir) { Remove-Item -Recurse -Force $StageDir }
New-Item -ItemType Directory -Force -Path $StageDir | Out-Null
New-Item -ItemType Directory -Force -Path $DistDir | Out-Null
Copy-Item -Force $exe (Join-Path $StageDir "dockdock.exe")

$windeployqt = $null
if ($QtBinDir -ne "" -and (Test-Path (Join-Path $QtBinDir "windeployqt.exe"))) {
    $windeployqt = Join-Path $QtBinDir "windeployqt.exe"
}
if ($null -eq $windeployqt -and $env:QT_ROOT_DIR) {
    $candidate = Join-Path $env:QT_ROOT_DIR "bin\windeployqt.exe"
    if (Test-Path $candidate) { $windeployqt = $candidate }
}
if ($null -eq $windeployqt) {
    $command = Get-Command windeployqt.exe -ErrorAction SilentlyContinue
    if ($null -ne $command) { $windeployqt = $command.Source }
}
if ($null -eq $windeployqt) { throw "windeployqt.exe not found; pass -QtBinDir or add Qt to PATH" }

Write-Host "== Deploying Qt runtime =="
& $windeployqt --qmldir (Join-Path $Root "app") --release --no-translations (Join-Path $StageDir "dockdock.exe")
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed" }

Write-Host "== Creating portable zip =="
$portableZip = Join-Path $DistDir "DockDock-Windows-Portable.zip"
Compress-Archive -Path (Join-Path $StageDir "*") -DestinationPath $portableZip -Force

$iscc = $null
$isccCommand = Get-Command iscc.exe -ErrorAction SilentlyContinue
if ($null -ne $isccCommand) { $iscc = $isccCommand.Source }
if ($null -eq $iscc) {
    $candidates = @(
        (Join-Path ${env:ProgramFiles(x86)} "Inno Setup 6\ISCC.exe"),
        (Join-Path $env:ProgramFiles "Inno Setup 6\ISCC.exe")
    )
    foreach ($candidate in $candidates) {
        if ($candidate -and (Test-Path $candidate)) { $iscc = $candidate; break }
    }
}
if ($null -eq $iscc) { throw "ISCC.exe (Inno Setup 6) not found" }

Write-Host "== Building installer =="
& $iscc "/DSourceDir=$StageDir" (Join-Path $Root "packaging\windows\DockDock.iss")
if ($LASTEXITCODE -ne 0) { throw "Inno Setup compilation failed" }

$setup = Join-Path $DistDir "DockDock-Setup.exe"
if (-not (Test-Path $setup)) { throw "DockDock-Setup.exe was not produced" }

Write-Host "Done:"
Write-Host "  Installer: $setup"
Write-Host "  Portable:  $portableZip"
