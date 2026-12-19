#!/usr/bin/env bash
# Only write generated files to a new directory. Review before copying to icons/.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p bin
out=$(mktemp -d bin/art.XXXXXXXX)
echo "Output: $out"
sizes=(16 20 24 28 32 40 48 64 256)
for theme in Light Dark; do
    mkdir -p "$out/icons/${theme,,}"
    for level in 000 025 050 075 100; do
        for size in "${sizes[@]}"; do
            printf 'file-open:SVG/%s/%s.svg;export-width:%s;export-filename:%s/%s%s-%s.png;export-do;file-close\n' \
                "$theme" "$level" "$size" "$out" "$theme" "$level" "$size"
        done
    done
done | inkscape --shell > "$out/inkscape.log"
for theme in Light Dark; do
    bg='#ded8e8'; fg='#19191c'
    if [[ $theme == Dark ]]; then bg='#202127'; fg=white; fi
    for level in 000 025 050 075 100; do
        ico="$out/icons/${theme,,}/$level.ico"
        frames=()
        for size in "${sizes[@]}"; do frames+=("$out/$theme$level-$size.png"); done
        convert "${frames[@]}" "$ico"
        [[ $(identify -format '%w ' "$ico") == "${sizes[*]} " ]]
        convert -size 104x150 xc:"$bg" "$ico[7]" -geometry +20+16 -composite \
            "$ico[0]" -geometry +44+94 -composite -font DejaVu-Sans -pointsize 13 \
            -fill "$fg" -gravity South -annotate +0+12 "$((10#$level))%" "$out/c$theme$level.png"
    done
    convert "$out"/c"$theme"???.png +append "$out/row$theme.png"
done
convert "$out"/row{Light,Dark}.png -append "$out/preview.png"
echo 'PASS: 10 ICO files, 9 sizes each'
