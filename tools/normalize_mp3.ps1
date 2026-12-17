# Re-encode v1 MP3s to one uniform format and rename them like their images.
# Requires ffmpeg (portable build in E:\AI\Tools\ffmpeg, or in PATH).
param(
  [string]$InDir  = "$PSScriptRoot\..\referenz\SD_v1\Sounds",
  [string]$OutDir = "$PSScriptRoot\..\SD\sounds",
  [int]$SampleRate = 44100,
  [int]$Channels = 1,          # board has a single speaker -> mono
  [string]$Bitrate = '128k',   # CBR
  [switch]$Loudnorm,           # optional EBU R128 loudness normalization
  [string]$Ffmpeg = 'E:\AI\Tools\ffmpeg\bin\ffmpeg.exe'   # portable build; falls back to PATH
)
. "$PSScriptRoot\names.ps1"
if (-not (Test-Path $Ffmpeg)) {
  $cmd = Get-Command ffmpeg -ErrorAction SilentlyContinue
  if (-not $cmd) { throw "ffmpeg not found ($Ffmpeg or PATH)" }
  $Ffmpeg = $cmd.Source
}
New-Item -ItemType Directory -Force $OutDir | Out-Null

foreach ($num in $Names.Keys) {
  # case-insensitive match (v1 has 0004.MP3)
  $src = Get-ChildItem $InDir | Where-Object { $_.BaseName -eq $num -and $_.Extension -ieq '.mp3' } | Select-Object -First 1
  if (-not $src) { Write-Warning "missing: $num"; continue }
  $dst = Join-Path $OutDir ("{0}_{1}.mp3" -f $num, $Names[$num])
  $af = @(); if ($Loudnorm) { $af = @('-af', 'loudnorm=I=-16:TP=-1.5:LRA=11') }
  # -map 0:a drops embedded cover art, -map_metadata -1 strips tags, -id3v2_version 0 writes no ID3 header
  & $Ffmpeg -hide_banner -loglevel error -y -i $src.FullName -map 0:a -map_metadata -1 @af `
    -ar $SampleRate -ac $Channels -c:a libmp3lame -b:a $Bitrate -id3v2_version 0 -write_xing 0 $dst
  if ($LASTEXITCODE -ne 0) { Write-Warning "ffmpeg failed: $($src.Name)" }
}
Get-ChildItem $OutDir | Select-Object Name, Length
