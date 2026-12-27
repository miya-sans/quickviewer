# Packages a local Windows build like the CI (.github/workflows/windows-build.yml):
# <build>\package\QuickViewer is the program folder, and install-quickviewer.bat next to it copies it into Program Files.
# Run it after the build, from a shell with the Visual Studio environment (vcvars64.bat) and Qt's bin folder in PATH.
param(
    [string]$Build = (Join-Path $PSScriptRoot "..\build")
)
$ErrorActionPreference = "Stop"
$root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$Build = (Resolve-Path $Build).Path
$package = Join-Path $Build "package"
$dist = Join-Path $package "QuickViewer"

if (Test-Path $dist) { Remove-Item -Recurse -Force $dist }
New-Item -ItemType Directory -Force $dist, "$dist\translations", "$dist\database" | Out-Null
Copy-Item "$Build\bin\QuickViewer.exe", "$Build\bin\AssociateFilesWithQuickViewer.exe", "$Build\lib\QSVGNative0.dll" $dist
Copy-Item "$root\Qt7z\Qt7z\windll\x64\7z.dll" $dist
Copy-Item "$root\README.md", "$root\LICENSE" $dist
Copy-Item "$root\QuickViewer\translations\*.qm", "$root\QuickViewer\translations\languages.ini" "$dist\translations"
Copy-Item "$root\QuickViewer\database\schema.sql", "$root\QuickViewer\database\thumbnail.sqlite3.db" "$dist\database"

# Only what the app uses, with the same options as the CI
# (its warnings on stderr would stop Windows PowerShell with "Stop")
$ErrorActionPreference = "Continue"
windeployqt --release --no-compiler-runtime --no-translations --no-opengl-sw `
    --no-system-d3d-compiler --no-system-dxc-compiler `
    --skip-plugin-types generic,networkinformation,tls `
    --exclude-plugins qsqlmimer,qsqlodbc,qsqlpsql `
    "$dist\QuickViewer.exe" | Out-Null
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed" }
$ErrorActionPreference = "Stop"

& "$PSScriptRoot\build-avif.ps1" -Build $Build -Dist $dist

# The Visual C++ runtime DLLs next to the exe
$crt = Get-ChildItem "$env:VCToolsRedistDir\x64" -Directory -Filter "Microsoft.VC*.CRT" | Select-Object -First 1
if (-not $crt) { throw "No Visual C++ runtime in '$env:VCToolsRedistDir' (run vcvars64.bat first)" }
"msvcp140.dll", "msvcp140_1.dll", "msvcp140_2.dll", "vcruntime140.dll", "vcruntime140_1.dll" |
    ForEach-Object { Copy-Item (Join-Path $crt.FullName $_) $dist }

Copy-Item "$PSScriptRoot\install-quickviewer.bat" $package
"{0} ({1:N1} MB)" -f $dist, ((Get-ChildItem $dist -Recurse -File | Measure-Object Length -Sum).Sum / 1MB)
