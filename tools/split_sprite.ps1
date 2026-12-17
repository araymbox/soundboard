# Split the v1 sprite sheet (7x4 cells, 240x240 each) into one PNG per tile.
param(
  [string]$Sprite = "$PSScriptRoot\..\referenz\SD_v1\Bilder\_bilders.png",
  [string]$OutDir = "$PSScriptRoot\..\SD\images",
  [int]$Cols = 7, [int]$Rows = 4
)
Add-Type -AssemblyName System.Drawing
. "$PSScriptRoot\names.ps1"
New-Item -ItemType Directory -Force $OutDir | Out-Null

$src = [System.Drawing.Bitmap]::FromFile((Resolve-Path $Sprite))
try {
  $cw = $src.Width / $Cols; $ch = $src.Height / $Rows
  if ($cw -ne [math]::Floor($cw) -or $ch -ne [math]::Floor($ch)) { throw "Sprite size $($src.Width)x$($src.Height) not divisible by grid" }
  $i = 0
  foreach ($num in $Names.Keys) {
    $r = [math]::Floor($i / $Cols); $c = $i % $Cols
    $rect = New-Object System.Drawing.Rectangle ([int]($c * $cw)), ([int]($r * $ch)), ([int]$cw), ([int]$ch)
    $tile = $src.Clone($rect, [System.Drawing.Imaging.PixelFormat]::Format24bppRgb)
    $out = Join-Path $OutDir ("{0}_{1}.png" -f $num, $Names[$num])
    $tile.Save($out, [System.Drawing.Imaging.ImageFormat]::Png); $tile.Dispose()
    $i++
  }
} finally { $src.Dispose() }
Get-ChildItem $OutDir | Select-Object Name, Length
