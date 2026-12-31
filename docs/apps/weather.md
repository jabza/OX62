# Weather

**Its reason:** a forecast from the internet, and weather off the air when there's no internet.

**Frame.** The same as Broadcasts. The top bar and the frequency bar stay; the frequency bar is the same as on the main screen, with the band or the station's name at its left, never the app's. Below, on 800 x 480: a header line (y 138), a gap that can hold small column headings or a thin progress line (y 152 to 170), a list of seven rows of 30 px (y 172 to 387, 770 px wide), a status line (y 398), a second one when needed (then at y 389 and 411, under rows of 29; `maps/ui-parts.md` has the exact places), and the five buttons. List and header type is 10 px a character, status type 9 px, so one column of a sketch is 10 px. `[ ]` marks the chosen row, drawn with `sel_bg`, `sel_border` and `sel_text`. Colour roles are the theme's own names. Nothing is told by colour alone, so 1-bit works. Pressing a dimmed button shows the reason as a small message; the reasons are listed below. In the sketches `*` is a filled dot, `o` a grey one, and words in ( ) in a tile are icons.

**Four views,** and button 1 steps through them: **Forecast**, **Charts** (WeFax), **Ship warnings** (NavTex), **Volmet**. Forecast needs the internet. The other three need only the radio. Everything off the air is in UTC; the forecast is in local time.

## Forecast

```
+------------------------------------------------------------------------------+
| WEATHER   Forecast for London                                      4 min old |
|                            Wind             Gusts           Humidity         |
|..............................................................................|
|   (rain)     11°           SW 31 km/h       52 km/h         84 %             |
|   Light rain               Rain today       Cloud           Pressure         |
|   Feels like 8°            85 %, 6.4 mm     100 %           1008 hPa         |
|   High 12°, low 6°         UV  1, low       Sun 08:06-16:01 Visibility 14 km |
|  [   Now    ]   Today       Fri 1       Sat 2       Sun 3       Mon 4        |
|  [  (rain)  ]   (rain)      (wind)     (cloud)      (sun)       (rain)       |
|  [   11°    ]  12°  6°     10°  4°      7°  1°      6° -2°      9°  3°       |
|..............................................................................|
| Gusts up to 70 km/h on Friday. From the forecast, not an official warning.   |
|                                               Weather data by Open-Meteo.com |
+---------------+---------------+--------------+---------------+---------------+
|      View     |               |              |               |     Update    |
|    Forecast   |               |              |               |               |
+---------------+---------------+--------------+---------------+---------------+
```

- **Top** (y 152 to 290): what the chosen tile is about. Left: icon 60 px, temperature 56 px (`text_value`), the sky in words and "Feels like" (`text`), high and low (`text_dim`). Right: nine small tiles, 3 x 3, each a label (small, `text_dim`) over a value (`text`).
- **Bottom** (y 298 to 387): six tiles, 125 px wide: name, icon, temperature. Now shows one temperature, a day its high (`text`) and low (`text_dim`).

| Small tile | Now | A day |
|---|---|---|
| Wind | from where, how strong: "SW 31 km/h" | the strongest, and mostly from where |
| Gusts | "52 km/h" | the strongest |
| Humidity | "84 %" | empty |
| Rain today | chance and amount: "85 %, 6.4 mm" | the same, labelled Rain |
| Cloud | "100 %" | empty |
| Pressure | "1008 hPa" | empty |
| UV | "1, low": low, moderate from 3, high from 6, very high from 8, extreme from 11 | the highest |
| Sun | sunrise and sunset | the same |
| Visibility | "14 km" | empty |

A day's big number is its high, with "Low 6°" under it and no "Feels like". Imperial units: °F, mph, inches of rain, miles; pressure stays hPa.

- **Sky in words and icons:** the 28 weather codes of `src/dialog_meteo.c`, `wmo[]`, as they are. Nine icons cover them: sun, moon, sun and cloud, cloud, fog, drizzle, rain, snow, thunder.
- **Header:** the nearest town in the radio's own list, and how old the forecast is: "just now", "4 min old", "3 h old". Over 1 hour is `warn`.
- **First status line,** only when today or tomorrow, or later if nothing sooner, looks bad: the worst one, `warn`, from the higher limit `err`. "Gusts up to 70 km/h on Friday." "50 mm of rain today." "Thunderstorms today. Unplug your antenna in time." "Up to 37° on Friday." "Down to -14° tomorrow." "Very strong sun today." Then always: "From the forecast, not an official warning." It never says that there are no warnings.

| Looks bad from | Higher limit |
|---|---|
| Gusts 65 km/h | 90 |
| Rain 50 mm in a day | 100 |
| Thunderstorm (code 95) | with hail (96, 99) |
| High 36 °C | 40 |
| Low -12 °C | -20 |
| UV 11 | none |

## Charts

```
+------------------------------------------------------------------------------+
| WEATHER   Charts                                                   07:02 UTC |
|                                                                              |
|..............................................................................|
|[ * Analysis                1 h 20 min old ]   +----------------------------+ |
|  * Forecast 24 h           2 h 50 min old     | .--.   988   ,-'  1012     | |
|  * Forecast 36 to 48 h     2 h 38 min old     |(    `-._  ,-'    __,-.     | |
|  o Forecast 3 to 5 days          11 h old     | `.  L   )(   _.-'     `.   | |
|  * Sea and swell                now, 40 %     |   `---'  `--'   H  1031 )  | |
|  * Wind                           5 h old     | __,.--._     `-._   _,-'   | |
|    Rain and visibility       at 08:36 UTC     +----------------------------+ |
|..............................................................................|
| Surface analysis for 00 UTC, Northwood, received 05:42 UTC. Good.     1 of 4 |
| Receiving Sea and swell from Northwood on 4610 kHz                           |
+---------------+---------------+--------------+---------------+---------------+
|      View     |      Area     |     Open     |   Frequency   |    Receive    |
|     Charts    |     Europe    |              |      Auto     |       On      |
+---------------+---------------+--------------+---------------+---------------+
```

**The list:** one row for each kind of chart, in this order: Analysis, Forecast 24 h, Forecast 36 to 48 h, Forecast 3 to 5 days, Sea and swell, Wind, Significant weather, Rain and visibility, Ice, and Other charts when there are any.

| Column | Starts, width | Side | Colour |
|---|---|---|---|
| Dot: age of the newest copy. Filled up to 6 hours, half to 24, a ring when older | 0, 1 | left | `ok`, `warn`, `text_mute` |
| Kind | 2, 22 | left | `text`; without a chart `text_dim` |
| "1 h 20 min old"; "now, 40 %" while it comes in; without one "at 08:36 UTC" | 25, 15 | right | `text_dim`; "now" `ok` |

**The picture,** right, 300 x 215 px: the newest good chart of the chosen kind, or the one coming in, growing. Ink is `text` on the dark ground, so a white page doesn't dazzle at night; in 1-bit it's black on white. No chart yet: "No chart yet" and "Next at 08:36 UTC".

- **Status left:** what it shows, who sent it, when it came in, and how good it is: Good, Fair or Poor. **Right:** "1 of 4" when that kind has several charts, like areas or hours ahead.
- **Second line:** "Receiving Sea and swell from Northwood on 4610 kHz", or "Next: 07:24 UTC Analysis, Northwood, 4610 kHz", or with Receive off "Turn Receive on to get new charts."

Stations without a timetable in the radio (all but Europe) have a row for each chart instead: "31 Dec 07:24 UTC", newest first, and the second line says "Waiting for a chart from Boston on 9110 kHz".

**Open** shows the chart large:

```
+------------------------------------------------------------------------------+
| Surface analysis for 00 UTC, Northwood               05:42 UTC, good, 1 of 4 |
|                                                                              |
|..............................................................................|
|  +------------------------------------------------------------------------+  |
|  |   .---._     988       _,.--''''--.._          1012         _,-'       |  |
|  |  (      `-.   L     ,-'               `-.                ,-'           |  |
|  |   `-._     )      ,'      __..---..__     `.         _,-'     H        |  |
|  |       `---'      (     ,-'           `-.    )     ,-'       1031       |  |
|  |  __,..--..__      `._ (               ) _,-'    ,'                     |  |
|  +------------------------------------------------------------------------+  |
|..............................................................................|
| Outer ring: up and down. Inner ring: newer or older.                         |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|      Back     |               |     Zoom     |   Straighten  |               |
|               |               |     Wide     |               |               |
+---------------+---------------+--------------+---------------+---------------+
```

The picture has the whole middle, 770 x 235 px. Zoom steps **Whole**, **Wide** (as wide as the screen) and **Full size** (every dot).

- **Straighten** (dimmed while it comes in, "Wait until the whole chart is here."): the chart leans or is cut in the wrong place because the station's clock and the radio's differ. The button lights, the outer ring slides the chart sideways, the inner ring leans it. The status line says so while it's on: "Outer ring: sideways. Inner ring: tilt." and under it "Save keeps it for every chart from Northwood." Button 5 is then **Save** and button 1 Back leaves it as it was. Saved for that station, so its next charts come in straight. Good charts are straightened by themselves.

## Ship warnings

```
+------------------------------------------------------------------------------+
| WEATHER   Ship warnings                                            07:02 UTC |
|    UTC                                                                       |
|..............................................................................|
|[ * 06:54     Gale warning       Niton        THAMES DOVER WIGHT SOUTHWESTER ]|
|  * 06:41     Navigation         Niton        WZ 1234. ENGLAND, SOUTH COAST.  |
|    05:20     Forecast           Niton        INSHORE WATERS FORECAST TO 12 M |
|    03:12     Navigation         Oostende     WRECK MARKED BY BUOY IN POSITIO |
|    00:41     Rescue             Station K    VESSEL OVERDUE, SMALL CRAFT, WH |
|    Wed 20:30 Ice                Station H    ICE WARNING NORTHERN PART OF TH |
|                                                                              |
|..............................................................................|
| Niton, 518 kHz, Gale warning, number 23                               1 of 6 |
| Waiting for the next message on 518 kHz                                      |
+---------------+---------------+--------------+---------------+---------------+
|      View     |    Channel    |     Open     |               |    Receive    |
| Ship warnings |    518 kHz    |              |               |       On      |
+---------------+---------------+--------------+---------------+---------------+
```

| Column | Starts, width | Side | Colour |
|---|---|---|---|
| Dot: not opened yet | 0, 1 | left | `ok` |
| When, under the small heading "UTC" (`small`, `text_head`, as in Logbook); with the day when it isn't today | 2, 9 | left | `text_dim` |
| Kind | 12, 18 | left | `text`; Gale warning, Rescue and Ice `warn` |
| Station, or "Station K" when it isn't known | 31, 12 | left | `accent` |
| The first words | 44, 31 | left | `text` |

Newest first. **The second status line** with Receive off: "Turn Receive on to get new ones. 518 kHz is international, in English.", "... 490 kHz is often in the local language." or "... 4209.5 kHz is for the tropics."

**Open** shows the whole message:

```
+------------------------------------------------------------------------------+
| Gale warning, Niton                                        06:54 UTC, 1 of 6 |
|                                                                              |
|..............................................................................|
|  GALE WARNING THURSDAY 31 DECEMBER 0640 UTC                                  |
|  THAMES DOVER WIGHT                                                          |
|  SOUTHWESTERLY GALE FORCE 8 EXPECTED LATER.                                  |
|  PORTLAND PLYMOUTH                                                           |
|  SOUTHWESTERLY SEVERE GALE FORCE 9 EXPECTED _OON.                            |
|                                                                              |
|                                                                              |
|..............................................................................|
| One letter didn't come through and is shown as _.                            |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|      Back     |               |              |               |               |
|               |               |              |               |               |
+---------------+---------------+--------------+---------------+---------------+
```

**Kind** is the message's second letter: A and L Navigation, B Gale warning, C Ice, D Rescue, E Forecast, F Pilots, J, K, G and H Navigation aids, Z Nothing to report (not listed), the rest Other.

## Volmet

```
+------------------------------------------------------------------------------+
| WEATHER   Volmet, spoken weather for pilots                        10:20 UTC |
|                                                                              |
|..............................................................................|
|  * RAF Military 1   11253 kHz USB 2 frequencies now          GB UK           |
|[ * Shannon           8957 kHz USB 4 frequencies now          IE Ireland     ]|
|  o Rostov            8939 kHz USB 3 frequencies in 5 min     RU Russia       |
|  o St Petersburg     8939 kHz USB 2 frequencies in 15 min    RU Russia       |
|  o Samara            8888 kHz USB 3 frequencies in 25 min    RU Russia       |
|  * Trenton           6754 kHz USB               now          CA Canada       |
|  o Tokyo             8828 kHz USB 4 frequencies in 20 min    JP Japan        |
|..............................................................................|
| Shannon, 8957 kHz USB, speaks all day, English, to Europe            2 of 26 |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|      View     |               |   Listen to  |               |     Memory    |
|     Volmet    |               |   8957 kHz   |               |      Save     |
+---------------+---------------+--------------+---------------+---------------+
```

Spoken weather for airports, for the crews of aircraft far away.

| Column | Starts, width | Side | Colour |
|---|---|---|---|
| Dot: speaking now | 0, 1 | left | `ok` or `text_mute` |
| Name, without "Volmet" | 2, 16 | left | `text` |
| Frequency, mode, "4 frequencies" when it has more than one | 18, 10 (right); 29, 3; 33, 13 | | `accent`, `text_dim`, `text_dim` |
| "now", "in 5 min", or "at 13:00 UTC" when it's off for longer | 47, 12 | left | "now" `ok`, else `text` |
| Flag and country | 60, 2 and 63, 12 | left | `text_dim` |

Nearest country first. Those that speak at fixed minutes do so for 5 minutes. The frequency shown is one on air now: by day the nearest to 8.9 MHz, after dark the nearest to 5.5.

## The five buttons

| View | 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|
| Forecast | **View** | | | | **Update** |
| Charts | **View** | **Area** Europe, Athens, Boston, New Orleans, Pt. Reyes, Kodiak, Honolulu | **Open** | **Frequency** Auto, then each of that area's | **Receive** Off, On |
| A chart | **Back** | | **Zoom** Whole, Wide, Full size | **Straighten** | empty; **Save** while straightening |
| Ship warnings | **View** | **Channel** 518, 490, 4209.5 kHz | **Open** | | **Receive** Off, On |
| A message | **Back** | | | | |
| Volmet | **View** | | **Listen to**, with the frequency shown | | **Memory** Save |

- **Button 3** and a press of the double knob are the same. Open is dimmed when there's nothing to open: "No chart yet." or "No ship warnings yet."
- **Receive** On says where the radio went: "The radio is now on 518 kHz. Off brings your station back.", with the real frequency.
- **Update** asks for the forecast now. Dimmed for a minute after the last one: "It's up to date."
- **Area** starts on the nearest. **Channel:** 518 is international, in English; 490 is national, often in the local language; 4209.5 is for the tropics.
- **Memory** saves the station and the frequency shown, as in Broadcasts.

## Knobs and other buttons

| | Outer ring | Inner ring | Press |
|---|---|---|---|
| Forecast | chooses a tile | nothing | nothing |
| Charts | chooses a kind | the charts of that kind, newest first | **Open**: shows it large |
| A chart | up and down | newer or older; at Full size, sideways | **Zoom**: the next one |
| Ship warnings | chooses a message | nothing | **Open**: shows all of it |
| A message | up and down | newer or older | nothing |
| Volmet | chooses a station | which of its frequencies | **Listen to**: goes there and stays |

- **Hold** does nothing.
- **With Receive off,** the big knob, BAND and the rest work as always.
- **With Receive on,** the first touch of the big knob, BAND, AM/FM, CW, SSB, A/B or the talk button only turns Receive off and puts the radio back where it was. The next one works as usual. Listen to in Volmet turns Receive off and goes there.
- **APP** or **GEN** ends receiving and puts the radio back, unless a web page still has the app open. The screensaver doesn't: it goes on receiving underneath.

## Receiving (service)

- **Receive** is one thing at a time: charts or ship warnings. Turning it on in one view turns it off in the other. It goes on while you look at another view, whose header then says "Receiving charts" or "Receiving ship warnings" before the age or time.
- **Charts, Frequency on Auto, Europe:** follows the built-in timetable (`tools/wefax_plan/plan.json`, 82 charts a day from Northwood and the German weather service), each on the frequency that's best at its hour. Tuned 10 s early, joins one under way with 2 minutes left, never cuts one off for the next. Rules and tests: `src/wefax/plan.c`.
- **On one frequency,** or another area: waits there for the start tone, saves at the stop tone. The timetable still gives the chart its name if it's known.

| Area | Frequencies, kHz | Auto, after dark | Auto, by day |
|---|---|---|---|
| Europe | 2618.5, 3855, 4610, 7880, 8040, 11086.5, 13882.5 | the timetable | the timetable |
| Athens | 4481, 8105 | 4481 | 8105 |
| Boston | 4235, 6340.5, 9110, 12750 | 4235 | 9110 |
| New Orleans | 4317.9, 8503.9, 12789.9, 17146.4 | 4317.9 | 12789.9 |
| Pt. Reyes | 4346, 8682, 12786, 17151.2, 22527 | 4346 | 12786 |
| Kodiak | 2054, 4298, 8459, 12412.5 | 4298 | 8459 |
| Honolulu | 9982.5, 11090, 16135, 23331.5 | 9982.5 | 16135 |

- **Tuning:** USB with the 3.1 kHz filter. Charts 1.5 kHz below the station's frequency, ship warnings 1 kHz below. The speaker stays on, so you hear it; the volume knob turns it down.
- **A chart** of under 200 lines is thrown away. Each gets a mark from 0 to 100: Good from 70, Fair from 30. A worse copy of the same chart within 16 hours is thrown away, and a better one takes its place. Charts go after 3 days, 200 at most.
- **A ship warning** runs from ZCZC to NNNN. The same station, kind and number within 72 hours is shown once, the copy with the fewest missing letters. Missing letters show as "_". Under a third readable: thrown away. They go after 3 days.
- **Forecast:** when the view opens if the last one is over 15 minutes old, then every 15 minutes while someone has it open, and not under the screensaver. After a failure every 2 minutes. It sends only a position rounded to 0.1 degree (about 11 km).

## Empty, waiting and error

| When | Words | Where |
|---|---|---|
| First forecast on its way | "Getting the forecast..." | middle, `text_dim` |
| Never had one, no Wi-Fi | "Join a Wi-Fi network in Settings, Connect. Charts, Ship warnings and Volmet work without." | middle |
| No grid square or GPS | "Choose your town first, in Settings, System, Grid square." | middle |
| Asking failed, an older one is there | It stays, its age in `warn`. "No Wi-Fi. This is the last forecast." or "No answer from Open-Meteo. Trying again in 2 minutes." | second status line, left |
| All its days are over | "This forecast has run out." and as for never had one | middle |
| No charts of any kind | "No charts yet. Turn Receive on and leave the radio listening." | in the picture's place |
| No ship warnings | "No ship warnings yet. Each station speaks every 4 hours, and is heard up to about 500 km away." Receiving: "Waiting for the first message on 518 kHz. ..." | middle |
| No Volmet in the list on air | It's never empty: those off air say when | |
| Receive while transmitting | "Wait until the radio has finished sending." | message |
| The clock isn't set | Receive on Auto: "Set the clock first, in Settings, System." | message |
| Another app or MCP had the radio | It gives way: what you press wins | |
| Its part isn't up yet, or has restarted | as in notices.md, section 5. Receive is then off | |

The app asks no questions.

## Remembered

For good: the view, Area, Frequency for each area, Channel, the straightening for each station, the last forecast, charts and warnings for 3 days. Never: Receive. It's off whenever the app opens.

## What it borrows

Receive borrows the frequency, mode and filter, with sending blocked. When it ends, for whatever reason, the radio is back exactly as it was. Choosing a Volmet station isn't borrowing: you stay there.

## Data and actions

**Weather**, Look. Units are always metric here; screens turn them into yours.

| What | Fields |
|---|---|
| `forecast` | `state` (`ok`, `asking`, `no_place`, `no_internet`, `no_answer`), `updated` (UTC s), `again` (UTC s), `place` (text), `credit`; `now` {`temp_c`, `feels_c`, `code`, `day` (yes or no), `humidity`, `cloud` (percent), `rain_mm`, `pressure_hpa`, `wind_kmh`, `gust_kmh`, `wind_from` (degrees), `uv`, `visibility_km`}; `days[]` {`date`, `code`, `high_c`, `low_c`, `rain_mm`, `rain_percent`, `wind_kmh`, `gust_kmh`, `wind_from`, `uv`, `sunrise`, `sunset`}; `take_care` null or {`what` (`gusts`, `rain`, `thunder`, `heat`, `cold`, `uv`), `day`, `value`, `serious`} |
| `charts` | `area`, `frequency` (0 for Auto), `rows[]` {`name`, `next` (UTC s, 0 not known), `charts[]` {`id`, `title`, `station`, `hz`, `time`, `mark`, `file`}}, `coming_in` null or {`row`, `title`, `station`, `hz`, `percent`, `lines`}, `next` {`title`, `station`, `hz`, `time`} |
| `ships` | `channel_hz`, `messages[]` {`id`, `time`, `kind`, `station`, `letter`, `number`, `text`, `missing`, `opened`} |
| `receiving` | empty, `charts` or `ships` |

A chart is a grey PNG, 1809 dots wide. The one coming in is a file that grows, with `lines` saying how far.

Listen: `open`, `close`, `update`, `receive {what}`, `area {name}`, `frequency {hz}`, `channel {hz}`, `straighten {station, slide, lean}`, `opened {id}`. Change: `chart_delete {id}`, for Logbook's Pictures.

**From others:** Digital decodes both, through Listen only. Radio: `borrow {why: "weather", touch: "end", no_sending: true}`, `tune`, `give_back`, `state`. Stations: `place`, the nearest town, and `volmet` with rows {`name`, `iso`, `country`, `freqs[]` {`hz`, `mode`, `slots`, `on`, `next` (UTC s)}}. Settings: units, `memory_add`. Both are built in Stations but not yet in the table of `docs/services.md`.

## On the web page

The same four views. The forecast's nine tiles and all six days show at once. Charts open full size in the browser, with **Download**. Ship warnings show their whole text. Turning Receive on moves the radio, so only the person in control can. MCP can read the forecast and its age, the charts and the warnings. To receive new ones it uses its own listening tools, and the radio goes back the same way.

## It never

Transmits, receives without being asked to, shows an old forecast as new, claims to be an official warning, sends your exact position, or takes the place of a ship's own NavTex receiver.

## From OpenX6X00

- **As it is:** the big temperature with its nine tiles, five days, the limits for bad weather, the weather codes, the chart timetable, the nine kinds, the rule for the best copy, the straightening, the decoders and the channels. `rootfs/usr/sbin/x6100-meteo`, `src/dialog_meteo.c`, `src/wefax/`, `src/wefax_window.c`, `src/navtex/`.
- **Refined:** three apps (Weather, WeFax, NavTex) are one. Now and the five days are one screen, not two pages, with sunrise and sunset in place of the dew point. The Bulletin's tiles are a list with the picture beside it, so you see the chart as you choose. Two buttons (area, frequency) and one switch in place of three pages of buttons. NavTex was a running text; it's now messages with a kind and a station, and repeats are shown once. Charts are in the theme's colours. Volmet has a list of its own that says who speaks next.
- **Left out:** official warnings from eleven national services (each a further site that would get your position, and a phone gives them sooner). Notices, a place typed by hand and place names from the internet. All Charts, marks in numbers, Tilt and Align as buttons, Night and Invert. DSC calls between ships and the shortwave warning frequencies: a hobby of their own. A Delete button here, as charts and warnings go by themselves; Logbook's Pictures has one.

## Not certain

- Which letter is which NavTex station depends on the sea area. The list (letter, area, name, channel) still has to be made from a public source; until then "Station E" is right everywhere.
- The two frequencies on Auto outside Europe are a sensible choice from the stations' own notes, not tried.
- Northwood's and the German timetables change now and then. The timetable is a data file, so an update can bring a new one. The other stations' could be added there too.
- NavTex on 518 kHz needs an antenna that works that low. Whether the X6200 hears it well enough needs a real radio.

**Open-Meteo's rule:** its name stands beside its data, and on the web page "Weather data by Open-Meteo.com" is a link to https://open-meteo.com/. Only for free use, which About says too.
