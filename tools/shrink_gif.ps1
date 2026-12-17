# Shrink animated GIFs to the exact button sizes of the animated grids (ADR-025, ADR-029, ADR-030),
# so the board neither scales nor decodes big frames.
#   4x3 190x149 -> images\NNNN_name.gif        (largest variant = pairing file, ADR-005)
#   5x3 150x149 -> images\gif\150x149\NNNN_name.gif
#   6x4 124x110 -> images\gif\124x110\NNNN_name.gif
#   3x2: no GIF animation (ADR-030), so no 256x228 variant
# Scales to cover the box (lanczos), center-crops, builds an optimized palette per GIF; frame timing is kept.
# No transparency: ffmpeg's default "transdiff" marks unchanged pixels transparent with a green key colour,
# which LVGL's RGB565 GIF path draws as green -> palettegen reserve_transparent=0 and -gifflags -transdiff.
# dither=none keeps unchanged areas byte-identical between frames -> much smaller files without transparency.
# Originals are never overwritten: GIFs in $ImagesDir that are not yet in $BackupDir are copied there first
# (so drop new originals into $ImagesDir and re-run); all sizes are always made from the backup copy.
# Requires ffmpeg (portable build in E:\AI\Tools\ffmpeg, or in PATH).
param(
  [string]$ImagesDir = "$PSScriptRoot\..\SD\images",
  [string]$BackupDir = "$PSScriptRoot\..\referenz\GIF_orig",
  [string[]]$Sizes   = @('190x149', '150x149', '124x110'),  # first = written to $ImagesDir
  [string]$Ffmpeg    = 'E:\AI\Tools\ffmpeg\bin\ffmpeg.exe'
)
if (-not (Test-Path $Ffmpeg)) {
  $cmd = Get-Command ffmpeg -ErrorAction SilentlyContinue
  if (-not $cmd) { throw "ffmpeg not found ($Ffmpeg or PATH)" }
  $Ffmpeg = $cmd.Source
}
New-Item -ItemType Directory -Force $BackupDir | Out-Null

# 1. back up originals that are new in images\ (a file already in the backup is never replaced)
foreach ($g in Get-ChildItem $ImagesDir -Filter *.gif -File) {
  $orig = Join-Path $BackupDir $g.Name
  if (-not (Test-Path $orig)) { Copy-Item $g.FullName $orig; "backed up $($g.Name)" }
}

# 2. make every size from the backup copies
$total = @{}
foreach ($o in Get-ChildItem $BackupDir -Filter *.gif -File) {
  $line = '{0,-36} orig {1,6:N0} KB' -f $o.Name, ($o.Length / 1KB)
  for ($k = 0; $k -lt $Sizes.Count; $k++) {
    $w, $h = $Sizes[$k] -split 'x'
    $dir = if ($k -eq 0) { $ImagesDir } else { Join-Path $ImagesDir "gif\$($Sizes[$k])" }
    New-Item -ItemType Directory -Force $dir | Out-Null
    $vf = "scale=${w}:${h}:force_original_aspect_ratio=increase:flags=lanczos,crop=${w}:${h}," +
          "split[a][b];[a]palettegen=stats_mode=diff:reserve_transparent=0[p];[b][p]paletteuse=dither=none:diff_mode=rectangle"
    $out = Join-Path $dir $o.Name
    $tmp = Join-Path $dir ($o.BaseName + '.tmp.gif')
    & $Ffmpeg -hide_banner -loglevel error -y -i $o.FullName -filter_complex $vf -gifflags -transdiff -loop 0 $tmp
    if ($LASTEXITCODE -ne 0) { Write-Warning "ffmpeg failed: $($o.Name) $($Sizes[$k])"; Remove-Item $tmp -ErrorAction SilentlyContinue; continue }
    Move-Item $tmp $out -Force
    $kb = (Get-Item $out).Length / 1KB
    $total[$Sizes[$k]] += $kb
    $line += ' | {0} {1,5:N0} KB' -f $Sizes[$k], $kb
  }
  $line
}
'total: ' + (($Sizes | ForEach-Object { '{0} {1:N1} MB' -f $_, ($total[$_] / 1KB) }) -join ' | ')
