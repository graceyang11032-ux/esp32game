$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$root = Split-Path -Parent $PSScriptRoot
$inputs = @((Join-Path $root 'GameConsole\BluffModule.h'), (Join-Path $root 'GameConsole\GameConsole.ino'))
$text = ($inputs | ForEach-Object { Get-Content -Raw -Encoding UTF8 -LiteralPath $_ }) -join "`n"
$chars = @([regex]::Matches($text, '[\u4e00-\u9fff\uff01-\uff5e]') | ForEach-Object { [int][char]$_.Value } | Sort-Object -Unique)
$font = [System.Drawing.Font]::new('Microsoft JhengHei', 14, [System.Drawing.FontStyle]::Regular, [System.Drawing.GraphicsUnit]::Pixel)
$bitmap = [System.Drawing.Bitmap]::new(16, 16, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
$graphics = [System.Drawing.Graphics]::FromImage($bitmap)
$graphics.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::SingleBitPerPixelGridFit
$graphics.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::None
$format = [System.Drawing.StringFormat]::GenericTypographic
$entries = [System.Collections.Generic.List[string]]::new()
foreach ($code in $chars) {
  $graphics.Clear([System.Drawing.Color]::White)
  $graphics.DrawString([string][char]$code, $font, [System.Drawing.Brushes]::Black, [single]0, [single]-1, $format)
  $rows = [System.Collections.Generic.List[string]]::new()
  for ($y = 0; $y -lt 16; ++$y) {
    $bits = 0
    for ($x = 0; $x -lt 16; ++$x) {
      $pixel = $bitmap.GetPixel($x, $y)
      if ($pixel.R -lt 128) { $bits = $bits -bor (0x8000 -shr $x) }
    }
    $rows.Add(('0x{0:X4}' -f $bits))
  }
  $entries.Add(('  {{0x{0:X4}, {{{1}}}}}, // {2}' -f $code, ($rows -join ', '), [char]$code))
}
$graphics.Dispose(); $bitmap.Dispose(); $font.Dispose()
$header = @"
#pragma once
#include <Arduino.h>
// 16x16 monochrome subset generated locally from Microsoft JhengHei.
struct ChineseGlyph { uint16_t codepoint; uint16_t rows[16]; };
static const ChineseGlyph CHINESE_GLYPHS[] PROGMEM = {
$($entries -join "`r`n")
};
static constexpr size_t CHINESE_GLYPH_COUNT = sizeof(CHINESE_GLYPHS) / sizeof(CHINESE_GLYPHS[0]);
"@
Set-Content -LiteralPath (Join-Path $root 'GameConsole\ChineseGlyphs.h') -Value $header -Encoding UTF8
Write-Output "Generated $($chars.Count) glyphs"
