# Capture the board's serial output to a log file (and console) for a given time.
# Usage: .\tools\serial_log.ps1 [-Port COM8] [-Baud 115200] [-Seconds 300] [-Out logs\serial.log] [-Reset]
param(
    [string]$Port = 'COM8',
    [int]$Baud = 115200,
    [int]$Seconds = 300,
    [string]$Out = (Join-Path $PSScriptRoot '..\logs\serial.log'),
    [switch]$Reset   # pulse RTS (= EN via CH340 auto-reset) to restart the board first
)
$dir = Split-Path $Out -Parent
if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Force $dir | Out-Null }
$sp = New-Object System.IO.Ports.SerialPort $Port, $Baud
$sp.Encoding = [System.Text.Encoding]::UTF8   # default is ASCII: umlauts would become "?"
$sp.DtrEnable = $false; $sp.RtsEnable = $false
$sp.Open()
if ($Reset) { $sp.RtsEnable = $true; Start-Sleep -Milliseconds 150; $sp.RtsEnable = $false }
$end = (Get-Date).AddSeconds($Seconds)
$w = New-Object System.IO.StreamWriter($Out, $false, (New-Object System.Text.UTF8Encoding $false))
try {
    while ((Get-Date) -lt $end) {
        $s = $sp.ReadExisting()
        if ($s) { $w.Write($s); $w.Flush(); Write-Host -NoNewline $s }
        Start-Sleep -Milliseconds 100
    }
} finally { $w.Close(); $sp.Close() }
