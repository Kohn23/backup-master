param(
    [ValidateSet("Debug", "Release")]
    [string]$Configuration = "Debug"
)

$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent $PSScriptRoot
$compiler = (Get-Command g++ -ErrorAction Stop).Source -replace '\\', '/'
$buildDirectory = Join-Path $repoRoot "build-mingw"

cmake -S $repoRoot -B $buildDirectory -G "MinGW Makefiles" `
    "-DCMAKE_CXX_COMPILER=$compiler" `
    "-DCMAKE_BUILD_TYPE=$Configuration"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

cmake --build $buildDirectory --parallel
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

ctest --test-dir $buildDirectory --output-on-failure
exit $LASTEXITCODE

