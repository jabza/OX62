# Antenna check

**Its reason:** it helps you set up an antenna and find faults. It sends a weak signal across the band and shows where the antenna works best. It is good at finding the best spot, but isn't an exact measurement.

**Why it says Good, Fair and Poor, not SWR numbers.** At 1 watt the X6200's meter reads low. OpenX6X00 checked one against an analyser: an SWR of 4 read 2.2 to 2.5, 2.1 read 1.3, and anything under about 1.5 read 1.0. A number on the screen would make a bad antenna look fine. So the graph is in words, set by what a reading really means:

| Word | The radio reads | Really about | Colour |
|---|---|---|---|
| Good | up to 1.3 | up to 2 | `ok` |
| Fair | 1.3 to 2.2 | 2 to 4 | `warn` |
| Poor | over 2.2 | over 4 | `err` |

The two limits come from one radio. They are two constants in one place, to be checked on more.

**Frame.** The same as Broadcasts. The top bar and the frequency bar stay; the frequency bar is the same as on the main screen, with the band or the station's name at its left, never the app's. Below, on 800 x 480: a header line (y 138), a gap that can hold small column headings or a thin progress line (y 152 to 170), a list of seven rows of 30 px (y 172 to 387, 770 px wide), a status line (y 398), a second one when needed (then at y 389 and 411, under rows of 29; `maps/ui-parts.md` has the exact places), and the five buttons. List and header type is 10 px a character, status type 9 px, so one column of a sketch is 10 px. `[ ]` marks the chosen row, drawn with `sel_bg`, `sel_border` and `sel_text`. Colour roles are the theme's own names. Nothing is told by colour alone, so 1-bit works. Pressing a dimmed button shows the reason as a small message; the reasons are listed below. Here the list is a graph in the same box, and the gap above it holds the frequencies.

## Screens

One band, swept:

```
+------------------------------------------------------------------------------+
| ANTENNA CHECK   20m, 14.000 to 14.350 MHz                    Swept 2 min ago |
|                   14.088            14.175            14.263                 |
|..............................................................................|
|       #####                              |                 ..............### |
|  Poor      ####                          |             ....          ####    |
|                ####                      |         ....          ####        |
|       ....---------#####-----------------|-----....---------#####----------- |
|  Fair     .....         #####            ......        #####                 |
|       ---------......--------######......|-------######--------------------- |
|  Good                ..............##############                            |
|..............................................................................|
| Best 14.180 MHz. Good from 14.128 to 14.232 MHz.                 Kept 12 May |
| Works well in part of the band.                                              |
+---------------+---------------+--------------+---------------+---------------+
|     Start     |      Show     |    Repeat    |    Compare    |      Keep     |
|   about 1 W   |    One band   |     Off      |      Kept     |   This sweep  |
+---------------+---------------+--------------+---------------+---------------+
```

Sending:

```
+------------------------------------------------------------------------------+
| ANTENNA CHECK   20m, 14.000 to 14.350 MHz                 SENDING 14.126 MHz |
|                   14.088            14.175            14.263                 |
|..............................................................................|
|       #####                    |                           ................. |
|  Poor      ####                |                       ....                  |
|                ####            |                   ....                      |
|       ....---------#####-------|---------------....------------------------- |
|  Fair     .....         #####  |         ......                              |
|       ---------......--------##|---......----------------------------------- |
|  Good                ..............                                          |
|..............................................................................|
| Sending a weak signal, about 1 watt.                         about 40 s left |
+---------------+---------------+--------------+---------------+---------------+
|      Stop     |      Show     |    Repeat    |    Compare    |      Keep     |
|               |    One band   |     Off      |   Last sweep  |               |
+---------------+---------------+--------------+---------------+---------------+
```

All bands:

```
+------------------------------------------------------------------------------+
| ANTENNA CHECK   All bands                                    Swept 5 min ago |
|                                                                              |
|..............................................................................|
|  160m   80m    60m    40m    30m  [ 20m  ] 17m    15m    12m    10m     6m   |
| ###### #                          [      ]              ######               |
|        ##                         [      ]######                             |
|          #    ###### #    # ######[      ]                     #             |
|           #           #  #        [#    #]       ###             ##          |
|            ##          ##         [ #### ]          ###            ##        |
|  Poor   Good   Fair   Good   Fair [ Good ] Poor   Good   Poor   Good    -    |
|..............................................................................|
| 20m: best 14.180 MHz, good for 104 kHz.                                      |
+---------------+---------------+--------------+---------------+---------------+
|     Start     |      Show     |     Open     |    Compare    |      Keep     |
|   about 1 W   |   All bands   |      20m     |   Last sweep  |   This sweep  |
+---------------+---------------+--------------+---------------+---------------+
```

First time:

```
+------------------------------------------------------------------------------+
| ANTENNA CHECK   20m, 14.000 to 14.350 MHz                                    |
|                   14.088            14.175            14.263                 |
|..............................................................................|
|                                                                              |
|                                                                              |
|                    Plug the antenna in, then press Start.                    |
|            It sends a weak signal, about 1 watt, across the band.            |
|                           It takes about a minute.                           |
|                                                                              |
|                                                                              |
|..............................................................................|
| Nothing swept yet                                                            |
+---------------+---------------+--------------+---------------+---------------+
|     Start     |      Show     |    Repeat    |    Compare    |      Keep     |
|   about 1 W   |    One band   |     Off      |   Last sweep  |               |
+---------------+---------------+--------------+---------------+---------------+
```

**The graph.** Across: the part swept, with the frequency written at each quarter (`text_dim`) over a thin upright line (`line`). Up: readings from 1.0 at the bottom to 4.0 at the top, evenly spaced, anything higher drawn at the top. Lines at 1.3 and 2.2, with Good, Fair and Poor between them in the first 4 characters (`text_dim`).

| Drawn | How | Colour |
|---|---|---|
| Good zone | faint fill | `ok` |
| Poor zone | faint fill; dotted in 1-bit | `err` |
| This sweep | line 4 px, `#` above | `ok`, `warn` or `err` by its zone |
| The one compared with | line 3 px, `.` above; dashed in 1-bit | `text_mute` |
| Marker | upright line 1 px | `text_head` |
| Where you're tuned, when it's in view | upright line 3 px | `vfo_line` |
| A gap with no reading | no line | |

The line is drawn through the mean of each reading and its two neighbours; All bands draws the readings as they are. The best spot is the lowest point of the drawn line; if the bottom is flat (within 0.05), its middle.

**All bands** is a column for each ham band from 1.8 to 50 MHz, 70 px wide with room for 11: its name, its curve, and one word for its best spot (Good, Fair, Poor, or "-" with no reading), in the curve's colours. The chosen one has a `sel_border` box.

## The five buttons

| | 1 | 2 Show | 3 Repeat | 4 Compare | 5 Keep |
|---|---|---|---|---|---|
| Ready | **Start**, about 1 W | One band, All bands | Off, On | Last sweep, Kept, Off | This sweep |
| Sending | **Stop** (`tx`) | dimmed | works | works | dimmed |
| All bands | the same | the same | **Open**, the chosen band, instead of Repeat: it always sweeps once. Dimmed while sending | the same | keeps every band swept |

- **Start** sends straight away. It never starts by itself, and opening the app sends nothing.
- **Repeat** sweeps again and again until Stop, so you can trim the antenna and watch the web page on your phone. Off sweeps once.
- **Compare** draws an earlier sweep behind this one: the one before it, or the one you kept.
- **Keep** saves this sweep as the one to compare with later, one for each band. Keep one while the antenna is good, and a fault will show against it. Dimmed until there's a whole sweep. Message: "Kept for 20m."

## Knobs and other buttons

| | One band | All bands |
|---|---|---|
| **Outer ring** | moves the marker one reading, and the status line shows that spot | chooses a band |
| **Inner ring** | how much is swept: Whole band, 500, 200, 100, 50, 20 kHz, only those narrower than the band. Narrower ones are around where you're tuned, moved inwards at a band edge | nothing |
| **Press** | tunes the radio to the marker | **Open**: goes to that band, as the BAND buttons do, and shows One band |

- After a whole sweep the marker jumps to the best spot, so a press takes you there.
- **One band** is the band the radio is on. The **big knob** and **BAND** tune and change it as always, and the graph follows, with that band's last sweep.
- **While it's sending** the outer ring still works and the inner ring waits. The big knob, BAND and the buttons on top do nothing, so nothing moves under the signal. Stop, APP, GEN, the talk button, the Morse key or turning RX only on (from the web page too) end it at once; press the talk button again to talk.
- **Hold** does nothing.

## The sweep (service)

- **What it sends:** a plain carrier in FM, made the way the digital modes key the radio, so the microphones are out. Not the radio chip's own sweep: on some X6200s that reads 1.0 everywhere (OpenX6X00's finding).
- **Power:** 1 watt, fixed, or less if Power limits is set lower.
- **Each reading:** move, wait at least 850 ms and until the power has stopped rising for 300 ms, then take the mean of three. No power for 3 s gives no reading there. Take `src/swrscan_reading.h` and its test.
- **How many:** One band 50, All bands 16 in each band, evenly spaced from edge to edge. At about 1.1 s each that's 1 minute, and 3 and a half for all 11 bands. The time left comes from the readings so far.
- **Between bands** the signal stops, waits 400 ms, and starts again, so the filters never switch while it's sending.
- **Edges** come from the band plan for where you are, and never go past what TX allowed lets you send. With TX allowed on Anywhere and outside a ham band, One band is 500 kHz or less around where you're tuned, and the signal stops between readings.
- **It steps over** the beacons, the WSPR frequencies, and the distress, rescue, time signal and radio astronomy frequencies: the two lists in `src/swrscan_window.c` (`quiet`, `safety`).
- **The antenna tuner (ATU)** is switched off for the sweep, so you see the antenna itself, then put back.
- A sweep that was stopped is thrown away, and the one before stays.

## Status lines

First line, in One band: "Best 14.180 MHz. Good from 14.128 to 14.232 MHz." or, with nothing good, "Best 14.180 MHz." While you move the marker: "14.120 MHz: Fair". Right: "Kept 12 May" when that's what is being compared, otherwise empty. All bands: "20m: best 14.180 MHz, good for 104 kHz." Sending: "Sending a weak signal, about 1 watt." (`tx`), right "about 40 s left", and in All bands "20m, 6 of 11, about 2 min left".

Header right: "Swept just now", "Swept 5 min ago", "Swept 12 May"; while sending "SENDING 14.126 MHz" (`tx`).

Second line, One band only, the first that fits (`text`):

| When | Words |
|---|---|
| Lowest reads 3 or more | "No match anywhere. Check the antenna and cable are plugged in." (`warn`) |
| Best spot is at the bottom edge and isn't Good | "The best spot is below this band. The antenna may be too long." |
| Best spot is at the top edge and isn't Good | "The best spot is above this band. The antenna may be too short." |
| Best spot is Poor | "Poor here. Check the antenna, or try the tuner (ATU)." (`warn`) |
| Best spot is Fair | "Usable. The tuner (ATU) may help." |
| Good across the whole band | "Works well across the whole band." |
| Otherwise | "Works well in part of the band." |

At the edge means the first or last two readings; these two lines are for Whole band only.

## Empty, waiting and error

| When | Words | Where |
|---|---|---|
| Nothing swept on this band | "Plug the antenna in, then press Start." and the two lines in the sketch | middle of the graph |
| RX only is on; Start dimmed | "RX only is on, so nothing can be sent." | status line, `warn` |
| Outside the ham bands with TX allowed on Ham bands; Start dimmed | "You can't send here. Go to a ham band, or show All bands." | status line, `warn` |
| FM radio or airband; Start dimmed | "The radio only receives here. Go to a ham band, or show All bands." | status line, `warn` |
| Start while transmitting or tuning | "Wait until the radio has finished sending." | message |
| No power for 3 s, One band | "Stopped: no signal went out at 14.035 MHz." (All bands leaves a gap and goes on) | status line, `err` |
| No readings from the radio for 3 s | "Stopped: the radio chip isn't answering." | status line, `err` |
| The service restarted | "Antenna check stopped and has restarted." | message |

There is no "are you sure": Start is the button that sends, and the first screen says so.

## Remembered

For good: Show, width, Repeat, Compare, and for each band its last sweep and the kept one.

## What it borrows

Only while it sends: frequency, mode, filter, power and the ATU, from the Radio service. All go back when the sweep ends, for any reason. If the Antenna check service stops answering, the Radio service stops the signal within 3 seconds and puts everything back. Tuning by the big knob, BAND or a press is yours and stays.

## Data and actions

**Antenna check service**

| Field | Type | Unit, values |
|---|---|---|
| `show` | text | `one_band`, `all_bands` |
| `band`, `from_hz`, `to_hz` | text, whole numbers | what One band covers now, Hz |
| `width_hz`, `widths_hz[]` | whole numbers | Hz, 0 is the whole band |
| `repeat`, `compare` | yes or no; text | `last`, `kept`, `off` |
| `sending` | yes or no | |
| `sending_hz`, `sending_band`, `left_s` | whole number, text, whole number | Hz, band name, seconds |
| `cannot_start` | text | empty, `rx_only`, `not_allowed`, `receive_only`, `transmitting` |
| `stopped_by` | text | empty, `you`, `no_power`, `no_readings` |
| `now`, `last{band}`, `kept{band}` | sweep | `swept` (UTC seconds), `watts`, `readings[]` of `hz` and `reading` (the meter as it reads, empty where not read) |
| `best_hz`, `best_word`, `good_from_hz`, `good_to_hz` | numbers, text | for each sweep; the word is `good`, `fair`, `poor` or `none` |
| `advice` | text | `none`, `no_match`, `too_long`, `too_short`, `poor`, `usable`, `good_all`, `good_part` |

| Door | Actions |
|---|---|
| Look | `state`, with the fields above |
| Change | `show {what}`, `width {hz}`, `repeat {on}`, `compare {with}`, `keep` |
| Send | `start`, `stop` |

Going to the marker or to a band is Radio's own `tune` and `band`.

**`start` is on the Send door, which MCP's user can't open,** so there's nothing for it to call. The web page can, by the same rule as everything else that sends: only with Transmit on, and while it's in control. Antenna check passes the asking user on to Radio's `start`, as Sound does, and Radio checks both.

**It needs from others:** Radio: borrow, send a carrier (Hz, watts), move it, stop it, readings while sending (SWR, watts), TX allowed, RX only, what the radio is doing, ATU off and back. Station names: the band plan's ham bands with their edges. Settings: keep and fetch sweeps.

## On the web page

The same graph and the same buttons, live while the radio sends. **Start** works like every button there that sends (DESIGN.md, "The web page"): with Transmit off it is dimmed, with Radio's own reason. **Stop** always works, because stopping sends nothing.

## It never

Starts by itself, or from MCP. Sends more than about 1 watt, or outside TX allowed. Tunes the ATU. Looks for birdies: that's the Birdies app, with the antenna unplugged.

## From OpenX6X00

- **As it is:** the sweep and its timing, the frequencies it steps over, the zones and their colours, the sweep before drawn faintly, All bands side by side with a closer look on a press, Start in the first place and the range next to it.
- **Refined:** a sweep runs once unless you ask it to repeat, as it is a transmission. Kept sweeps in place of files on the card, so you can compare without a computer. Advice in words. The tuner is taken out of the way. One band follows the radio, so there's no second way to choose a band. Words in place of SWR numbers that read low. All bands shows one word a band, not two numbers. Band edges follow where you are.
- **Left out:** 2 to 5 W (1 watt is enough to find the best spot) and Calibrate (needs a dummy load, and it corrects a perfect match, not the low readings), the Log scale (there are no numbers to spread out), Segment (the width does it), Quick (reads wrong on some radios), wide sweeps of 5 and 10 MHz.

## To prove on a real radio

The limits for Good and Poor, the time of a reading, that the ATU is really bypassed, and that the talk button and key end a sweep. Never tried on an X6200 by OX62.
