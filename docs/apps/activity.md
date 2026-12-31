# Activity

**Its reason:** it shows who has been reported on air, including from hills and parks. Pick someone and the radio tunes to them.

**Frame.** The same as Broadcasts. The top bar and the frequency bar stay; the frequency bar is the same as on the main screen, with the band or the station's name at its left, never the app's. Below, on 800 x 480: a header line (y 138), a gap that can hold small column headings or a thin progress line (y 152 to 170), a list of seven rows of 30 px (y 172 to 387, 770 px wide), a status line (y 398), a second one when needed (then at y 389 and 411, under rows of 29; `maps/ui-parts.md` has the exact places), and the five buttons. List and header type is 10 px a character, status type 9 px, so one column of a sketch is 10 px. `[ ]` marks the chosen row, drawn with `sel_bg`, `sel_border` and `sel_text`. Colour roles are the theme's own names. Nothing is told by colour alone, so 1-bit works. Pressing a dimmed button shows the reason as a small message; the reasons are listed below.

## Screens

Heard nearby, newest first (Everyone looks the same, with just "20m" in the header):

```
+------------------------------------------------------------------------------+
| ACTIVITY   20m, heard by Europe                             Updated 20 s ago |
|                                                                              |
|..............................................................................|
|[ * DL0CALL     14.285  USB  DE Germany            Park DE-0123           now]|
|  * JA0CALL     14.0252 CW   JP Japan              CQ                   1 min |
|    EA0CALL     14.074  Dig  ES Spain              FT8 -12 dB           2 min |
|    W0CALL      14.205  USB  US United States      CQ, loud here        4 min |
|    SM0CALL     14.0113 CW   SE Sweden                                  5 min |
|    F0CALL/P    14.3125 USB  FR France             Hill F/AB-123        7 min |
|    VK0CALL     14.190  USB  AU Australia          up 5                 9 min |
|..............................................................................|
| DL0CALL: 690 km away. Reported by PA0CALL.                           1 of 63 |
| Turn the inner ring for other bands.             Data provided by HamQTH.com |
+---------------+---------------+--------------+---------------+---------------+
|      Show     |      Mode     |   Listen to  |     Order     |      Log      |
|  Heard nearby |      All      |  14.285 MHz  |     Newest    |    DL0CALL    |
+---------------+---------------+--------------+---------------+---------------+
```

Hills and parks:

```
+------------------------------------------------------------------------------+
| ACTIVITY   All bands                                        Updated 20 s ago |
|                                                                              |
|..............................................................................|
|  * DL0CALL     14.285  USB  Park       DE-0123     Example Forest        now |
|  * PA0CALL/P    7.144  LSB  Bunker     B/PA-0123                       1 min |
|[   F0CALL/P    14.3125 USB  Hill       F/AB-123                        7 min]|
|    SM0CALL      3.690  LSB  Lake       SE-0012     Example Lake       12 min |
|    EA0CALL/P   10.118  CW   Park       ES-0456     Example Park       15 min |
|    OK0CALL      7.032  CW   Castle     OKC-00123                      21 min |
|    EI0CALL     28.460  USB  Nature     EIFF-0012                      34 min |
|..............................................................................|
| F0CALL/P: 410 km away. Reported by DL0CALL: CQ hill.                 3 of 21 |
| Turn the inner ring for other bands.             Data provided by HamQTH.com |
+---------------+---------------+--------------+---------------+---------------+
|      Show     |      Mode     |   Listen to  |     Order     |      Log      |
| Hills & parks |      All      | 14.3125 MHz  |     Newest    |    F0CALL/P   |
+---------------+---------------+--------------+---------------+---------------+
```

In order of frequency, following the big knob:

```
+------------------------------------------------------------------------------+
| ACTIVITY   20m, heard by Europe                             Updated 20 s ago |
|                                                                              |
|..............................................................................|
|    SM0CALL     14.0113 CW   SE Sweden                                  5 min |
|  * JA0CALL     14.0252 CW   JP Japan              CQ                   1 min |
|    EA0CALL     14.074  Dig  ES Spain              FT8 -12 dB           2 min |
|  >             14.170  YOU ARE HERE                                          |
|    VK0CALL     14.190  USB  AU Australia          up 5                 9 min |
|[   W0CALL      14.205  USB  US United States      CQ, loud here        4 min]|
|  * DL0CALL     14.285  USB  DE Germany            Park DE-0123           now |
|..............................................................................|
| W0CALL: 5,560 km away. Reported by EA0CALL.                          5 of 63 |
| Turn the inner ring for other bands.             Data provided by HamQTH.com |
+---------------+---------------+--------------+---------------+---------------+
|      Show     |      Mode     |   Listen to  |     Order     |      Log      |
|  Heard nearby |      All      |  14.205 MHz  |   Frequency   |     W0CALL    |
+---------------+---------------+--------------+---------------+---------------+
```

No internet:

```
+------------------------------------------------------------------------------+
| ACTIVITY   All bands                                             No internet |
|                                                                              |
|..............................................................................|
|                                                                              |
|                                                                              |
|                                                                              |
|                         Activity needs the internet.                         |
|                  Join a Wi-Fi network in Settings, Connect.                  |
|                                                                              |
|                                                                              |
|..............................................................................|
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|      Show     |      Mode     |   Listen to  |     Order     |      Log      |
|  Heard nearby |      All      |   (dimmed)   |     Newest    |    (dimmed)   |
+---------------+---------------+--------------+---------------+---------------+
```

**Columns, Everyone**

| Column | Starts, width | Side | Colour |
|---|---|---|---|
| Dot: reported in the last 2 minutes | 0, 1 | left | `ok` |
| Callsign, cut at 10 | 2, 10 | left | `text` |
| Frequency in MHz, 3 decimals, a fourth when it isn't 0; the points line up | 13, 8 | on the point | `accent` |
| Mode: CW, LSB, USB, AM, FM, Dig (digital) | 22, 4 | left | `text_dim` |
| Flag, 16 x 12 px (letters in the sketch) | 27, 2 | left | |
| Country, cut with "..." | 30, 18 | left | `text_dim` |
| Hill or park and its reference, otherwise the reporter's note | 49, 18 | left | `text`, note `text_dim` |
| Age: "now" under a minute, then "4 min" | 68, 7 | right | `text_dim` |

**Columns, Hills and parks:** the first four and the last as above, and between them:

| Column | Starts, width | Side | Colour |
|---|---|---|---|
| Kind | 27, 10 | left | `text_head` |
| Reference | 38, 11 | left | `text` |
| Name of the place, when the site gives one | 50, 17 | left | `text_dim` |

- The row for where you're tuned (within 1 kHz) has `near_bg`, in both orders.
- **YOU ARE HERE** is only in Frequency order: the frequency in `vfo_line` with a line of the same colour under the row. It can't be chosen. The list keeps it in the middle as you tune, unless the ring moved in the last 10 seconds.
- New reports come in at the top without moving your choice: the chosen row stays chosen, and stays where it is on the screen unless it's the top one.

**Kinds of place**

| Word | Programme | From |
|---|---|---|
| Hill | SOTA, GMA | the note |
| Park | POTA | pota.app, or the note |
| Nature | WWFF | the note |
| Bunker | WWBOTA | wwbota.org |
| Lake | LLOTA | llota.app |
| History | HOTA | cqhota.app |
| Tower, Castle, Mill, Lighthouse | TOTA, WCA, MOTA, ARLHS | the note |

"The note" means the reference was in a report's text, found with OpenX6X00's patterns (`src/cluster/spots.c`).

## The five buttons

| | 1 Show | 2 Mode | 3 Listen to | 4 Order | 5 Log |
|---|---|---|---|---|---|
| Press steps | Heard nearby, Everyone, Hills & parks (15 letters don't fit a button) | All, Voice, Morse, Digital | tunes to the one you chose, its frequency under it | Newest, Frequency | opens the Logbook |

The middle one is what you've chosen (owner, 31 December: "go with your suggestions for activity"); `docs/images/activity.png`.

- They are the same in every state. The list changes at once.
- **Listen to** is the same as a press of the double knob. Dimmed with nothing chosen: "There's nothing here to choose."
- **Heard nearby** shows only stations heard by someone on your continent, so they're more likely to reach you. The header says which: "20m, heard by Europe". It's how the app starts. With no grid square the app starts on Everyone, and Heard nearby says: "Choose your town first, in Settings, System, Grid square."
- **Hills and parks** always shows the whole world, because the sites they come from don't always say who heard them. Bands keeps a Heard by of its own.
- **Log** opens a new contact in the Logbook with the callsign, frequency, mode, and the hill or park, for you to check and save. With no callsign of your own set, it opens New in Heard instead (`logbook.md`, "Adding by hand"). Dimmed with nothing chosen.

## Knobs and other buttons

- **Outer ring** chooses a station. **Press** is Listen to: it tunes to it in its mode; the app stays open, so you can go on down the list. GEN takes you to the main screen.
- **Inner ring** chooses the band shown: All bands, 160m, 80m, 60m, 40m, 30m, 20m, 17m, 15m, 12m, 10m, 6m. Bands above 6m only appear when a transverter is on for them.
- **Hold** does nothing.
- **Big knob** tunes, as always.
- **BAND** changes the radio's band as always. When the list shows one band, it changes to the new one with it. All bands stays All bands.
- **Mode** for the tune: what the report says. "Voice" is LSB below 10 MHz (USB on 60m) and USB above, Digital is USB. With no mode given, the usual one for that part of the band.

## Where the reports come from (Activity service)

| Source | Gives | How often | Asks |
|---|---|---|---|
| `https://www.hamqth.com/api/v2/spots?limit=200` | everyone | every minute | with Heard nearby: `fromCont=EU` |
| `https://www.hamqth.com/api/v2/rbn?maxAge=1800` | Morse and digital stations heard by automatic receivers, counted for the Bands app only | every minute while Bands is open | with Bands' own Heard by: the same |
| `https://spothole.app/api/v3/spots?activity=SOTA,POTA,WWFF,WWBOTA,HOTA,LLOTA&max_age=3600` | hills, parks, nature, bunkers, history, lakes | every 2 minutes | nothing |

- No login, and nothing about you is sent, apart from the continent. HamQTH is free and asks for a credit on the screen: "Data provided by HamQTH.com", at the end of status line 2. The counts in Bands come from the Reverse Beacon Network, which HamQTH passes on; Bands, the licences page and CREDITS.md name it too (owner, 31 December). OX62 never connects to that network itself: its rules leave that to cluster sites.
- **Spothole is the only source for programmes** (decision 73). It says: name the program in the user agent, "a sensible query rate", and be fine with it being down. OX62 sends `OX62/<version> (https://github.com/jabza/ox62)`. To check when it's built: that its answer really has every programme named here, as its owner can switch sources off. One that's missing is simply not shown.
- **It runs only when something needs it:** this app or Bands is open here or on the web page, Activity marks are on in Settings, Display, Marks, or MCP asks. Otherwise it's quiet.
- It keeps reports for 60 minutes, 1,000 at most. The same callsign within 1 kHz is one station: the newest report counts, and a hill or park isn't lost when a later report doesn't mention it. A report saying the station has finished (QRT) takes it off.
- Leave out what the radio can't tune to, and callsigns or frequencies that make no sense. Text from the sites is cut to length and stripped of anything but plain characters, as anyone can write it.
- Country, continent and position come from the callsign (`cty.dat`, with OpenX6X00's `src/dxcc.c`). A hill or park's own position is used when given.
- It hands the names to the Station names service, which puts them on the main screen and the waterfall.

## Status line

| Where | Words |
|---|---|
| First line, left | "DL0CALL: 690 km away. Reported by PA0CALL." then the note if there is one: "Reported by DL0CALL: CQ hill." Without a grid square, no distance. |
| First line, right | "3 of 21" |
| Second line, left | "Turn the inner ring for other bands." (`text_dim`) |
| Second line, right | "Data provided by HamQTH.com" (`text_mute`) |
| Header, right | the state of the connection, below |

| State | Header right | Colour |
|---|---|---|
| Fetching the first time | "Getting reports..." | `text_dim` |
| Working | "Updated 20 s ago" | `ok` |
| HamQTH hasn't answered for 3 minutes | "No answer from HamQTH" | `warn` |
| No internet | "No internet" | `warn` |

This is OpenX6X00's old DX light in words. It isn't on the main screen. When only one of the park sites is down, nothing is said; the rest carries on.

## Empty, waiting and error

| When | Words, in the middle of the list | 
|---|---|
| Fetching the first time | "Getting reports..." |
| No internet, nothing kept | "Activity needs the internet." and "Join a Wi-Fi network in Settings, Connect." |
| No answer, nothing kept | "HamQTH isn't answering. Trying again every minute." |
| Nothing on this band | "Nobody reported on 15m. Turn the inner ring for other bands." |
| Nothing for this mode or place | "Nobody reported with these choices. Try Mode All, or Show Everyone." |

When the internet goes, the list stays, its ages keep counting, and reports leave at 60 minutes. Pressing a station while transmitting: "Wait until the radio has finished sending." There are no pop-ups that ask anything.

## Remembered

For good: Show, Mode, Order, and the band. The reports themselves aren't kept when you switch off.

## What it borrows

Nothing. A press tunes the radio because you asked, so it stays there.

## Data and actions

**Activity service**

| Field | Type | Unit, values |
|---|---|---|
| `state`, `updated` | text, UTC seconds | `getting`, `ok`, `no_internet`, `no_answer` |
| `reports[]` | list | |
| `.call`, `.hz` | text, whole number | Hz |
| `.mode` | text | `cw`, `lsb`, `usb`, `am`, `fm`, `digital` |
| `.band` | text | "20m" |
| `.country`, `.flag`, `.continent` | text | name, two-letter code, `EU` and so on |
| `.kind`, `.reference`, `.place` | text | `hill`, `park`, `nature`, `bunker`, `lake`, `history`, `tower`, `castle`, `mill`, `lighthouse`, or empty |
| `.note`, `.by`, `.by_continent` | text | the report's text, who made it |
| `.when` | UTC seconds | |
| `.lat`, `.lon`, `.km` | numbers | degrees, km; empty when not known |
| `counts[]` | list | for Bands: `band`, `stations`, `span_min` |
| `places[]` | list | for Bands' map: `band`, `lat`, `lon`, `stations`; one for each grid square, or for each country where no square is known |

On Look `state`. Listen: `open {filters}`, `close`. Tuning to someone is Radio's `tune {hz, mode}`. The filters (show, mode, order, band) belong to each screen, so the web page can look at another band than the radio does; the radio's own are the ones remembered.

**It needs from others:** Radio: tune (Hz, mode), where it is. Settings: grid square, units, transverters. Logbook: nothing. Log opens the Logbook's new contact form on the same screen, with the callsign, frequency, mode and reference filled in. Station names: takes the reports.

## On the web page

The same list with the same choices. It has room for the note, the reference and the country at once. On a phone each station is two lines: callsign, frequency, mode, age; then country and place. **Log** opens the Logbook form there. **MCP** can read the list, and tune to a station as it can to any frequency.

## It never

Reports anyone, you included. Sends your callsign or grid square. Transmits, tunes by itself, or beeps.

## From OpenX6X00

- **As it is:** the list and its columns, Newest and Frequency, the row that shows where you are, the green dot for the last 2 minutes, Mode, the four activity sites once a minute, the 60 minutes, Log from the list.
- **Refined:** two apps (Cluster and xOTA Hunter) are one, with Show, and Heard by is a step of it. Tuning is a press on the row, or the middle button. The band is on the inner ring, in place of only "this band or all". Kinds of place are words, not codes. It says plainly how the connection is.
- **Left out:** the cluster login with its 15 servers and Link button (it sends your callsign, and HamQTH gives the same reports without it), alerts and skip lists (settings nobody would find), Close (APP does it), and reporting yourself (that's sending something out under your name).

## Not certain

- **Hills come through Spothole,** which passes on SOTA's own reports, and from the notes of other reports (owner, 31 December, decision 54). OX62 doesn't connect to SOTA's own service, whose rules want approval first for software written with AI. If Spothole doesn't answer, only the notes are left: hardly any hills, and no hill names.
- The rules of pota.app, wwbota.org, cqhota.app and llota.app should be read before release. OpenX6X00 uses them, but that isn't permission.
- HamQTH's limits: it asks for no more than one request every 15 seconds and gives 200 reports at most, so in a contest the list covers minutes, not an hour. It fills up as the app stays open.
