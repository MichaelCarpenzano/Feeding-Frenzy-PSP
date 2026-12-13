#!/usr/bin/env bash
# Optional source-art refresh with librsvg. The offline builder uses the PNG.
set -euo pipefail
cd "$(dirname "$0")"

# Inline the model in the guide's 480x272 coordinate system. An external
# <image> can be rasterized at the model's physical DPI before scaling.
drawing=$(awk '
  /<image xlink:href="psp-2000.svg"/ {
    while ((getline line < "psp-2000.svg") > 0) {
      if (line ~ /<defs>/) model = 1
      if (model && line !~ /<\/svg>/) print line
    }
    next
  }
  { print }
  END { if (!model) exit 1 }
' handheld.svg)
rsvg-convert -o "${1:-handheld.png}" <<<"$drawing"
