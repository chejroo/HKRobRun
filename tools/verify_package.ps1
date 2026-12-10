<#
.SYNOPSIS
    Automated subset of VERIFICATION.md for a released HK drop-in package.
.DESCRIPTION
    Checks (summary at the end, exit code 0 = all green):
      1. Zip SHA-256 (compare against -ExpectedHash if given).
      2. Every payload file's SHA-256 + size must match the shipped
         MANIFEST.txt rows (and vice versa - no unlisted files).
      3. Hygiene: no *.pdb, no info.db anywhere in the package.
      4. Identity: ASCII + UTF-16 strings scan of HK.exe for
         Veox / VeoxDMA / veox / hypnblur / buymeacoffee (expect 0 hits).
      5. Layout spot-check of runtime DLLs, BVH, curves and maps.
.EXAMPLE
    powershell -File tools\release\verify_package.ps1 `
        -ExpectedHash 4EB06B80464047EF94C00147A3D55A10C1C33D2EBECFBDB5D73D5BFEC66517BF
#>
[CmdletBinding()]
param(
    [string]$Package,
    [string]$ExpectedHash
)

$ErrorActionPreference = 'Stop'
# Locate the repo root by walking up from this script until a .git marker is
# found (survives future relocation of the script within the tools tree).
$anchor = if ($PSScriptRoot) { $PSScriptRoot } else { (Get-Location).Path }
$RepoRoot = $anchor
while ($RepoRoot -and -not (Test-Path (Join-Path $RepoRoot '.git'))) {
    $parent = Split-Path $RepoRoot
    if ($parent -eq $RepoRoot) { $RepoRoot = $null; break }
    $RepoRoot = $parent
}
if (-not $RepoRoot) { $RepoRoot = (Get-Location).Path }
if (-not $Package) { $Package = Join-Path $RepoRoot '_upload\HK.zip' }

$failures = [System.Collections.Generic.List[string]]::new()
$passes   = [System.Collections.Generic.List[string]]::new()
function Pass($msg) { $script:passes.Add($msg) | Out-Null; Write-Host "  PASS  $msg" -ForegroundColor Green }
function Fail($msg) { $script:failures.Add($msg) | Out-Null; Write-Host "  FAIL  $msg" -ForegroundColor Red }

# ---- 1. package exists + hash --------------------------------------------------
if (-not (Test-Path $Package)) { throw "Package not found: $Package" }
$zipHash = (Get-FileHash $Package -Algorithm SHA256).Hash
if ($ExpectedHash) {
    if ($zipHash -eq $ExpectedHash.ToUpperInvariant()) { Pass "zip SHA-256 matches expected ($zipHash)" }
    else { Fail "zip SHA-256 $zipHash != expected $ExpectedHash" }
} else {
    Pass "zip SHA-256 computed: $zipHash (record this next to the distribution)"
}

# ---- 2. extract + manifest comparison ------------------------------------------
$temp = Join-Path ([IO.Path]::GetTempPath()) ("hk_verify_" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $temp | Out-Null
try {
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [IO.Compression.ZipFile]::ExtractToDirectory($Package, $temp)

    $manifestPath = Join-Path $temp 'MANIFEST.txt'
    if (-not (Test-Path $manifestPath)) { throw 'MANIFEST.txt missing from package' }
    $entries = @{}
    foreach ($line in (Get-Content $manifestPath)) {
        if ($line -match '^([0-9A-F]{64})\s+(\d+)\s+(.+)$') {
            $entries[$Matches[3].Trim()] = [pscustomobject]@{ Hash = $Matches[1]; Bytes = [long]$Matches[2] }
        }
    }
    if ($entries.Count -eq 0) { throw 'MANIFEST.txt parsed to zero entries (format changed?)' }

    $actual = @{}
    foreach ($f in (Get-ChildItem $temp -Recurse -File)) {
        $rel = $f.FullName.Substring($temp.Length + 1)
        if ($rel -eq 'MANIFEST.txt') { continue }   # manifest excludes itself by construction
        $actual[$rel] = [pscustomobject]@{ Hash = (Get-FileHash $f.FullName -Algorithm SHA256).Hash; Bytes = $f.Length }
    }

    foreach ($rel in ($entries.Keys | Sort-Object)) {
        if (-not $actual.ContainsKey($rel)) { Fail "manifest lists '$rel' but it is absent from the zip"; continue }
        $a = $actual[$rel]; $e = $entries[$rel]
        if ($a.Hash -eq $e.Hash -and $a.Bytes -eq $e.Bytes) { Pass "$rel" }
        else { Fail "$rel hash/size mismatch (manifest $($e.Hash)/$($e.Bytes) vs actual $($a.Hash)/$($a.Bytes))" }
    }
    foreach ($rel in ($actual.Keys | Sort-Object)) {
        if (-not $entries.ContainsKey($rel)) { Fail "'$rel' present in zip but not listed in MANIFEST.txt" }
    }

    # ---- 3. hygiene --------------------------------------------------------------
    $pdb = Get-ChildItem $temp -Recurse -Filter *.pdb -File
    if ($pdb) { Fail ("debug symbols present: " + (($pdb | ForEach-Object Name) -join ', ')) }
    else { Pass 'no .pdb files shipped' }
    if (Test-Path (Join-Path $temp 'info.db')) { Fail 'stale info.db (MemProcFS symbol cache) shipped' }
    else { Pass 'no info.db shipped' }

    # ---- 4. binary identity scan --------------------------------------------------
    $exe = Join-Path $temp 'HK.exe'
    if (Test-Path $exe) {
        $bytes = [IO.File]::ReadAllBytes($exe)
        $ascii = [Text.Encoding]::ASCII.GetString($bytes)
        $uni   = [Text.Encoding]::Unicode.GetString($bytes)
        $bad = 0
        foreach ($token in 'VeoxDMA', 'Veox', 'veox', 'hypnblur', 'buymeacoffee') {
            $hits = ([regex]::Matches($ascii, [regex]::Escape($token))).Count +
                    ([regex]::Matches($uni,   [regex]::Escape($token))).Count
            if ($hits -gt 0) { Fail "$token found $hits time(s) in HK.exe strings"; $bad += $hits }
        }
        if ($bad -eq 0) { Pass 'HK.exe identity scan clean (Veox*/hypnblur/buymeacoffee = 0, ASCII+UTF-16)' }
    } else { Fail 'HK.exe missing from package root' }

    # ---- 5. layout spot-check -----------------------------------------------------
    foreach ($must in 'HK.exe', 'MANIFEST.txt', 'vmm.dll', 'leechcore.dll', 'FTD3XX.dll',
                      'OrbitResources.dll', 'city_colliders.bvh', 'abcurves_continuous.bin') {
        if (Test-Path (Join-Path $temp $must)) { Pass "layout: $must present" }
        else { Fail "layout: $must MISSING" }
    }
    $maps = Get-ChildItem (Join-Path $temp 'maps') -Filter *.png -ErrorAction SilentlyContinue
    if ($maps -and $maps.Count -gt 0) { Pass ("layout: maps\ contains $($maps.Count) png(s)") }
    else { Fail 'layout: maps\ missing or empty' }
}
finally {
    Remove-Item $temp -Recurse -Force -ErrorAction SilentlyContinue
}

# ---- summary -----------------------------------------------------------------------
Write-Host ''
Write-Host ('RESULT: {0} passed, {1} failed' -f $passes.Count, $failures.Count) -ForegroundColor $(if ($failures.Count) { 'Red' } else { 'Green' })
if ($failures.Count) { $failures | ForEach-Object { Write-Host "  - $_" -ForegroundColor Red }; exit 1 }
exit 0
