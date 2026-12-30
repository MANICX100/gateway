# Runs the program on real Windows and checks which URL the default browser receives.
# Adds a worse default route first, so the program must compare metrics. Needs an elevated shell.
param([Parameter(Mandatory)][string]$Exe)
$ErrorActionPreference = 'Stop'
$route = Get-NetRoute -DestinationPrefix 0.0.0.0/0 | Where-Object NextHop -ne 0.0.0.0 |
    Sort-Object { $_.RouteMetric + $_.InterfaceMetric } | Select-Object -First 1
$decoy = $route.NextHop -replace '\d+$', '253'
New-NetRoute -DestinationPrefix 0.0.0.0/0 -InterfaceIndex $route.InterfaceIndex -NextHop $decoy `
    -RouteMetric 5000 -PolicyStore ActiveStore | Out-Null
try {
    $time = Measure-Command { $script:p = Start-Process $Exe -PassThru -Wait }
    "exit $($p.ExitCode) in $([int]$time.TotalMilliseconds) ms"
    if ($p.ExitCode) { throw 'nonzero exit' }
    $want = "http://$($route.NextHop)/"
    foreach ($i in 1..40) {
        $seen = Get-CimInstance Win32_Process | Where-Object { $_.CommandLine -match 'http://[\d.]+/|neverssl' }
        if ($seen) { break }
        Start-Sleep -Milliseconds 250
    }
    $seen | ForEach-Object { "$($_.Name): $($_.CommandLine)" }
    if (-not ($seen | Where-Object { $_.CommandLine.Contains($want) })) { throw "no browser received $want" }
    "ok   browser received $want"
} finally {
    Remove-NetRoute -DestinationPrefix 0.0.0.0/0 -NextHop $decoy -Confirm:$false
}
