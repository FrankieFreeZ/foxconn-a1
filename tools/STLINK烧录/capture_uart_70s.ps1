<#
A1 UART log capture - byte exact, UTF-8 safe, 70 seconds by default.
Wiring : module pin 24 / 25 (UART_2) @ 115200 8N1 via USB-TTL adapter.
Usage  : powershell -ExecutionPolicy Bypass -File capture_uart_70s.ps1 -Port COM3 -Seconds 70
Output : <script dir>\uart_yyyyMMdd_HHmmss.log  (raw UTF-8 bytes + timestamps)

IMPORTANT: start this FIRST, then power-cycle A1. The script records the whole
70 s window including the STA attempt at ~48 s and the SoftAP fallback at ~65 s.
#>
param(
    [string]$Port    = "",
    [int]   $Seconds = 70,
    [int]   $Baud    = 115200
)

$ErrorActionPreference = "Stop"
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

Write-Host "=== A1 UART capture ==="
$spNames = [System.IO.Ports.SerialPort]::GetPortNames()
Write-Host ("SerialPort names : " + $(if ($spNames.Count) { $spNames -join ', ' } else { '(none)' }))
try {
    Get-PnpDevice -Class Ports -ErrorAction SilentlyContinue |
        Where-Object { $_.FriendlyName -match 'COM\d+' } |
        ForEach-Object { Write-Host ("PnP port         : " + $_.FriendlyName + "  [" + $_.Status + "]") }
} catch { }

if ([string]::IsNullOrEmpty($Port)) {
    Write-Host ""
    Write-Host "[STOP] Please specify the USB-TTL COM port, e.g.  -Port COM3"
    Write-Host "       COM1 is usually the motherboard port, NOT the USB-TTL adapter."
    Write-Host "       Plug in the adapter, check Device Manager, then pass -Port COMx."
    exit 2
}
if ($spNames.Count -gt 0 -and $spNames -notcontains $Port) {
    Write-Host "[WARN] $Port is not currently enumerated; trying anyway."
}

$stamp = Get-Date -Format "yyyyMMdd_HHmmss"
$out   = Join-Path $PSScriptRoot ("uart_" + $stamp + ".log")

$sp = New-Object System.IO.Ports.SerialPort
$sp.PortName     = $Port
$sp.BaudRate     = $Baud
$sp.Parity       = [System.IO.Ports.Parity]::None
$sp.DataBits     = 8
$sp.StopBits     = [System.IO.Ports.StopBits]::One
$sp.Handshake    = [System.IO.Ports.Handshake]::None
$sp.ReadTimeout  = 200
$sp.WriteTimeout = 200
$sp.DtrEnable    = $false
$sp.RtsEnable    = $false

try { $sp.Open() }
catch {
    Write-Host "[ERROR] Cannot open $Port : $($_.Exception.Message)"
    Write-Host "        Check the adapter is plugged in and no other tool (PuTTY / Arduino serial monitor) holds it."
    exit 1
}

$fs = [System.IO.File]::Open($out, [System.IO.FileMode]::Create,
                             [System.IO.FileAccess]::Write, [System.IO.FileShare]::Read)
$head = [System.Text.Encoding]::ASCII.GetBytes(
    "# A1 UART capture`r`n" +
    "# port=$Port baud=$Baud start=$(Get-Date -Format o)`r`n" +
    "# duration=$Seconds s`r`n" +
    "# raw bytes preserved (A1 logs are UTF-8); open this file as UTF-8`r`n")
$fs.Write($head, 0, $head.Length)

Write-Host ""
Write-Host "File   : $out"
Write-Host ">>> NOW power-cycle A1 (unplug power, wait 2 s, plug back). Capturing $Seconds s ..."
Write-Host ""

$buf  = New-Object byte[] 4096
$line = [System.Collections.Generic.List[byte]]::new()
$sw   = [System.Diagnostics.Stopwatch]::StartNew()

while ($sw.Elapsed.TotalSeconds -lt $Seconds) {
    try {
        $n = 0
        if ($sp.BytesToRead -gt 0) {
            $want = [Math]::Min($buf.Length, $sp.BytesToRead)
            $n = $sp.Read($buf, 0, $want)
        }
        if ($n -gt 0) {
            for ($i = 0; $i -lt $n; $i++) {
                $b = $buf[$i]
                if ($b -eq 10) {
                    $ts  = [System.Text.Encoding]::ASCII.GetBytes(("[{0:HH:mm:ss.fff}] " -f (Get-Date)))
                    $arr = $line.ToArray()
                    $fs.Write($ts, 0, $ts.Length)
                    $fs.Write($arr, 0, $arr.Length)
                    $fs.WriteByte(10)
                    $fs.Flush()
                    $txt = [System.Text.Encoding]::UTF8.GetString($arr).TrimEnd([char]13)
                    Write-Host ("[{0:HH:mm:ss}] {1}" -f (Get-Date), $txt)
                    $line.Clear()
                } elseif ($b -ne 13) {
                    $line.Add($b)
                }
            }
        } else {
            Start-Sleep -Milliseconds 15
        }
    } catch {
        Start-Sleep -Milliseconds 15
    }
}

$fs.Close()
$sp.Close()
Write-Host ""
Write-Host "=== Done ($([Math]::Round($sw.Elapsed.TotalSeconds,1)) s). Log: $out ==="
