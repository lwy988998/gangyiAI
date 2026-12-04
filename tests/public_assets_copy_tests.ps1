# 新模块自动进入资源清单；非产品文件和未知格式必须在复制前拒绝。
$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot
$testRoot = Join-Path ([IO.Path]::GetTempPath()) ('gangyi-public-assets-' + [guid]::NewGuid().ToString('N'))
$sourceDir = Join-Path $testRoot 'source'
$distDir = Join-Path $testRoot 'dist'
New-Item -ItemType Directory -Force -Path (Join-Path $sourceDir 'modules'), (Join-Path $sourceDir 'vendor') | Out-Null
[IO.File]::WriteAllText((Join-Path $sourceDir 'modules/future-lab.js'), 'window.futureLab=true;')
[IO.File]::WriteAllText((Join-Path $sourceDir 'future.css'), 'body{color:blue}')
[IO.File]::WriteAllText((Join-Path $sourceDir 'vendor/LICENSE'), '虚构测试许可')
& (Join-Path $repoRoot 'scripts/copy_public_assets.ps1') -SourceDir $sourceDir -DistDir $distDir
$manifestPath = Join-Path $distDir 'public-assets-manifest.json'
$manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
if ($manifest.files.Count -ne 3 -or 'public/modules/future-lab.js' -notin $manifest.files.path -or 'public/vendor/LICENSE' -notin $manifest.files.path) { throw '新增模块或许可没有进入清单' }
foreach ($entry in $manifest.files) {
    if ((Get-FileHash -LiteralPath (Join-Path $distDir $entry.path) -Algorithm SHA256).Hash.ToLowerInvariant() -ne $entry.sha256) { throw '复制清单摘要不符' }
}
$before = (Get-FileHash -LiteralPath $manifestPath -Algorithm SHA256).Hash
$unexpected = Join-Path $sourceDir '.env'
[IO.File]::WriteAllText($unexpected, '仅用于拒绝检查的虚构内容')
$rejected = $false
try { & (Join-Path $repoRoot 'scripts/copy_public_assets.ps1') -SourceDir $sourceDir -DistDir $distDir }
catch { if ($_.Exception.Message -notlike '*非产品文件*') { throw }; $rejected = $true }
if (-not $rejected -or (Test-Path -LiteralPath (Join-Path $distDir 'public/.env'))) { throw '非产品文件未被拒绝' }
Remove-Item -LiteralPath $unexpected
[IO.File]::WriteAllText((Join-Path $sourceDir 'unknown.input'), '未知资源类型')
$rejected = $false
try { & (Join-Path $repoRoot 'scripts/copy_public_assets.ps1') -SourceDir $sourceDir -DistDir $distDir }
catch { if ($_.Exception.Message -notlike '*未声明的产品资源格式*') { throw }; $rejected = $true }
if (-not $rejected -or (Get-FileHash -LiteralPath $manifestPath -Algorithm SHA256).Hash -ne $before) { throw '未知格式未被拒绝或改写了已有清单' }
Write-Output '公开资源新增模块、许可、摘要和拒绝检查通过。'
