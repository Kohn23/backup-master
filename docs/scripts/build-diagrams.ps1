# 将 docs/diagrams 下的 Mermaid 源文件导出为 docs/diagrams/export 中的 PNG。
[CmdletBinding()]
param(
    [Parameter(Position = 0)]
    [string[]]$Name,
    [switch]$All
)

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$diagramsDir = Join-Path $repoRoot 'docs\diagrams'
$exportDir = Join-Path $diagramsDir 'export'

$allRequested = [bool]$All
$requestedNames = @()
foreach ($item in @($Name)) {
    if ($null -eq $item) { continue }
    if ($item -ieq '--all' -or $item -ieq '-all') {
        $allRequested = $true
    } else {
        $requestedNames += $item
    }
}
$Name = $requestedNames

if ($allRequested -and $Name.Count -gt 0) {
    throw '不能同时指定图片名和 --all'
}
if (-not $allRequested -and $Name.Count -eq 0) {
    throw '用法：build-diagrams.ps1 <图片名> [...] 或 build-diagrams.ps1 --all'
}
if (-not (Get-Command npx -ErrorAction SilentlyContinue)) {
    throw '未找到 npx，请先安装 Node.js 并确保 npx 在 PATH 中'
}

New-Item -ItemType Directory -Force -Path $exportDir | Out-Null

$inputs = @()
if ($allRequested) {
    $inputs = @(Get-ChildItem -LiteralPath $diagramsDir -Filter '*.mmd' -File | Sort-Object Name)
    if ($inputs.Count -eq 0) {
        throw "未找到 Mermaid 源文件：$diagramsDir"
    }
} else {
    foreach ($item in $Name) {
        $fileName = [System.IO.Path]::GetFileName($item)
        if ([System.IO.Path]::GetExtension($fileName) -ne '.mmd') {
            $fileName = "$fileName.mmd"
        }
        $source = Join-Path $diagramsDir $fileName
        if (-not (Test-Path -LiteralPath $source -PathType Leaf)) {
            throw "找不到图片源文件：$source"
        }
        $inputs += Get-Item -LiteralPath $source
    }
}

foreach ($sourceItem in $inputs) {
    $stem = [System.IO.Path]::GetFileNameWithoutExtension($sourceItem.Name)
    $output = Join-Path $exportDir "$stem.png"
    Write-Host "构建图片：$stem"
    & npx -y @mermaid-js/mermaid-cli -i $sourceItem.FullName -o $output --size 2000 -b white
    if ($LASTEXITCODE -ne 0) {
        throw "构建图片失败：$stem（mermaid-cli 退出码 $LASTEXITCODE）"
    }
    if (-not (Test-Path -LiteralPath $output -PathType Leaf)) {
        throw "未生成图片：$output"
    }
}

Write-Host "共构建 $($inputs.Count) 张图片，输出目录：$exportDir"
