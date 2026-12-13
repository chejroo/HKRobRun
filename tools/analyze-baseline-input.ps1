# Analiza baseline inputu (S-0a). Czyta input.csv + devices.txt, liczy rozklady
# predkosci, tremor, przestrzelenia i kadencje raportow per urzadzenie.
# Uzycie: .\analyze-baseline-input.ps1 [-Dir <katalog>] [-QpcFreq <hz>]
param(
    [string]$Dir = (Join-Path $env:TEMP 'hk-baseline'),
    [Nullable[double]]$QpcFreq = $null
)

$ErrorActionPreference = 'Stop'
$csv = Join-Path $Dir 'input.csv'
$devMap = Join-Path $Dir 'devices.txt'
if (-not (Test-Path $csv)) { throw "BRAK $csv" }

if (-not $QpcFreq) {
    # QPC jest staly per boot; odczyt przez Add-Type (bez zapisu do rejestru).
    if (-not ('QpcProbe' -as [type])) {
        Add-Type -MemberDefinition '[DllImport("kernel32.dll")] public static extern bool QueryPerformanceFrequency(out long v);' -Name QpcProbe -Namespace W
    }
    $f = 0L
    [void][W.QpcProbe]::QueryPerformanceFrequency([ref]$f)
    $QpcFreq = [double]$f
}
"QPC: $QpcFreq Hz"

$rows = Import-Csv $csv
"wiersze: $($rows.Count)"
if ($rows.Count -eq 0) { exit 0 }

function Pct([double[]]$sorted, [double]$p) {
    if ($sorted.Count -eq 0) { return 0 }
    $i = [Math]::Min($sorted.Count - 1, [Math]::Max(0, [int][Math]::Round($p * ($sorted.Count - 1))))
    return $sorted[$i]
}

foreach ($g in ($rows | Group-Object dev)) {
    $dev = $g.Name
    $cols = if (Test-Path $devMap) {
        $line = (Select-String -Path $devMap -Pattern "^$dev`t" | Select-Object -First 1).Line
        if ($line) { $line -split "`t" }
    }
    $type = if ($cols -and $cols.Count -ge 4) { $cols[2] } else { '?' }
    $name = if ($cols -and $cols.Count -ge 4) { $cols[3] } elseif ($cols -and $cols.Count -eq 3) { $cols[2] } else { '' }
    "=== urzadzenie $dev [$type] $name"
    $ev = $g.Group
    $n = $ev.Count
    $t = @($ev | ForEach-Object { [double]$_.qpc / $QpcFreq })
    $span = $t[-1] - $t[0]
    if ($span -le 0) { continue }
    $dts = New-Object System.Collections.Generic.List[double]
    for ($i = 1; $i -lt $n; $i++) { $dts.Add(($t[$i] - $t[$i - 1]) * 1000.0) }
    $dtsSorted = $dts | Sort-Object
    "zdarzenia: $n w $([Math]::Round($span,1)) s = $([Math]::Round($n / $span,1)) /s"
    "dt ms: p10={0:N2} med={1:N2} p90={2:N2} max={3:N1}" -f (Pct $dtsSorted 0.1), (Pct $dtsSorted 0.5), (Pct $dtsSorted 0.9), ($dtsSorted | Select-Object -Last 1)
    $medDt = Pct $dtsSorted 0.5
    if ($medDt -gt 3) { "UWAGA: mediana dt {0:N1} ms = kanal zdalny (RDP), nie fizyczna mysz; tempo i skoki policzone na pakietach RDP" -f $medDt }

    # predkosc: |d| / dt (count/ms), tylko ruch
    $spd = New-Object System.Collections.Generic.List[double]
    $absAll = New-Object System.Collections.Generic.List[double]
    for ($i = 1; $i -lt $n; $i++) {
        $dx = [double]$ev[$i].dx; $dy = [double]$ev[$i].dy
        $m = [Math]::Sqrt($dx * $dx + $dy * $dy)
        if ($m -gt 0) { $absAll.Add($m); if ($dts[$i - 1] -gt 0) { $spd.Add($m / $dts[$i - 1]) } }
    }
    $spdS = $spd | Sort-Object
    $absS = $absAll | Sort-Object
    "skok count: med={0:N1} p90={1:N1} p99={2:N1} max={3:N0}" -f (Pct $absS 0.5), (Pct $absS 0.9), (Pct $absS 0.99), ($absS | Select-Object -Last 1)
    "tempo count/ms: med={0:N2} p90={1:N2} p99={2:N2}" -f (Pct $spdS 0.5), (Pct $spdS 0.9), (Pct $spdS 0.99)

    # tremor: serie malych ruchow w tym samym kierunku; prog skalowany do mediany skoku,
    # bo przez RDP delty sa w tysiacach countow
    $smallThr = [int][Math]::Max(3, [Math]::Round((Pct $absS 0.5) * 0.02))
    "prog drobnego ruchu: <= $smallThr count"
    $segs = 0; $segLen = 0; $lastSign = 0
    for ($i = 1; $i -lt $n; $i++) {
        $dx = [int]$ev[$i].dx
        $m = [Math]::Abs($dx) + [Math]::Abs([int]$ev[$i].dy)
        $sign = [Math]::Sign($dx)
        if ($m -gt 0 -and $m -le $smallThr -and ($sign -eq $lastSign -or $lastSign -eq 0)) { $segLen++ }
        else { if ($segLen -ge 3) { $segs++ }; $segLen = 0 }
        if ($m -gt $smallThr) { $lastSign = 0 } else { $lastSign = $sign }
    }
    "serie drobnych ruchow >=3 zdarzen: $segs"

    # przestrzelenie: zmiana znaku po serii >=15 count z predkoscia >1,5 count/ms
    $over = 0
    $flips = 0
    for ($i = 2; $i -lt $n; $i++) {
        $a = [int]$ev[$i - 1].dx; $b = [int]$ev[$i].dx
        if ($a -ne 0 -and $b -ne 0 -and [Math]::Sign($a) -ne [Math]::Sign($b)) { $flips++ }
        if ([Math]::Abs($a) -ge 15 -and [Math]::Sign($a) -ne [Math]::Sign($b) -and $b -ne 0) { $over++ }
    }
    "przestrzelenia (zmiana kierunku po >=15 count): $over"
    "zmiany kierunku: {0} = {1:N2} /s" -f $flips, ($flips / $span)
}
