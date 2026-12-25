# Downloads the NVIDIA DLSS SDK from NVIDIA's own repository into deps/ngx.
# The SDK has its own licence. It is ignored by Git and must stay out of commits.
param(
    [switch]$AcceptLicense,
    [string]$Version = 'v310.9.16'
)
$ErrorActionPreference = 'Stop'
$licence = "https://github.com/NVIDIA/DLSS/blob/$Version/LICENSE.txt"
if (-not $AcceptLicense) {
    Write-Host "Read the NVIDIA DLSS SDK licence first: $licence"
    Write-Host 'If you accept it, run this script again with -AcceptLicense.'
    exit 1
}

$root = Split-Path $PSScriptRoot -Parent
$target = Join-Path $root 'deps/ngx'
$source = Join-Path ([IO.Path]::GetTempPath()) ('dlss-sdk-' + [guid]::NewGuid())
try {
    git -c advice.detachedHead=false clone --quiet --depth 1 --filter=blob:none --sparse --branch $Version https://github.com/NVIDIA/DLSS.git $source
    if ($LASTEXITCODE -ne 0) { throw 'The DLSS SDK could not be downloaded.' }
    git -C $source sparse-checkout set --no-cone '/include/*.h' '/LICENSE.txt' '/lib/Windows_x86_64/x64/nvsdk_ngx_s.lib' '/lib/Windows_x86_64/rel/nvngx_dlss.dll'
    if ($LASTEXITCODE -ne 0) { throw 'The DLSS SDK files could not be selected.' }
    New-Item -ItemType Directory -Force $target | Out-Null
    Get-ChildItem $source -Recurse -File -Include *.h, *.lib, *.dll, LICENSE.txt | Copy-Item -Destination $target -Force
}
finally {
    if (Test-Path $source) { Remove-Item $source -Recurse -Force }
}
foreach ($name in 'nvsdk_ngx.h', 'nvsdk_ngx_helpers.h', 'nvsdk_ngx_s.lib', 'nvngx_dlss.dll', 'LICENSE.txt') {
    if (-not (Test-Path (Join-Path $target $name))) { throw "Missing $name" }
}
Write-Host "DLSS SDK $Version is ready in deps/ngx."
