# Build the read-only Qt plugin with the bundled dav1d decoder and libyuv.
# Run from the same MSVC + Qt x64 environment as QuickViewer.
param(
    [Parameter(Mandatory)] [string]$Build,
    [Parameter(Mandatory)] [string]$Dist
)
$ErrorActionPreference = "Stop"
$work = Join-Path (Resolve-Path $Build).Path "avif"
$distPath = (Resolve-Path $Dist).Path
New-Item -ItemType Directory -Force $work | Out-Null

function Invoke-Tool($program) {
    $ErrorActionPreference = "Continue" # Windows PowerShell treats native warnings as errors
    & $program @args
    if (!$?) { throw "$program failed (exit code $LASTEXITCODE)" }
}

function Get-SourceArchive($url, $archive, $sha256, $directory) {
    if (!(Test-Path $archive) -or (Get-FileHash $archive).Hash -ne $sha256) {
        Invoke-Tool curl.exe -fsSL --retry 3 -o $archive $url
        if ((Get-FileHash $archive).Hash -ne $sha256) { throw "Checksum mismatch for $archive" }
    }
    if (!(Test-Path "$directory\.extracted") -or (Get-Content "$directory\.extracted") -ne $sha256) {
        Invoke-Tool tar.exe -xf $archive
        Set-Content "$directory\.extracted" $sha256
    }
}

$oldPath = $env:PATH
Push-Location $work
try {
    $version = "0.10.9"
    $src = "$work\qt-avif-image-plugin-$version"
    Get-SourceArchive "https://codeload.github.com/novomesk/qt-avif-image-plugin/tar.gz/refs/tags/v$version" `
        "qt-avif-$version.tar.gz" "a92b13476ac91a2fea4b5b07627f53c900f583282da9e17bad5fe3c2ed635aad" $src
    Get-SourceArchive "https://www.nasm.us/pub/nasm/releasebuilds/3.02/win64/nasm-3.02-win64.zip" `
        "nasm-3.02-win64.zip" "161d0bfaff53c2f9e9f3e69fd0672323ebabafd1268976a5cec11be92a19aee7" "nasm-3.02"
    Get-SourceArchive "https://files.pythonhosted.org/packages/source/m/meson/meson-1.9.1.tar.gz" `
        "meson-1.9.1.tar.gz" "4e076606f2afff7881d195574bddcd8d89286f35a17b4977a216f535dc0c74ac" "meson-1.9.1"
    $env:PATH = "$work\nasm-3.02;$oldPath"

    $avif = "$src\ext\libavif"
    $dav1d = "$avif\ext\dav1d"
    Invoke-Tool python "$work\meson-1.9.1\meson.py" setup "$dav1d\build" $dav1d `
        --default-library=static --buildtype=release -Denable_tools=false -Denable_tests=false
    Invoke-Tool ninja -C "$dav1d\build"
    Invoke-Tool cmake -G Ninja -S $avif -B "$avif\build-ro" -DCMAKE_BUILD_TYPE=Release `
        -DBUILD_SHARED_LIBS=OFF -DAVIF_CODEC_DAV1D=LOCAL -DAVIF_LIBYUV=LOCAL -DFETCHCONTENT_FULLY_DISCONNECTED=ON
    Invoke-Tool cmake --build "$avif\build-ro" --target avif_static

    # avif_static combines libavif, dav1d and libyuv in a single MSVC library.
    Set-Location "$src\qtbuild_6.8.3-ro"
    Invoke-Tool qmake qt-avif-image-plugin_local_alternative-libavif-ro.pro -after "LIBS=../ext/libavif/build-ro/avif.lib"
    Invoke-Tool jom -f Makefile
    Copy-Item qavif6.dll "$distPath\imageformats"

    Set-Location $work
    $qt = qmake -query QT_INSTALL_PREFIX
    Invoke-Tool cl.exe /nologo /MD /EHsc /std:c++17 /Zc:__cplusplus /permissive- "/I$qt/include" `
        "$PSScriptRoot\..\qvtest\avif.cpp" /Fe:check-avif.exe /link "/LIBPATH:$qt/lib" Qt6Core.lib Qt6Gui.lib
    Invoke-Tool .\check-avif.exe $distPath "$avif\tests\data"

    Get-Content "$src\LICENSE", "$src\PATENTS.txt", "$avif\LICENSE", "$dav1d\COPYING", `
        "$avif\ext\libyuv\LICENSE", "$avif\ext\libyuv\PATENTS" -Raw -Encoding UTF8 |
        Set-Content "$distPath\LICENSE-AVIF.txt" -Encoding UTF8
} finally {
    $env:PATH = $oldPath
    Pop-Location
}
