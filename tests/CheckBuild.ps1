param([Parameter(Mandatory)][string]$Exe)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$issues = @()
# 只读检查 PE 导入名称，避免依赖开发者命令提示符。
$bytes = [IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $Exe).Path)
if ([Text.Encoding]::ASCII.GetString($bytes) -match '(?i)(msvcp\d+|vcruntime\d+|api-ms-win-crt-|ucrtbase\.dll)') {
    $issues += '发布文件依赖动态 C/C++ 运行库'
}
# 在独立副本中验证拒绝清理，所有测试目录均为本次创建的空目录。
$testRoot = Join-Path $env:TEMP ("DIG-test-" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $testRoot | Out-Null
Copy-Item -LiteralPath "$root\build.ps1","$root\app.manifest" -Destination $testRoot
foreach ($name in 'build','assets') {
    New-Item -ItemType Directory -Path "$testRoot\$name" | Out-Null
}
try {
    & "$testRoot\build.ps1" -Clean -OutputDir assets
} catch {
    if ($_.Exception.Message -notlike '*拒绝清理*') { $issues += '未在清理前验证所有目录' }
}
foreach ($name in 'build','assets') {
    if (-not (Test-Path -LiteralPath "$testRoot\$name")) { $issues += "误删 $name" }
    else { [IO.Directory]::Delete("$testRoot\$name") }
}
Remove-Item -LiteralPath "$testRoot\build.ps1","$testRoot\app.manifest"
[IO.Directory]::Delete($testRoot)
if ($issues.Count) { throw ($issues -join '，') }
Write-Output '单文件和清理保护检查通过'
