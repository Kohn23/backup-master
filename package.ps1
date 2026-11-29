param(
    [string]$OutputDirectory = "dist"
)

$ErrorActionPreference = "Stop"
& "$PSScriptRoot/build.ps1" -Configuration Release
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$version = "0.6.0"
$target = Join-Path $PSScriptRoot (Join-Path $OutputDirectory "BackupMaster-$version-win64")
$zip = "$target.zip"
if ((Test-Path -LiteralPath $target) -or (Test-Path -LiteralPath $zip)) {
    throw "Package destination already exists: $target"
}
New-Item -ItemType Directory -Path $target | Out-Null
Copy-Item -LiteralPath (Join-Path $PSScriptRoot "build-mingw/backup-master.exe") -Destination $target
Copy-Item -LiteralPath (Join-Path $PSScriptRoot "build-mingw/backup-master-gui.exe") -Destination $target
$compilerDirectory = Split-Path (Get-Command g++ -ErrorAction Stop).Source
foreach ($runtime in @("libgcc_s_seh-1.dll", "libstdc++-6.dll", "libwinpthread-1.dll")) {
    Copy-Item -LiteralPath (Join-Path $compilerDirectory $runtime) -Destination $target
}
foreach ($name in @("README.md", "course.md", "CMakeLists.txt", "build.ps1", "package.ps1")) {
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot $name) -Destination $target
}
foreach ($name in @("include", "src", "tests", "docs")) {
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot $name) -Destination $target -Recurse
}
Copy-Item -LiteralPath (Join-Path $PSScriptRoot "scripts") -Destination $target -Recurse
Compress-Archive -LiteralPath $target -DestinationPath $zip
Write-Host "Package: $zip"
