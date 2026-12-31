# Bands

**Its reason:** it answers "which band should I use now?": what others hear on each band, what your own radio hears, and a forecast.

**Frame.** The same as Broadcasts. The top bar and the frequency bar stay; the frequency bar is the same as on the main screen, with the band or the station's name at its left, never the app's. Below, on 800 x 480: a header line (y 138), a gap that can hold small column headings or a thin progress line (y 152 to 170), a list of seven rows of 30 px (y 172 to 387, 770 px wide), a status line (y 398), a second one when needed (then at y 389 and 411, under rows of 29; `maps/ui-parts.md` has the exact places), and the five buttons. List and header type is 10 px a character, status type 9 px, so one column of a sketch is 10 px. `[ ]` marks the chosen row, drawn with `sel_bg`, `sel_border` and `sel_text`. Colour roles are the theme's own names. Nothing is told by colour alone, so 1-bit works. Pressing a dimmed button shows the reason as a small message; the reasons are listed below.

**Two things to look at, Bands and Beacons, each as a list or a map.** **List** (button 1) chooses Bands or Beacons, **View** (button 2) List or Map: the same two buttons as in Logbook (owner, 31 December: "it should be list bands and list beacons, and then it should be view list and view map"). The beacons stay because "it's just quite interesting to see them, even if it's not necessarily super useful". Picture: `docs/images/bands.png`.

## Bands, as a list

```
+------------------------------------------------------------------------------+
| BANDS                                                          Best now: 40m |
|               Europe  You  Day  Night                Europe  You  Day  Night |
|..............................................................................|
|   160m ######   24    0    -    -       17m  #          1    0    Fair Poor  |
|   80m  #######  31   14    Poor Good    15m  ##         2    0    Fair Poor  |
|   60m  ####      9    4    Poor Good    12m             0    0    Poor Poor  |
|[  40m  ######## 68   22    Fair Good ]  10m  #          1    0    Poor Poor  |
|   30m  #####    14    6    Good Fair    6m              0    0    -    -     |
| > 20m  ####      7    2    Good Poor                                         |
|  Night here. K 3, unsettled. Sunspots 95.                                    |
|..............................................................................|
| 40m: Europe hears 68 stations, and you hear 22.  Data provided by HamQTH.com |
| Your radio checked the bands at 00:06.                Reverse Beacon Network |
+---------------+---------------+--------------+---------------+---------------+
|      List     |      View     |   Listen to  |  Check bands  |    Heard by   |
|     Bands     |      List     |      40m     |               |     Europe    |
+---------------+---------------+--------------+---------------+---------------+
```

Two columns of six, all 11 bands at once, lowest first, down the left and then the right. No scrolling. Rows of 29. The seventh row is a sentence about now.

| Column (in each half, 37 characters) | Starts, width | Side | Colour |
|---|---|---|---|
| ">" the band the radio is on | 0, 1 | left | `vfo_line` |
| Band | 2, 4 | left | `text` |
| Bar, how many others hear | 7, 8 | left | `accent` on `track` |
| Stations others hear. Heading: your continent, or "World" | 16, 3 | right | `text`; "999" at most |
| **You:** stations your radio hears | 21, 3 | right | `accent`; 0 `text_dim`; "-" not listened to `text_mute` |
| Forecast by day | 27, 4 | left | Good `ok`, Fair `warn`, Poor `err`, "-" `text_mute` |
| Forecast by night | 32, 5 | left | the same |

- **Others** counts different callsigns heard on the band in the last 30 minutes. The bar grows with the logarithm: a sliver at 1, full at 60.
- **You** counts different callsigns your radio has read on the band in the last hour, whichever app read them (Heard has them all). So it fills in by itself while you use FT8 or Morse, and Check bands fills in the rest. Not listened to in the last hour: "-". It works with no internet.
- **Forecast:** the one for now (day or night where you are) is drawn full, the other at half strength, and its heading is `text_head`. None for 160m and 6m, because its method covers 2 to 30 MHz, so "-".
- **Header right:** "Best now: 40m". The band where you hear the most, once at least half of them have been listened to; before that, the one where others hear the most. Empty when there's neither.
- **Sentence:** "Day here." or "Night here.", then the sun and the field: "K 3, unsettled. Sunspots 95.", and a flare when there is one: "Flare M2.1." (`warn`; from X `err`). Leave out K when it is over 6 hours old. Without a grid square leave out day or night. K in words: 0 to 2 quiet, 3 unsettled, 4 active, 5 and up storm (`warn` from 4, `err` from 5).

## Bands, as a map

Where the chosen band reaches. The same drawing as FT8's and Logbook's: 430 x 204 px at x 16, y 173, you in the middle.

- **Two marks, as on every map:** a filled dot (`accent`) is a station **You hear**, a ring (`text_mute`) one that **Europe hears** and you don't. One for each grid square, or each country when no square is known. Heard by both: filled.
- **Daylight** is a little lighter (`accent` at 13 %), and ends in a sharp edge one dot wide, never a soft one (decision 60). The sun is a small ring (`warn`).
- **Right side** from x 464, 24 px a line: the band (`sel_text`), "Europe hears 68", "You hear 22" (`accent`), "Farthest: 5,570 km" (the farthest one you hear), then what the marks mean, at y 290.
- **Zoom** is by itself, by FT8's rule. The outer ring goes from band to band.

## Beacons, as a list

```
+------------------------------------------------------------------------------+
| BEACONS   18, nearest first                          15m now: RR9O, 4 s left |
|                                                  20m   17m   15m   12m   10m |
|..............................................................................|
|[ * OH2B    Lohja, Finland            1,792 km    +24   +17     .            ]|
|  * CS3B    Madeira, Portugal         2,488 km    +31   +12     .             |
|  * 4X6TU   Tel Aviv, Israel          3,559 km     +9     .     .             |
|    VE8AT   Eureka, Canada            4,320 km      .     .                   |
|    RR9O    Novosibirsk, Russia       5,203 km      .     .     .             |
|  * 4U1UN   New York, UN              5,563 km    +14     .                   |
|    5Z4B    Nairobi, Kenya            6,818 km      .     .     .             |
|..............................................................................|
| OH2B, Lohja, Finland: heard on 20m down to 10 W, 6 min ago.    4 of 18 heard |
| Numbers: how far over the noise, in dB. A dot: listened for, not heard.      |
+---------------+---------------+--------------+---------------+---------------+
|      List     |      View     |   Listen to  |  Hear beacons |      Band     |
|    Beacons    |      List     |     OH2B     |       On      |  All in turn  |
+---------------+---------------+--------------+---------------+---------------+
```

| Column | Starts, width | Side | Colour |
|---|---|---|---|
| Dot: heard in the last 15 min | 0, 1 | left | `ok` |
| Callsign | 2, 6 | left | `text` |
| Place | 10, 24 | left | `text_dim` |
| Distance, km or miles as in Settings | 35, 9 | right | `text_dim` |
| 20m, 17m, 15m, 12m, 10m | 46, 52, 58, 64, 70; 5 each | right | see below |

A band cell says "+24" (dB over the noise: 20 and up `ok`, 10 and up `warn`, less `accent`), "." for listened to and not heard (`text_faint`), or nothing for not listened to yet. The beacon on air now on the band being heard has a box round its cell (`text_head`). Results older than 15 minutes fade to `text_mute`, and go after an hour.

The gap above the list has the band headings; a thin line under them fills over the 10 seconds of each turn (`accent`).

## Beacons, as a map

- **The 18 beacons:** a ring for each (`text_mute`), filled when heard in the last 15 minutes, in the colours of its best band. The one on air now has its callsign beside it.
- **The chosen one** has a box, its callsign and a dashed line to you along the shortest path, as in FT8. The outer ring goes from beacon to beacon, west to east, round from the last to the first.
- **Right side:** callsign, place, distance, then a line for each of the five bands: "20m   +24 dB" in the list's colours, "15m   not heard" (`text_dim`), or the band alone when it hasn't been listened to yet.
- **Status:** "Heard on 20m down to 10 W, 6 min ago." and "Filled: heard in the last 15 min. A ring: not heard.", right "4 of 18 heard". The header and the thin line are the list's.

**Zoom** is by itself, by FT8's rule: World, 8,000 km or 2,000 km, the nearest one with everything on it. With the beacons that's always World.

## Check bands

The radio listens for FT8 on each band in turn and counts who it hears.

- **How long:** two turns of 15 seconds on each of the 11 bands, so that both halves of every conversation are heard: 6 minutes in all. It starts at the next turn. The reading runs one band behind, so no band waits for it. The numbers come in one by one, and Heard gets them too, with their places.
- **On screen:** header right "Listening on 30m, 3 min left", a 3 px line under the header (y 146), the button lit with "Stop" under it, and the second status line "It goes back to 14.100 USB when it has finished, or when you press Stop."
- **The radio** is borrowed with sending blocked and the speaker quiet, and goes back to where it was at the end, on Stop, on closing the app, or if the service crashes. The first touch of the big knob, BAND, AM/FM, CW, SSB, A/B or the talk button only stops the check; the next one works as usual. What has been heard so far is kept.
- **It never starts by itself**, because it moves the radio.
- **Frequencies:** FT8's own list in `spec/digital-modes.md`. **The clock** must be right to a second.

## Hearing the beacons (service)

Take `src/beacons.c`, `src/sun.c`, `src/map_draw.c` and their test, `tools/propagation/prop_test.c`. The rules are in there: who is on where and when (every 10 seconds, always at the same time), the first half second of a turn left out, heard means 6 dB over the band's noise in at least four readings, and the weakest power from the strength. It listens in Morse mode with the filter the radio has for it, and the speaker stays on, so you hear them too.

The clock has to be right to a second. It's good enough when it has been set from the internet, GPS or a phone since the radio was switched on.

## The five buttons

| List | 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|
| Bands | **List** Bands | **View**: List, Map | **Listen to**, with the band | **Check bands**, then Stop | **Heard by**: Europe, World |
| Beacons | **List** Beacons | **View**: List, Map | **Listen to**, with the callsign | **Hear beacons**: Off, On | **Band**: All in turn, 20m, 17m, 15m, 12m, 10m |

- **Listen to, with a beacon:** the radio goes with that one through all five bands, 10 seconds on each: 50 seconds in every 3 minutes. In between it listens to the others, as Band says. It turns Hear beacons on by itself. The button is lit meanwhile and says "Listening to"; pressing it again ends it, and Hear beacons stays on.
- **Hear beacons** says when turned on: "The radio now listens to the beacons. Off brings your station back." It's off when you open the app. Sending is blocked and the first touch of a knob or band button only turns it off, as with Check bands. Only one of the two runs at a time: starting one ends the other.
- **Band:** All in turn stays 3 minutes (one round of 18) on each band, 15 minutes in all. A single band goes round and round.
- **Heard by** counts only stations heard by people on your continent, or by anyone. It shows your continent's name, from your grid square. World only, dimmed, with none: "Choose your town first, in Settings, System, Grid square." It never changes the You column. Bands and Activity each have their own setting.
- **Listen to** goes to the chosen band, just as the BAND buttons would, and the app stays open. 60m has no BAND button: it goes to where you were last on it, first time 5.3515 MHz USB. During a check it ends the check first.
- A press of the double knob does what button 3 does. The inner ring and hold do nothing.

## Status lines

| When | Left | Right |
|---|---|---|
| Usually | "40m: Europe hears 68 stations, and you hear 22.", "..., and you hear none.", or, not listened to, "40m: Europe hears 68 stations." With World: "Others hear 68 stations, ..." | "Data provided by HamQTH.com" |
| Second line, the first that's true | others hear 10 or more on this band, you've listened, and you hear none: "Others do hear this band. It may be your antenna." | "Reverse Beacon Network" (`text_mute`), under HamQTH's credit |
| | never checked today: "Check bands: what can you hear? It takes 6 minutes." | the same |
| | "Your radio checked the bands at 00:06." | the same |
| Beacons | "OH2B, Lohja, Finland: heard on 20m down to 10 W, 6 min ago." or "... not heard yet." or "... not listened for yet." Second line: "Numbers: how far over the noise, in dB. A dot: listened for, not heard." | "4 of 18 heard" |
| Bands, map | "A bright dot is a station you hear." and "The lighter part of the map is in daylight." | the same |

Times in this app are your own.

## Empty, waiting and error

| When | Words | Where |
|---|---|---|
| Fetching the first time | "Getting reports..." | status left; counts and bars blank |
| No internet, nothing fetched | "No internet, so only what you hear, and the forecast." | status left, `warn`; the others' column "-" |
| No internet, older data | "No internet. Reports from 09:10." | status left, `warn` |
| A site doesn't answer | "No answer from HamQTH. Trying again." When NOAA doesn't answer, nothing is said: the kept figures go on being used | status left, `warn` |
| Clock not set | Check bands is dimmed: "The clock isn't set, so FT8 can't be read. Settings, System, Clock." | message |
| No grid square | map centred on 0 degrees, no Farthest | |
| Check bands while transmitting | "Wait until the radio has finished sending." | message |
| Beacons, Hear beacons off and nothing heard | "Turn Hear beacons on to see which reach you. It takes 15 minutes." | status left |
| Beacons, clock not set | Hear beacons is dimmed: "The clock isn't set, so it can't tell the beacons apart." | message, and status left |
| Another app is listening by itself (Watch, Scanner) | "Watch is using the radio. Stop it first." | message |
| No sound for 5 s | "Check stopped: no sound from the radio." | status left, `err` |

There are no pop-ups that ask anything.

## Remembered

For good: List, View for each, Heard by, Band. On the card: the sun's figures with their times; what you hear is in Heard. Until you switch off: the last reports. What was heard of the beacons, too. Check bands and Hear beacons always start off.

## Data and actions

**Reports**, from the Activity service: `counts[]` for each band: `band` (text), `stations` (whole number), `span_min` (minutes really covered), `updated` (UTC seconds); `places[]` for the map: `band`, `lat`, `lon`, `stations`; `state` (`ok`, `no_internet`, `no_answer`, `getting`).

**Bands service**

| Field | Type | Unit, values |
|---|---|---|
| `day_here` | yes or no, empty with no grid square | |
| `forecast[]` | list | `band`, `day`, `night`: `good`, `fair`, `poor`, `none` |
| `k`, `sunspots`, `flux`, `flare` | numbers, text | flare as "M2.1", empty under M1 |
| `forecast_from`, `forecast_state` | UTC seconds, text | states as above |
| `you[]` | list | `band`, `stations`, `farthest_km`, `listened` (UTC seconds, 0 never), `places[]` {`lat`, `lon`} |
| `checking` | null, or a record | `band`, `number`, `of`, `left_s` |
| `cannot_check` | text | empty, `clock`, `transmitting`, `busy`, `no_sound` |

For the beacons: `listening` (yes or no), `cannot_listen`, `band_choice` (`all`, `20m` ... `10m`), `following` (callsign or empty), `now` {`hz`, `band`, `beacon`, `left_s`, `heard`}, `beacons[]` (18: `call`, `place`, `lat`, `lon`, `km`, and for each band `snr_db`, `when`, `power_w`).

On Look `state`. Listen: `open`, `close`, `check {on}`, `listen {on}`, `band {name}`, `follow {call}`. Going to a band is Radio's `band {name}`.

## The forecast (owner, 31 December: tables built in for offline use; the sun's figures fetched and kept)

**Worked out on the radio**, for your grid square, this month and this hour. Nothing about you is sent. Not the ready-made table of hamqsl.com, which is the same for the whole world and needs internet each time.

- **What with:** the program and tables chosen in `maps/best-air.md` (VOACAP or ITU-R P.533). The tables are part of the system.
- **From where to where:** from your grid square to the 18 beacons' places, which are spread over the world and already on the radio. With Heard by on your continent, only to places up to 4,000 km away. Your TX power, a simple wire antenna at both ends, SSB.
- **The word:** from how many of those places can be reached on at least half the days of the month. Where Good, Fair and Poor begin is set by the programmer from a table of a year, four places on earth and three levels of the sun, so that each word really comes up, and is written here.
- **Day and Night** are the hours of day and night where you are. Without a grid square: "Choose your town first, in Settings, System, Grid square." and "-" in both columns.
- **When:** when the app opens and the hour, place or power has changed. In a thread at low priority; the last result shows meanwhile.
- **When K is 5 or more,** the forecast is still for a normal day: the sentence says "K 5, storm: worse than forecast." in `err`.

**The sun's figures**, all from NOAA (`https://services.swpc.noaa.gov`), a US government service: no login, nothing sent. Tried on 31 December.

| File | What for | How long it's good |
|---|---|---|
| `json/solar-cycle/predicted-solar-cycle.json`, 17 kB | the sunspots the forecast counts with, month by month up to the end of 2030 | years. A copy is in the system for a radio that has never been online |
| `products/summary/10cm-flux.json` | flux | shown with its date |
| `products/noaa-planetary-k-index.json`, 4 kB | K | 6 hours |
| `json/goes/primary/xray-flares-latest.json` | a flare | 1 hour |

- **Fetched** when the app opens and the figures are over an hour old, then once an hour while it's open. **Once a day** when there's internet, also with the app closed, so that they are fresh when you go out: the first file once a month.
- **Kept on the card** in `/data/ox62/online`, each with the time it was fetched. A half or strange file never replaces a good one.
- The forecast counts with the predicted number for the month, not with today's sunspots: that is what the method was made for.

**It needs from others:** Radio: borrow with sending blocked, tune, transmitting, go to a band. Digital: its FT8 reader, for one frequency and two turns at a time, without opening Digital modes. Settings: grid square, units, clock state. Activity: counts and places. Logbook: Heard, by band and time.

## On the web page

On a computer the list and the map are side by side; on a phone View steps between them, and the bands are one column. Check bands works from there, as it only receives. MCP: `check_bands` and `check_beacons`, on VFO B; the same numbers.

## It never

Sends anything, sends your callsign or grid square anywhere, or moves the radio unless you press Check bands, Hear beacons or Listen to.

## From OpenX6X00

- **As it is:** the two columns of bands with bars, the busiest one named, the beacon schedule and scoring, the beacon table, Follow (as Listen to), the map with night and the grey line.
- **Refined:** the forecast is worked out on the radio for where you are, instead of fetched ready-made. Bands and Propagation are one app, so the forecast stands beside what people really report. Counts are stations, not a score. What your own radio hears has its own column.
- **Left out:** Test beacon (it transmits); "who heard you" (asking would send your callsign); noise and 6m sporadic E figures (few people can read them, and the reports show the opening); a Refresh button; and the login to the Reverse Beacon Network (HamQTH has the same reports without one).

## To prove on a real radio

That the signal meter follows a beacon's one-second dashes. How many stations two turns bring in on a quiet band, how fast the FT8 reader keeps up (counted, not yet clocked: `maps/best-ft8.md`), and that sending can be blocked for the microphone's own talk button (section 14 of the design).
