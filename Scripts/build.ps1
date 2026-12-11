$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent $PSScriptRoot
$buildDir = Join-Path $repoRoot "Build"

function Resolve-ToolPath {
    param(
        [string]$CommandName,
        [string[]]$CandidatePaths
    )

    $found = Get-Command $CommandName -ErrorAction SilentlyContinue
    if ($null -ne $found) {
        return $found.Source
    }

    foreach ($candidate in $CandidatePaths) {
        $resolved = Resolve-Path $candidate -ErrorAction SilentlyContinue
        if ($null -ne $resolved) {
            return $resolved[0].Path
        }
    }

    throw "Required tool not found: $CommandName"
}

$vsBase64 = "C:\Program Files\Microsoft Visual Studio\*\*\Common7\IDE\CommonExtensions\Microsoft\CMake"
$vsBase86 = "C:\Program Files (x86)\Microsoft Visual Studio\*\*\Common7\IDE\CommonExtensions\Microsoft\CMake"

$cmakeExe = Resolve-ToolPath "cmake" @(
    "C:\Program Files\CMake\bin\cmake.exe",
    "$vsBase64\CMake\bin\cmake.exe",
    "$vsBase86\CMake\bin\cmake.exe"
)

$ninjaExe = Resolve-ToolPath "ninja" @(
    "C:\Program Files\Ninja\ninja.exe",
    "$vsBase64\Ninja\ninja.exe",
    "$vsBase86\Ninja\ninja.exe"
)

$clangCxx = Resolve-ToolPath "clang++" @(
    "C:\Program Files\LLVM\bin\clang++.exe"
)

& $cmakeExe -S $repoRoot -B $buildDir -G Ninja `
    "-DCMAKE_MAKE_PROGRAM=$ninjaExe" `
    "-DCMAKE_CXX_COMPILER=$clangCxx" `
    "-DCMAKE_BUILD_TYPE=Release"
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}

& $cmakeExe --build $buildDir
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}
