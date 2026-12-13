#Requires -Version 5.1
<#
.SYNOPSIS
一键构建打包 DisableInputGaming。

.DESCRIPTION
清理（可选）→ CMake 配置 → VS2022 并行构建 → 复制 exe 到 dist → 压缩 zip + 生成 SHA256。
版本号默认从 app.manifest 读取，也可通过 -Version 覆盖。

.EXAMPLE
.\build.ps1                 # 默认 Release 构建 + 打包
.\build.ps1 -Clean          # 全新构建（先删除 build/ 和 dist/）
.\build.ps1 -Version 2.0.0  # 指定版本号打包
.\build.ps1 -Configuration Debug -SkipZip  # 仅 Debug 构建不打包
#>
[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Release',

    [string]$BuildDir = 'build',

    [string]$OutputDir = 'dist',

    [string]$Version,

    [switch]$Clean,

    [switch]$SkipBuild,

    [switch]$SkipZip
)

$ErrorActionPreference = 'Stop'

# 脚本所在目录作为项目根目录
$root = $PSScriptRoot
if ([string]::IsNullOrWhiteSpace($root)) {
    $root = Get-Location
}

# ── 辅助函数 ──────────────────────────────────────────────

function Write-Step([string]$msg) {
    Write-Host "  >> $msg" -ForegroundColor Cyan
}

function Write-Ok([string]$msg) {
    Write-Host "  [OK] $msg" -ForegroundColor Green
}

function Format-FileSize([long]$bytes) {
    if     ($bytes -ge 1MB) { '{0:N1} MB' -f ($bytes / 1MB) }
    elseif ($bytes -ge 1KB) { '{0:N1} KB' -f ($bytes / 1KB) }
    else                    { "$bytes B" }
}

function Resolve-TargetPath {
    param([string]$Path)
    if (-not [System.IO.Path]::IsPathRooted($Path)) { $Path = Join-Path $root $Path }
    return [System.IO.Path]::GetFullPath($Path)
}

# ── 清理 ─────────────────────────────────────────────────

$buildDir  = Resolve-TargetPath $BuildDir
$outputDir = Resolve-TargetPath $OutputDir
if ($Clean) {
    if ($SkipBuild -or $buildDir.TrimEnd('\') -ne (Join-Path $root 'build') -or
        $outputDir.TrimEnd('\') -ne (Join-Path $root 'dist')) {
        throw '拒绝清理。仅允许在重新构建时清理项目下的 build 和 dist。'
    }
    # 先验证全部路径，防止连接点或符号链接指向项目外。
    $targets = @()
    foreach ($dir in @('build','dist')) {
        $path = Join-Path $root $dir
        if (Test-Path -LiteralPath $path) {
            $item = Get-Item -LiteralPath $path -Force
            if (-not $item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
                (Get-ChildItem -LiteralPath $path -Recurse -Force -Attributes ReparsePoint | Select-Object -First 1)) {
                throw "拒绝清理含链接或非目录的路径 $path"
            }
            $targets += $item.FullName
        }
    }
    foreach ($target in $targets) {
        Remove-Item -LiteralPath $target -Recurse -Force
        Write-Ok "已删除 $target"
    }
}

# ── 读取版本号 ────────────────────────────────────────────

if ([string]::IsNullOrWhiteSpace($Version)) {
    $manifestPath = Join-Path $root 'app.manifest'
    $manifest = Get-Content -Raw -LiteralPath $manifestPath
    $match = [regex]::Match($manifest, 'assemblyIdentity[^>]*version="([^"]+)"')
    if (-not $match.Success) {
        throw "无法从 $manifestPath 读取版本号，请通过 -Version 指定。"
    }
    $Version = $match.Groups[1].Value
}
if ($Version -notmatch '^[a-zA-Z0-9][a-zA-Z0-9._+-]*$') { throw '版本号包含无效字符。' }

# ── 构建 ─────────────────────────────────────────────────

if (-not $SkipBuild) {
    $cmake = Get-Command cmake -ErrorAction Stop

    Write-Step 'CMake 配置（Visual Studio 17 2022 x64）...'
    & $cmake.Source -S $root -B $buildDir -G 'Visual Studio 17 2022' -A x64 -DBUILD_TESTING=ON
    if ($LASTEXITCODE -ne 0) { throw 'CMake 配置失败。' }
    Write-Ok '配置完成'

    Write-Step "并行构建 $Configuration ..."
    & $cmake.Source --build $buildDir --config $Configuration -- /m
    if ($LASTEXITCODE -ne 0) { throw '构建失败。' }
    & ctest --test-dir $buildDir -C $Configuration --output-on-failure --no-tests=error
    if ($LASTEXITCODE -ne 0) { throw '测试失败，已停止打包。' }
    Write-Ok '构建完成'
} else {
    & "$root\tests\CheckBuild.ps1" -Exe (Join-Path $buildDir "$Configuration\DisableInputGaming.exe")
}

$exe = Join-Path $buildDir "$Configuration\DisableInputGaming.exe"
if (-not (Test-Path -LiteralPath $exe)) {
    throw "未找到构建产物：$exe"
}
$exeSize = (Get-Item -LiteralPath $exe).Length

# ── 打包 ─────────────────────────────────────────────────

$packageName = "DisableInputGaming-$Version-$Configuration-x64"
$packageDir  = Join-Path $outputDir $packageName
$zipPath     = "$packageDir.zip"

New-Item -ItemType Directory -Force -Path $outputDir | Out-Null
New-Item -ItemType Directory -Force -Path $packageDir | Out-Null
Copy-Item -LiteralPath $exe -Destination (Join-Path $packageDir 'DisableInputGaming.exe') -Force
Write-Ok 'exe 已复制到发布目录'

if (-not $SkipZip) {
    if (Test-Path -LiteralPath $zipPath) {
        Remove-Item -LiteralPath $zipPath -Force
    }
    Compress-Archive -LiteralPath (Join-Path $packageDir 'DisableInputGaming.exe') -DestinationPath $zipPath -CompressionLevel Optimal

    $hash     = (Get-FileHash -LiteralPath $zipPath -Algorithm SHA256).Hash
    $hashPath = "$zipPath.sha256"
    Set-Content -LiteralPath $hashPath -Value "$hash  $packageName.zip" -Encoding ASCII
    $zipSize   = (Get-Item -LiteralPath $zipPath).Length
    Write-Ok "打包完成：$zipPath"
} else {
    $hash    = '—'
    $zipSize = 0
    Write-Ok '已跳过压缩，仅保留发布目录。'
}

# ── 汇总 ─────────────────────────────────────────────────

Write-Host ''
Write-Host '  ═══════════════ 构建完成 ═══════════════' -ForegroundColor Yellow
Write-Host "  版本号      $Version"                     -ForegroundColor White
Write-Host "  配置        $Configuration (x64)"          -ForegroundColor White
Write-Host "  exe 大小    $(Format-FileSize $exeSize)"  -ForegroundColor White
if (-not $SkipZip) {
    Write-Host "  zip 大小    $(Format-FileSize $zipSize)" -ForegroundColor White
    Write-Host "  SHA256      $hash"                     -ForegroundColor White
    Write-Host "  zip 路径    $zipPath"                  -ForegroundColor White
}
Write-Host "  发布目录    $packageDir"                  -ForegroundColor White
Write-Host '  ════════════════════════════════════════' -ForegroundColor Yellow
