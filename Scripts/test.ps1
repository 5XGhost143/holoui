$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent $PSScriptRoot
$buildDir = Join-Path $repoRoot "Build"
$buildScript = Join-Path $PSScriptRoot "build.ps1"

if (-not (Test-Path (Join-Path $buildDir "HoloTests.exe"))) {
    & $buildScript
    if ($LASTEXITCODE -ne 0) {
        exit $LASTEXITCODE
    }
}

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

$ctestExe = Resolve-ToolPath "ctest" @(
    "C:\Program Files\CMake\bin\ctest.exe",
    "$vsBase64\CMake\bin\ctest.exe",
    "$vsBase86\CMake\bin\ctest.exe"
)

& $ctestExe --test-dir $buildDir --output-on-failure
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}
