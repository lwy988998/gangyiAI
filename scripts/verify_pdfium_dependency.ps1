# 复用缓存时也核对固定PDFium归档的所有文件，不能仅凭DLL存在就信任缓存。
param([string]$DependencyRoot = (Join-Path (Split-Path -Parent $PSScriptRoot) 'third_party\pdfium-8100'))

$ErrorActionPreference = 'Stop'
$manifest = Get-Content -LiteralPath (Join-Path $PSScriptRoot 'pdfium-8100-files.json') -Raw | ConvertFrom-Json
$dependencyPath = [IO.Path]::GetFullPath($DependencyRoot)
$prefix = $dependencyPath.TrimEnd([IO.Path]::DirectorySeparatorChar) + [IO.Path]::DirectorySeparatorChar
$archive = Join-Path $dependencyPath $manifest.archive
$archiveVerified = $false
if (Test-Path -LiteralPath $archive -PathType Leaf) {
    if ((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant() -ne $manifest.archiveSha256) {
        throw 'PDFium缓存归档摘要不匹配，请核对来源后重新取得固定版本。'
    }
    $archiveVerified = $true
}
foreach ($file in $manifest.files) {
    $path = [IO.Path]::GetFullPath((Join-Path $dependencyPath $file.path))
    if (-not $path.StartsWith($prefix, [StringComparison]::OrdinalIgnoreCase)) {
        throw 'PDFium文件清单包含越界路径。'
    }
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) {
        throw "PDFium缓存缺少文件：$($file.path)"
    }
    if ((Get-Item -LiteralPath $path).Length -ne $file.bytes -or
        (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant() -ne $file.sha256) {
        throw "PDFium缓存文件与固定归档不一致：$($file.path)"
    }
}
[PSCustomObject]@{
    component = 'PDFium'
    version = $manifest.version
    verifiedFiles = $manifest.files.Count
    cachedArchiveVerified = $archiveVerified
} | ConvertTo-Json -Compress
