<#
Poll A1 /api/wifi/status for 70 s - companion to capture_uart_70s.ps1.
Usage : powershell -ExecutionPolicy Bypass -File poll_wifi_status_70s.ps1 -Seconds 70 -StaIp 192.168.5.57

Targets:
  192.168.4.1  = A1 SoftAP config page (needs the PC WLAN joined to A1_xxxx)
  -StaIp       = optional IP A1 gets on the router LAN (reached over Ethernet)

IMPORTANT: while A1 is trying STA it has NO SoftAP, so 192.168.4.1 will time out.
That gap IS the signal - it marks the STA attempt window. The first 200 response
after the gap is the SoftAP fallback moment. Use the UART script for the real
continuous timeline; this script only records reachability + status snapshots.
#>
param(
    [int]   $Seconds   = 70,
    [string]$StaIp     = "",
    [int]   $TimeoutMs = 600
)

$ErrorActionPreference = "Stop"
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

$targets = [System.Collections.Generic.List[string]]::new()
$targets.Add("192.168.4.1")
if (-not [string]::IsNullOrEmpty($StaIp)) { $targets.Add($StaIp) }

$stamp = Get-Date -Format "yyyyMMdd_HHmmss"
$out   = Join-Path $PSScriptRoot ("wifi_status_" + $stamp + ".log")
$log   = [System.Collections.Generic.List[string]]::new()
$log.Add("# A1 /api/wifi/status poll")
$log.Add("# start=$(Get-Date -Format o) duration=$Seconds s targets=$($targets -join ',')")

function Get-A1Status([string]$ip) {
    try {
        $req = [System.Net.HttpWebRequest]::Create("http://$ip/api/wifi/status")
        $req.Method           = "GET"
        $req.Timeout          = $TimeoutMs
        $req.ReadWriteTimeout = $TimeoutMs
        $req.KeepAlive        = $false
        $req.UserAgent        = "A1-diag/1.0"
        $res  = $req.GetResponse()
        $code = [int]$res.StatusCode
        $sr   = New-Object System.IO.StreamReader($res.GetResponseStream())
        $body = $sr.ReadToEnd()
        $sr.Close()
        $res.Close()
        return @($code, $body.Trim())
    } catch {
        return @(0, "")
    }
}

Write-Host "=== A1 status poll ==="
Write-Host "Targets : $($targets -join ', ')"
Write-Host "File    : $out"
Write-Host ">>> Start now, then power-cycle A1. Polling $Seconds s ..."
Write-Host ""

$sw = [System.Diagnostics.Stopwatch]::StartNew()
while ($sw.Elapsed.TotalSeconds -lt $Seconds) {
    $t = Get-Date -Format "HH:mm:ss.fff"
    foreach ($ip in $targets) {
        $r    = Get-A1Status $ip
        $code = $r[0]
        $body = $r[1]
        $el   = "{0,5:N1}" -f $sw.Elapsed.TotalSeconds
        if ($code -eq 200) {
            $line = "[$t  t+$el s] $ip -> 200  $body"
        } else {
            $line = "[$t  t+$el s] $ip -> timeout / unreachable"
        }
        Write-Host $line
        $log.Add($line)
    }
    $left = $Seconds - $sw.Elapsed.TotalSeconds
    if ($left -gt 0) {
        Start-Sleep -Milliseconds ([int][Math]::Min(400, $left * 1000))
    }
}

[System.IO.File]::WriteAllLines($out, $log, [System.Text.UTF8Encoding]::new($false))
Write-Host ""
Write-Host "=== Done. Log: $out ==="
