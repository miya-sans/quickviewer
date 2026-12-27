# Builds QuickViewer on this PC like the CI, when its source changed since the last package, and packages it
# (tools\package-windows.ps1) into build\package\QuickViewer. install-quickviewer.bat runs it before installing.
#   -Force  builds and packages even when nothing changed
# It finds what it needs, and installs what is missing:
#   - Visual Studio 2022 or its Build Tools with C++, CMake and Ninja (found with vswhere)
#   - Python 3 for Meson (tools\build-avif.ps1 downloads Meson, NASM and the AVIF plugin sources)
#   - Qt 6.8.3 for MSVC 2022 in C:\Qt (or $env:QV_QT_DIR), installed with aqtinstall (Python) when missing
#   - jom in C:\Qt\jom, downloaded when missing (nmake works too, but builds on one core)
param([switch]$Force)
# (with "Stop", the warnings that git and the build tools write to stderr would stop Windows PowerShell)
$ErrorActionPreference = "Continue"
$root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$build = Join-Path $root "build"
$package = Join-Path $build "package\QuickViewer"
$stateFile = Join-Path $build "package\BUILD_STATE.txt"
$qtVersion = "6.8.3"
$qtBase = if ($env:QV_QT_DIR) { $env:QV_QT_DIR } else { "C:\Qt" }
$qtDir = Join-Path $qtBase "$qtVersion\msvc2022_64"
$jomDir = Join-Path $qtBase "jom"

function Invoke-Checked([string]$what, [scriptblock]$command) {
    & $command
    if ($LASTEXITCODE -ne 0) { throw "$what failed (exit code $LASTEXITCODE)" }
}

# The state of the source: the commit, the changes not committed and the new files (build is ignored by git).
# A package of the same state is up to date
function Get-SourceState {
    $sha = [System.Security.Cryptography.SHA256]::Create()
    $text = [System.Text.StringBuilder]::new()
    [void]$text.AppendLine((git -C $root rev-parse HEAD 2>$null))
    [void]$text.AppendLine((git -C $root diff HEAD --binary 2>$null | Out-String))
    foreach ($file in (git -C $root ls-files --others --exclude-standard 2>$null)) {
        [void]$text.AppendLine("$file " + (git -C $root hash-object -- $file 2>$null))
    }
    [void]$text.AppendLine("Qt $qtDir")
    $hash = $sha.ComputeHash([System.Text.Encoding]::UTF8.GetBytes($text.ToString()))
    return ([System.BitConverter]::ToString($hash) -replace "-", "").ToLower()
}

Push-Location $root
try {
    $state = Get-SourceState
    $commit = git -C $root log -1 --format="%h %s" 2>$null
    if (-not $Force -and (Test-Path "$package\QuickViewer.exe") `
            -and (Test-Path "$package\imageformats\qavif6.dll") -and (Test-Path $stateFile) `
            -and ((Get-Content $stateFile -Raw).Trim() -eq $state)) {
        Write-Host "The package is up to date: $commit"
        exit 0
    }
    Write-Host "Building QuickViewer: $commit"

    # Visual Studio's C++ compiler, in this PowerShell's environment
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $vs = if (Test-Path $vswhere) { & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath }
    if (-not $vs) { throw "Visual Studio 2022 (or its Build Tools) with the C++ workload is not installed" }
    $vcvars = Join-Path $vs "VC\Auxiliary\Build\vcvars64.bat"
    foreach ($line in (cmd /c "`"$vcvars`" >nul 2>&1 && set")) {
        if ($line -match '^([^=]+)=(.*)$') { [Environment]::SetEnvironmentVariable($Matches[1], $Matches[2], "Process") }
    }
    if (-not $env:VCToolsRedistDir) { throw "Could not set up Visual Studio's environment ($vcvars)" }

    # Qt and jom
    if (-not (Test-Path "$qtDir\bin\qmake.exe")) {
        Write-Host "Installing Qt $qtVersion into $qtBase"
        python -m pip install --quiet --upgrade aqtinstall
        Invoke-Checked "Installing Qt" { python -m aqt install-qt windows desktop $qtVersion win64_msvc2022_64 -m qtimageformats -O $qtBase }
    }
    if (-not (Test-Path "$jomDir\jom.exe")) {
        Write-Host "Downloading jom into $jomDir"
        $zip = Join-Path $env:TEMP "jom.zip"
        Invoke-WebRequest https://download.qt.io/official_releases/jom/jom.zip -OutFile $zip -ErrorAction Stop
        Expand-Archive $zip -DestinationPath $jomDir -Force -ErrorAction Stop
        Remove-Item $zip
    }
    $env:PATH = "$qtDir\bin;$jomDir;$env:PATH"

    # the submodules (a fresh clone has none)
    if (git -C $root submodule status --recursive 2>$null | Where-Object { $_ -match '^-' }) {
        Invoke-Checked "Updating the submodules" { git -C $root submodule update --init --recursive }
    }

    # qmake once per build folder and Qt (the Makefiles run it again when a .pro file changes)
    New-Item -ItemType Directory -Force $build -ErrorAction Stop | Out-Null
    $qtFile = Join-Path $build "qtdir.txt"
    if (-not (Test-Path "$build\Makefile") -or -not (Test-Path $qtFile) -or ((Get-Content $qtFile -Raw).Trim() -ne $qtDir)) {
        Push-Location $build
        try {
            Invoke-Checked "qmake" { qmake -recursive ..\QVproject.pro CONFIG+=release }
        } finally { Pop-Location }
        Set-Content $qtFile $qtDir
    }
    Push-Location $build
    try {
        Invoke-Checked "The build" { jom }
    } finally { Pop-Location }

    Invoke-Checked "Packaging" { powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "package-windows.ps1") -Build $build }
    Set-Content $stateFile $state -ErrorAction Stop
    Write-Host "Built and packaged: $commit"
} catch {
    Write-Host $_.Exception.Message -ForegroundColor Red
    exit 1
} finally {
    Pop-Location
}
