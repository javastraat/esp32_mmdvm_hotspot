#!/bin/zsh
# ESP32 MMDVM Hotspot
# Copyright (c) 2025-2026 PD2EMC and PD8JO
#
# Amateur Radio Non-Commercial License: free for licensed radio amateurs,
# no commercial use without the written consent of the authors.
# See LICENSE in the project root:
# https://github.com/javastraat/esp32_mmdvm_hotspot
#
# Makes quickguide.pdf (A4) from quickguide.md. Needs pandoc and Google Chrome (macOS).
# Run it again after every change in quickguide.md:   zsh tools/make_quickguide_pdf.sh
set -e
cd "${0:A:h}/.."
CHROME="/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"
TMP=$(mktemp -d)
cat > "$TMP/style.html" <<'CSS'
<style>
@page { size: A4; margin: 8mm 11mm; }
html { font-size: 8.3pt; }
body { font: 8.3pt/1.3 "Helvetica Neue", Helvetica, Arial, sans-serif; color: #14212b; margin: 0; max-width: none; padding: 0; }
header#title-block-header { display: none; }
h1 { font-size: 17pt; margin: 0 0 2pt; }
h2 { font-size: 11pt; color: #005f86; margin: 7pt 0 3pt; border-bottom: 1px solid #b9ccd6; padding-bottom: 1pt; break-after: avoid; }
#the-menu-hold-the-knob { break-before: page; }
thead, tbody { border: 0 !important; }
p, ol { margin: 2pt 0 3pt; } ol { padding-left: 14pt; } li { margin: 1pt 0; } li p { margin: 0; }
a { color: #005f86; text-decoration: none; }
code { font: 8pt Menlo, monospace; background: #eef3f6; padding: 0 2pt; border-radius: 2pt; }
table { width: 100%; border-collapse: collapse; margin: 3pt 0; display: table; border: 0 !important; }
th:first-child:nth-last-child(3) { width: 32%; } th:nth-child(2):nth-last-child(2) { width: 36%; }
th:first-child:nth-last-child(2) { width: 28%; }
tr { break-inside: avoid; }
th { text-align: left; background: #e6eff4; } th, td { padding: 1.3pt 4pt; border: 0; border-bottom: .5pt solid #d5e0e6; vertical-align: middle; }
td[width] { border: 0; text-align: center; vertical-align: top; padding: 1pt 3pt; width: 25%; line-height: 1.15; }
td[width] img { width: 100%; border-radius: 3pt; } td img { width: 58mm; vertical-align: middle; border-radius: 2pt; }
sub { vertical-align: baseline; font-size: 7.3pt; color: #435663; }
</style>
CSS
pandoc quickguide.md -f gfm -t html5 -s --metadata title="ESP32 MMDVM Hotspot: Quick Guide" --metadata lang=en -H "$TMP/style.html" -o "$TMP/guide.html"
sed -i '' "s#src=\"images/#src=\"file://$PWD/images/#g" "$TMP/guide.html"
sed -i '' -E "s#href=\"([a-z-]+\.(md|pdf))\"#href=\"https://github.com/javastraat/esp32_mmdvm_hotspot/blob/main/\1\"#g" "$TMP/guide.html"
"$CHROME" --headless=new --disable-gpu --no-first-run --user-data-dir="$TMP/chrome" --allow-file-access-from-files --no-pdf-header-footer --print-to-pdf="$PWD/quickguide.pdf" "file://$TMP/guide.html" 2>/dev/null
rm -rf "$TMP"
echo "quickguide.pdf: $(( $(stat -f %z quickguide.pdf) / 1024 )) KB (it should be 2 pages)"
