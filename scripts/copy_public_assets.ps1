# 同步产品公开资源并逐文件记录摘要，避免新增模块遗漏在手写文件列表之外。
param(
    [Parameter(Mandatory = $true)][string]$SourceDir,
    [Parameter(Mandatory = $true)][string]$DistDir
)
$ErrorActionPreference = 'Stop'
$sourceRoot = (Resolve-Path -LiteralPath $SourceDir).Path.TrimEnd('\', '/')
$sourcePrefix = $sourceRoot + [IO.Path]::DirectorySeparatorChar
$publicRoot = [IO.Path]::GetFullPath((Join-Path $DistDir 'public'))
$publicPrefix = $publicRoot.TrimEnd('\', '/') + [IO.Path]::DirectorySeparatorChar
if ($publicPrefix.StartsWith($sourcePrefix, [StringComparison]::OrdinalIgnoreCase)) { throw '发行目录不能位于源资源目录内' }
$formats = @('.js', '.mjs', '.css', '.html', '.svg', '.png', '.jpg', '.jpeg', '.webp', '.gif', '.ico', '.woff', '.woff2', '.ttf', '.otf', '.wasm', '.webmanifest')
$assets = @(Get-ChildItem -LiteralPath $sourceRoot -Recurse -File -Force | Sort-Object FullName)
if (-not $assets.Count) { throw '产品公开资源目录为空' }
# 所有项目都先校验，再开始复制；vendor原有的源码来源记录和许可证也必须保留。
foreach ($asset in $assets) {
    $relative = $asset.FullName.Substring($sourcePrefix.Length).Replace('\', '/')
    if ($asset.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "拒绝复制链接资源：$relative" }
    if ($relative.Split('/') | Where-Object { $_.StartsWith('.') -or $_ -in @('node_modules', 'tests', 'fixtures') }) { throw "资源目录包含非产品文件：$relative" }
    if (-not $relative.StartsWith('vendor/') -and $asset.Extension.ToLowerInvariant() -notin $formats) { throw "未声明的产品资源格式：$relative" }
}
$records = [Collections.Generic.List[object]]::new()
foreach ($asset in $assets) {
    $relative = $asset.FullName.Substring($sourcePrefix.Length)
    $target = [IO.Path]::GetFullPath((Join-Path $publicRoot $relative))
    if (-not $target.StartsWith($publicPrefix, [StringComparison]::OrdinalIgnoreCase)) { throw "资源路径超出发行目录：$relative" }
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $target) | Out-Null
    Copy-Item -LiteralPath $asset.FullName -Destination $target -Force
    $expected = (Get-FileHash -LiteralPath $asset.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
    $actual = (Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($actual -ne $expected) { throw "公开资源复制后摘要不匹配：$relative" }
    $records.Add([ordered]@{ path = 'public/' + $relative.Replace('\', '/'); sha256 = $actual; bytes = (Get-Item -LiteralPath $target).Length })
}
$manifest = [ordered]@{ schemaVersion = 1; scope = '产品public目录的完整文件快照'; files = @($records) }
$manifest | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $DistDir 'public-assets-manifest.json') -Encoding utf8
Write-Output "公开资源已同步并核对：$($records.Count) 份。"
