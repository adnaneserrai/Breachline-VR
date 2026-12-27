# Shows the game version, then downloads the base files that Breachline VR needs
# and that cannot be shipped with it. Existing files are never replaced.
param([string]$Archive)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$game = $PSScriptRoot
$url = 'https://github.com/Aeka0/Overlord/releases/download/v0.8.0-beta/Overlord.Beta.8.7z'
$hash = '46342a80974a470c951447fc86fd7f3e003e38e4e9cf36de0945bebb8b174bdf'
$extractorUrl = 'https://github.com/ip7z/7zip/releases/download/26.00/7zr.exe'
$extractorHash = '4bec0bc59836a890a11568b58bd12a3e7b23a683557340562da211b6088058ba'
$work = Join-Path $env:TEMP ('breachline-setup-' + [guid]::NewGuid().ToString('N'))

[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

try {
    # The game's executable has either name. The mod looks for them in this order.
    $exe = 'MW2CR.exe', 'h2_sp64_bnet_ship.exe' | ForEach-Object { Join-Path $game $_ } |
        Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
    if (-not $exe) {
        throw 'MW2CR.exe is not here. Extract the ZIP into the game folder, then run setup.bat again.'
    }
    # The launcher checks the version itself. This only tells which one is here.
    switch ((Get-Item -LiteralPath $exe).Length) {
        14803528 { Write-Host 'Game version: April 2020 (OK)' }
        14803144 { Write-Host 'Game version: February 2021 (OK)' }
        default { Write-Host "Game version: not known yet ($(Split-Path $exe -Leaf) is $_ bytes). It may still work." }
    }

    New-Item -ItemType Directory -Path $work | Out-Null
    if (-not $Archive) {
        $Archive = Join-Path $work 'base.7z'
        Write-Host "Downloading the base files (60 MB) from $url"
        Invoke-WebRequest -Uri $url -OutFile $Archive -UseBasicParsing
    }
    if ((Get-FileHash -LiteralPath $Archive -Algorithm SHA256).Hash -ne $hash) {
        throw 'The download is damaged or has changed. Run setup.bat again later.'
    }

    # Windows 11 can open 7z archives by itself. Older versions use an installed
    # 7-Zip, or its small official extractor, which is downloaded and then removed.
    $out = Join-Path $work 'files'
    New-Item -ItemType Directory -Path $out | Out-Null
    $ErrorActionPreference = 'Continue'
    & "$env:SystemRoot\System32\tar.exe" -xf $Archive -C $out 2>$null
    $extracted = $LASTEXITCODE -eq 0
    $sevenZip = Join-Path $env:ProgramFiles '7-Zip\7z.exe'
    if (-not $extracted -and (Test-Path -LiteralPath $sevenZip)) {
        & $sevenZip x $Archive "-o$out" -y | Out-Null
        $extracted = $LASTEXITCODE -eq 0
    }
    if (-not $extracted) {
        $extractor = Join-Path $work '7zr.exe'
        Invoke-WebRequest -Uri $extractorUrl -OutFile $extractor -UseBasicParsing
        if ((Test-Path -LiteralPath $extractor) -and
            (Get-FileHash -LiteralPath $extractor -Algorithm SHA256).Hash -eq $extractorHash) {
            & $extractor x $Archive "-o$out" -y | Out-Null
            $extracted = $LASTEXITCODE -eq 0
        }
    }
    $ErrorActionPreference = 'Stop'
    if (-not $extracted) {
        throw 'Windows could not open the archive. Install 7-Zip from https://www.7-zip.org, then run setup.bat again.'
    }

    $root = Get-ChildItem -LiteralPath $out -Directory | Select-Object -First 1
    $source = Join-Path $root.FullName 'h2-mod'
    $files = @(Get-ChildItem -LiteralPath $source -Recurse -File | Where-Object {
        $_.Extension -eq '.flac' -or $_.FullName.StartsWith((Join-Path $source 'zone') + '\')
    })
    if (-not $files) { throw 'The archive does not contain the expected files.' }
    $added = 0
    foreach ($file in $files) {
        $target = Join-Path (Join-Path $game 'h2-mod') $file.FullName.Substring($source.Length + 1)
        if (Test-Path -LiteralPath $target) { continue }
        New-Item -ItemType Directory -Force -Path (Split-Path $target) | Out-Null
        # Rename last, so an interrupted copy is never taken for a finished file.
        Copy-Item -LiteralPath $file.FullName -Destination "$target.tmp" -Force
        Move-Item -LiteralPath "$target.tmp" -Destination $target
        $added++
    }
    Write-Host "Done: $added files added, $($files.Count - $added) already there."
    Write-Host 'Start breachline.exe.'
    $code = 0
} catch {
    Write-Host "Setup stopped: $($_.Exception.Message)" -ForegroundColor Red
    $code = 1
} finally {
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}
exit $code
