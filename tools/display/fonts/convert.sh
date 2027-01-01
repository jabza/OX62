#!/bin/sh
# Makes src/display/fonts again: sh tools/display/fonts/convert.sh
# Needs lv_font_conv 1.5.3 (npm) in PATH, and python3.
set -e
here=$(cd "$(dirname "$0")" && pwd)
out=$here/../../../src/display/fonts
words=0x20-0x7e,0xa0-0xff,0x2026,0x20ac # the station and town lists are Latin-1; 0x2026 ends a name that is cut; € is on the keyboard
digits=0x20,0x2d,0x2e,0x30-0x3a  # sizes that only ever show a frequency or a time

smooth() { # NAME FILE LETTERS SIZE...
	name=$1 file=$2 letters=$3
	shift 3
	for size; do
		lv_font_conv --bpp 4 --no-compress --size "$size" --font "$here/$file" --range "$letters" --format lvgl \
			--lv-font-name "ox_${name}_$size" -o "$out/ox_${name}_$size.c"
		sed -i '/^ \* Opts: /d' "$out/ox_${name}_$size.c" # it holds the path on this computer
	done
}
smooth matrix ShareTechMono-Regular.ttf $words 12 14 16 18 20 22 24 32
smooth matrix ShareTechMono-Regular.ttf $digits 34 42
smooth xiegu Ubuntu-Regular.ttf $words 12 14 15 18 20 24 32
smooth xiegu_bold Ubuntu-Bold.ttf $words 12 15 20
smooth xiegu_mono UbuntuMono-Bold.ttf $words 22
smooth xiegu_mono UbuntuMono-Bold.ttf $digits 20 36
smooth xiegu_freq Michroma-Regular.ttf $digits 21 28
# The small icons: music, keyboard, the plug of a cable, Wi-Fi, Bluetooth, MCP and GPS. Then the bolt in the battery.
smooth symbols FontAwesome5-Solid+Brands+Regular.woff 0xf001,0xf11c,0xf1e6,0xf1eb,0xf293,0xf544,0xf7c0 22
smooth symbols FontAwesome5-Solid+Brands+Regular.woff 0xf0e7 16

dots() { # SIZE FILE LETTERS [OPTION]...
	size=$1 file=$2 letters=$3
	shift 3
	python3 -I "$here/bdf2lvgl.py" "$here/$file" "ox_1bit_$size" "$out/ox_1bit_$size.c" --range "$letters" "$@" --licence \
		"From Terminus Font 4.49.1, (C) 2020 Dimitar Toshkov Zhekov. Changed, so not named Terminus Font."
}
for size in 12 14 16 20 22 28 32; do dots $size ter-u${size}b.bdf $words; done
dots 44 ter-u22b.bdf $digits --scale 2
