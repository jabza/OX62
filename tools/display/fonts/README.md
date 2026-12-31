# Fonts for the screen

`sh convert.sh` makes `src/display/fonts` again. `src/display/theme.cpp` says which size is used for what.

| File | Used for | Licence |
|---|---|---|
| ShareTechMono-Regular.ttf | Matrix: everything | OFL 1.1, the name "Share" is reserved |
| Ubuntu-Regular.ttf, Ubuntu-Bold.ttf | Xiegu: words, buttons, tags | Ubuntu Font Licence 1.0 |
| UbuntuMono-Bold.ttf | Xiegu: clock, callsign, grid square, Morse on the main screen | Ubuntu Font Licence 1.0 |
| Michroma-Regular.ttf | Xiegu: the frequency, as on the radio's own program | OFL 1.1 |
| ter-u12b to ter-u32b.bdf | 1-bit: everything. From Terminus Font 4.49.1 | OFL 1.1, the name "Terminus Font" is reserved |
| FontAwesome5-Solid+Brands+Regular.woff | the six small icons and the bolt. From LVGL 9.6.1 | OFL 1.1 |
| `ox_rain_20.c` in `src/display/fonts` | the falling letters. From Noto Sans CJK, already converted in OpenX6X00 | OFL 1.1 |
| bdf2lvgl.py | converts the 1-bit font. From OpenX6X00 | LGPL 2.1 or later |

- Every font has its licence file here. They are installed with Display, and the About page names them.
- A converted font is a changed copy. So Terminus is called `ox_1bit`, and the Ubuntu ones are named "Ubuntu derivative OX62" and "Ubuntu Mono derivative OX62" wherever fonts are listed.
- Letters: plain, Latin-1 (needed by the station and town lists; it has the × and °), "…" and €. Sizes that only show numbers have digits, dot, colon and minus.
- Later languages: Share Tech Mono has no Polish, Czech, Romanian, Hungarian, Turkish, Greek or Cyrillic letters. Ubuntu Mono, two sizes larger, has the same width and height and can stand in through LVGL's `fallback`. Ubuntu and Terminus have them all.
