# Drive the board over serial and capture its output: reset, then send each step's text after a delay.
# Steps: "text@seconds" = wait <seconds>, then send <text>. Example (hwtest screens):
#   .\tools\serial_run.ps1 -Steps 'c@12','d@25','a@25' -Tail 20 -Out logs\run.log
param(
    [string]$Port = 'COM8',
    [int]$Baud = 115200,
    [string[]]$Steps = @(),
    [int]$TailSeconds = 20,          # keep logging after the last step
    [string]$Out = (Join-Path $PSScriptRoot '..\logs\run.log'),
    [switch]$NoReset,
    [switch]$Lines                   # append a newline to each step (firmware/soundboard line commands)
)
$dir = Split-Path $Out -Parent
if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Force $dir | Out-Null }
$sp = New-Object System.IO.Ports.SerialPort $Port, $Baud
$sp.Encoding = [System.Text.Encoding]::UTF8   # default is ASCII: umlauts would become "?"
$sp.DtrEnable = $false; $sp.RtsEnable = $false
$sp.Open()
$w = New-Object System.IO.StreamWriter($Out, $false, (New-Object System.Text.UTF8Encoding $false))
function Read-For([double]$sec) {
    $end = (Get-Date).AddSeconds($sec)
    while ((Get-Date) -lt $end) {
        $s = $sp.ReadExisting()
        if ($s) { $w.Write($s); $w.Flush() }
        Start-Sleep -Milliseconds 100
    }
}
try {
    if (-not $NoReset) { $sp.RtsEnable = $true; Start-Sleep -Milliseconds 150; $sp.RtsEnable = $false }
    foreach ($st in $Steps) {
        $txt, $sec = $st -split '@', 2
        Read-For ([double]$sec)
        if ($Lines) { $sp.Write($txt + "`n") } else { $sp.Write($txt) }
        $w.WriteLine("`n>>> sent '$txt'"); $w.Flush()
    }
    Read-For $TailSeconds
} finally { $w.Close(); $sp.Close() }
Write-Output "log: $Out"
