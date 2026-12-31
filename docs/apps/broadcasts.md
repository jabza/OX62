# Broadcasts

**Its reason:** finds stations by name.

The design's picture, docs/images/broadcasts.png, is binding for the look; this says the rest. Where the two differ, "Refined" at the end says why.

**Frame.** The top bar and the frequency bar stay; the frequency bar is the same as on the main screen, with the band or the station's name at its left, never the app's. Below, on 800 x 480: a header line (y 138), a gap (y 152 to 170), a list of seven rows of 30 px (y 172 to 387, 770 px wide), a status line (y 398), a second one when needed (then at y 389 and 411, under rows of 29; `maps/ui-parts.md` has the exact places), and the five buttons. List and header type is 10 px a character, status type 9 px, so one column of a sketch is 10 px. `[ ]` marks the chosen row, drawn with `sel_bg`, `sel_border` and `sel_text`. In the sketches `*` is a filled dot, `o` a grey one, two capitals are a flag, `||||` the bars, and a button in ( ) is dimmed. Colour roles are the theme's own names. Nothing is told by colour alone. Pressing a dimmed button shows the reason as a small message; the reasons are listed below.

**The mark for "you're here".** A row whose frequency the radio is on now has the `near_bg` ground (in 1-bit a dotted frame). On means within 1 kHz, or 50 kHz on FM radio.

**The dot**, in every list but Aircraft: `ok` and filled when it's on air now, `air_off` when not (in 1-bit a ring).

**Headings** in a list are `text_head`. The outer ring passes over them.

## Local

```
+------------------------------------------------------------------------------+
| BROADCASTS   Local                                                    IO91WM |
|                                                                              |
|..............................................................................|
|  FM                                                                          |
|[ * Rinse FM                                      106.8 MHz WFM         |||| ]|
|  * BBC Radio 2                                    88.8 MHz WFM         ||||  |
|  * BBC Radio 3                                    91.0 MHz WFM         ||||  |
|  * BBC Radio 4                                    93.2 MHz WFM         ||||  |
|  * BBC Radio 1                                    98.5 MHz WFM         ||||  |
|  * BBC Radio London                               94.9 MHz WFM         ||||  |
|..............................................................................|
| Rinse FM, 106.8 MHz WFM. Strong.                            1 of 51 stations |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|      List     |     Filter    |   Listen to  |     (Show)    |     Memory    |
|     Local     |      All      |   106.8 MHz  |               |      Save     |
+---------------+---------------+--------------+---------------+---------------+
```

| Column | Starts, width | Side | Colour |
|---|---|---|---|
| Dot | 0, 1 | left | see above |
| Name | 2, 40 | left | `text` |
| Frequency | 45, 12 | right | `accent` |
| Mode, WFM or AM | 58, 4 | left | `text_dim` |
| Four bars, how strong it should be | 70, 4 | left | reached `strength_on`, the others only a low foot in `strength_off` |

- Two headings, **FM** and **AM**. Under each, strongest first. The same name appears again only when it's within 20 dB of its strongest one.
- Status left: "Rinse FM, 106.8 MHz WFM. Strong." The words are Weak, Fair, Good and Strong for one to four bars. A part-time station adds "By day only." or "By night only.", and "Off air now."
- Header right: your grid square.

## Global

Every station, A to Z:

```
+------------------------------------------------------------------------------+
| BROADCASTS   Global                                                00:14 UTC |
|                                                                              |
|..............................................................................|
|  * AF Transport Polis           6685 kHz USB 3 frequencies RU Russia         |
|  * AF Transport Proselok        6685 kHz USB 3 frequencies RU Russia         |
|  * Agana Guam HFDL (ID16)       5451 kHz USB 7 frequencies GU Guam           |
|[ * AIR Akashvani Ext.Sce       15410 kHz AM                IN India         ]|
|  * Al Muharraq HFDL (ID15)      2986 kHz USB 8 frequencies BH Bahrain        |
|  * Alarm Channel Marker         4770 kHz USB               RU Russia         |
|  * Albrook HFDL (ID11)          5589 kHz USB 6 frequencies PA Panama         |
|..............................................................................|
| 15410 kHz AM, 23:45-01:15 UTC, Mandarin, to the Far East  12 of 300 stations |
| On air now, but it may be too far away to hear.                              |
+---------------+---------------+--------------+---------------+---------------+
|      List     |     Filter    |   Listen to  |      Show     |     Memory    |
|     Global    |   Shortwave   |   15410 kHz  |     On air    |      Save     |
+---------------+---------------+--------------+---------------+---------------+
```

| Column | Starts, width | Side | Colour |
|---|---|---|---|
| Dot | 0, 1 | left | see above |
| Name, cut with "..." when it's longer; the status line has all of it | 2, 24 | left | `text` |
| Frequency | 27, 12 | right | `accent` |
| Mode: AM, USB, LSB, CW, DRM | 40, 3 | left | `text_dim` |
| "3 frequencies" when it's on three now; "10 or more" from ten up, and then the status line has the number | 44, 13 | left | `text_dim` |
| Flag, 16 px, and country, cut with "..." when it's longer | 58, 2 and 61, 14 | left | `text_dim` |

Of several frequencies on air now, the row shows the one aimed nearest to you. With Show at All and none on air, the next one to start, and in place of the number of frequencies "5 times a day" if it has several.

**The second status line** is always there in Global, inside a country, in a station's frequencies and in Search, and says what the dot means for the chosen row: "On air now, but it may be too far away to hear." or "Not on air now. Next at 14:00 UTC." It's `text_dim`, and the rows are 29 px high. In Search a special station has its own sentence there, as in Special, and a local one says how strong it should be: "Strong."

**Countries**, the next choice of List (owner, 31 December; it was Global with a Group button):

```
+------------------------------------------------------------------------------+
| BROADCASTS   Countries                                             00:14 UTC |
|                                                                              |
|..............................................................................|
|  US Hawaii                                                       4 stations  |
|  HK Hong Kong                                                    3 stations  |
|  IS Iceland                                                      5 stations  |
|[ IN India                                                        8 stations ]|
|  IR Iran                                                          1 station  |
|  IE Ireland                                                     10 stations  |
|  IL Israel                                                        1 station  |
|..............................................................................|
| 314 stations on air now.                                  30 of 72 countries |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|      List     |     Filter    |     Open     |      Show     |    (Memory)   |
|   Countries   |      All      |     India    |     On air    |     (Save)    |
+---------------+---------------+--------------+---------------+---------------+
```

Columns: flag (0, 2), country (3, 40, left, `text`), stations (58, 16, right, `accent`). Countries A to Z, only those with a station to show. Status left, with Show at All: "1,204 stations."

Inside a country:

```
+------------------------------------------------------------------------------+
| BROADCASTS   India                                                 00:14 UTC |
|                                                                              |
|..............................................................................|
|[ * AIR Akashvani Ext.Sce        1071 kHz AM                   2 frequencies ]|
|  * Chennai Radio               11285 kHz USB  English       00:00-24:00 UTC  |
|  * Delhi Radio                 10084 kHz USB  English       00:00-24:00 UTC  |
|  * Kolkata Radio                6556 kHz USB                  2 frequencies  |
|  * Kolkata Volmet               2965 kHz USB  English       13:05-02:40 UTC  |
|  * Mumbai Radio                 6661 kHz USB                  5 frequencies  |
|  * Mumbai Volmet                2965 kHz USB                  2 frequencies  |
|..............................................................................|
| On 2 frequencies now.                                        1 of 8 stations |
| On air now, but it may be too far away to hear.                              |
+---------------+---------------+--------------+---------------+---------------+
|      Back     |     Filter    |     Open     |      Show     |     Memory    |
|               |      All      | 2 frequencies|     On air    |      Save     |
+---------------+---------------+--------------+---------------+---------------+
```

Columns: dot, name, frequency and mode as in Global; language (45, 13, left, `text_dim`) and hours (59, 15, right, `text_dim`), "13:05-02:40 UTC". With several frequencies on air the language is left out and the hours say "2 frequencies"; off air with several times, "5 times a day".

A station's frequencies, opened by a press:

```
+------------------------------------------------------------------------------+
| BROADCASTS   Radio Habana Cuba                                     00:14 UTC |
|                      UTC                                                     |
|..............................................................................|
|  *     6000 kHz AM   00:00-01:00 We-Sa    Spanish, East America    CU  49 m  |
|[ *    11760 kHz AM   00:00-01:00          English, the Americas    CU  25 m ]|
|  *    11950 kHz AM   00:00-02:00          Spanish, Caribbean       CU  25 m  |
|  *    15140 kHz AM   00:00-01:00          English, North America   CU  19 m  |
|                                                                              |
|                                                                              |
|                                                                              |
|..............................................................................|
| 11760 kHz AM, 00:00-01:00 UTC, English, to the Americas               2 of 4 |
| On air now, but it may be too far away to hear.                              |
+---------------+---------------+--------------+---------------+---------------+
|      Back     |     Filter    |   Listen to  |      Show     |     Memory    |
|               |      All      |   11760 kHz  |     On air    |      Save     |
+---------------+---------------+--------------+---------------+---------------+
```

| Column | Starts, width | Side | Colour |
|---|---|---|---|
| Dot | 0, 1 | left | see above |
| Frequency | 2, 12 | right | `accent` |
| Mode | 15, 3 | left | `text_dim` |
| Hours, under the small heading "UTC" (`small`, `text_head`, as in Logbook) | 20, 11 | left | `text` |
| Days, "Mo-Fr", "Tu Fr"; empty for every day | 32, 8 | left | `text_dim` |
| Language, and who it's for | 41, 24 | left | `text_dim` |
| Flag of the country it's sent from | 66, 2 | left | |
| Metre band, "49 m"; empty on medium wave and outside the broadcast bands | 69, 5 | right | `text_dim` |

On air first, then by frequency; with Show at All, then the others by when they start.

**Status left** for one frequency, in this order, leaving out what isn't known: "9410 kHz AM, Mo-Fr 14:00-15:00 UTC, 2 more times, Hindi and English, to South Asia, from Oman". For several: "On 2 frequencies now." or "5 times a day." A digital station: "15410 kHz DRM. Digital, so you'll only hear noise." Aviation weather with fixed minutes adds "speaks at 05 and 35 past the hour".

**Status right:** "12 of 300 stations", "30 of 72 countries", "2 of 4".

## Special

What's on and what's next (View: Scheduled):

```
+------------------------------------------------------------------------------+
| BROADCASTS   Special                                               00:14 UTC |
|                                                                              |
|..............................................................................|
|  On now                                                                      |
|[ * until 01:00 UTC New Star numbers (V13)     15890 kHz USB 2 frequencies TW]|
|  Next                                                                        |
|  o in 46 min       New Star numbers (V13)     18040 kHz USB 3 frequencies TW |
|  o in 46 min       Radio Republica             9490 kHz AM                   |
|  o 02:00 UTC       New Star numbers (V13)      8169 kHz USB 2 frequencies TW |
|  o 03:00 UTC       New Star numbers (V13)      9276 kHz USB               TW |
|..............................................................................|
| 15890 kHz USB, 00:00-01:00 UTC, Taiwan                               1 of 87 |
| A lady reads 4-digit groups in Chinese: Taiwan calling its agents in China.  |
+---------------+---------------+--------------+---------------+---------------+
|      List     |    (Filter)   |     Open     |      View     |     Memory    |
|    Special    |               | 2 frequencies|   Scheduled   |      Save     |
+---------------+---------------+--------------+---------------+---------------+
```

| Column | Starts, width | Side | Colour |
|---|---|---|---|
| Dot | 0, 1 | left | see above |
| When: "until 01:00 UTC", "in 46 min" (within the hour; the status line has the time), "02:00 UTC", "Sat 13:30 UTC" (tomorrow too), "3 Mar" (more than a week away), "all day", "no fixed times" | 2, 15 | left | `text` |
| Name, cut with "..." when it's longer | 18, 24 | left | `text` |
| Frequency | 43, 11 | right | `accent` |
| Mode, and "2 frequencies" when it's on more than one | 55, 3 and 59, 13 | left | `text_dim` |
| Flag | 73, 2 | left | |

- Four headings: **On now** (soonest to end first), **Next** (the next 24 hours, in order), **All day**, **No fixed times**. A heading with nothing under it is left out.
- The second status line says what you hear, one plain sentence, `text`.
- Of several frequencies, the row shows the one nearest 8 MHz.

Grouped by kind (View: Grouped):

```
+------------------------------------------------------------------------------+
| BROADCASTS   Special                                               00:14 UTC |
|                                                                              |
|..............................................................................|
|[ * Number stations                           1 on air           11 stations ]|
|  * Military                                  5 on air            8 stations  |
|  * Markers and beacons                       5 on air            5 stations  |
|  * Jammers                                   1 on air            2 stations  |
|  * Time signals                              6 on air            6 stations  |
|  * Other                                     1 on air           14 stations  |
|                                                                              |
|..............................................................................|
|                                                                       1 of 6 |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|      List     |    (Filter)   |     Open     |      View     |    (Memory)   |
|    Special    |               |              |    Grouped    |     (Save)    |
+---------------+---------------+--------------+---------------+---------------+
```

Columns: dot (filled when any is on air), kind (2, 28, left, `text`), on air (38, 14, right, `text_dim`), stations (58, 16, right, `accent`). Always these six, in this order. A press opens one. Inside, the rows are as in Scheduled without headings: on air first ("on now" in place of "until"), then by when they start.

## Aircraft

```
+------------------------------------------------------------------------------+
| BROADCASTS   Aircraft                                                    USB |
|                                                                              |
|..............................................................................|
|  Aviation weather, Europe                                        VOLMET EUR  |
|  2998 kHz            Shannon HFDL (ID7)                                      |
|[ 3413 kHz            Shannon Volmet                                         ]|
|  5640 kHz                                                                    |
|  6580 kHz                                                                    |
|  8957 kHz            Shannon Volmet                                          |
|  11378 kHz                                                                   |
|..............................................................................|
| 3413 kHz USB. Shannon Volmet is on air here now.                    9 of 126 |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|      List     |      Area     |   Listen to  |      Scan     |     Memory    |
|    Aircraft   |     Europe    |   3413 kHz   |               |      Save     |
+---------------+---------------+--------------+---------------+---------------+
```

Columns: frequency (0, 14, left, `text_value`), and the station on air there now, from the timetable, within 500 Hz (20, 50, left, `accent`). A heading for each family: what it is and where (left), its code (64, 11, `text_mute`). The kinds are "Aviation weather", "Air traffic control", "Search and rescue" and "Airlines' own". Status left without a station: "5640 kHz USB. Aviation weather, Europe."

## Search

The last choice of List (the owner, 31 December; picture: docs/images/broadcasts-search.png). It is Stations' `find`, across all lists at once: a name, a country, a language, a kind ("time signal") or a frequency.

- The first row is the box: "Search" and the words, chosen when you arrive. Choosing Search with no words yet opens the keyboard at once; a press on the box opens it again. With a keyboard plugged in or on Bluetooth, just type in any of the lists: it goes to Search.
- Rows are Global's: dot, name, frequency, mode, how many frequencies, flag and country. A local station has its bars at the right instead of a country.
- Best first: on air now, then aimed nearest to you. Filter and Show work as in Global. Results aren't grouped by country; typing the country's name finds its stations. The words stay until you change them or close the app.
- Nothing found: "Nothing found. Try fewer words." When Show is On air and there would be some otherwise: "None on air now. 3 are at other times."
- A text that is too long for the second status line moves slowly along, as in OpenX6X00.

Every other list is one of these questions too. The app keeps no list and no copy of its own.

## The five buttons

| Where | 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|
| Local | **List** Local | **Filter** All, FM, AM | **Listen to** | **Show** On air, All | **Memory** Save |
| Global | **List** Global | **Filter** All, Medium wave, Shortwave | **Listen to** or **Open** | **Show** On air, All | **Memory** Save |
| Countries | **List** Countries | the same | **Open** | **Show** On air, All | Memory, dimmed |
| Inside a country | **Back** | the same | **Listen to** or **Open** | **Show** On air, All | **Memory** Save |
| A station's frequencies | **Back** | the same | **Listen to** | the same | **Memory** Save |
| Special, Scheduled | **List** Special | Filter, dimmed | **Listen to** or **Open** | **View** Scheduled, Grouped | **Memory** Save |
| Special, Grouped | **List** Special | Filter, dimmed | **Open** | the same | Memory, dimmed |
| Inside a kind | **Back** | Filter, dimmed | **Listen to** or **Open** | the same | **Memory** Save |
| A station's frequencies, opened from Special | **Back** | Filter, dimmed | **Listen to** | the same | **Memory** Save |
| Search | **List** Search | **Filter** All, FM, Medium wave, Shortwave | **Listen to**, **Open**, or **Type** on the box | **Show** On air, All | **Memory** Save |
| Aircraft | **List** Aircraft | **Area** Europe, Americas, Asia, Airlines, All | **Listen to** | **Scan** | **Memory** Save |

The middle one is always what you've chosen (owner, 31 December: "go for your suggested changes to broadcasts").

- **List** steps Local, Global, Countries, Special, Aircraft, Search. **Back** goes up one level, to the row you came from.
- **Listen to** and **Open** are the same as a press of the double knob (owner, 31 December; `maps/ui-parts.md`, "What you choose has its own button"). **Open** is for a country, a kind, a station on several frequencies now, or one that's off air and has several times a day. Under it is the name of the country or kind if it fits in 14 letters, or "2 frequencies", or "5 times a day". **Listen to** is for everything else, with the frequency under it.
- **Countries** shares Filter and Show with Global. On Search's box the middle button is **Type**, which opens the keyboard.
- **View** pressed inside a level changes it and goes to the top of the list, keeping the station you were on chosen.
- **Area** steps Europe (with Africa and the Middle East), Americas, Asia (with the Pacific), Airlines, All. The first time it's the one your grid square is in.
- **Scan** opens Scanner on HF aircraft, which is this list for this area.
- **Memory** saves the chosen row, tuned or not: its name, frequency and mode. If the radio is on one of the station's other frequencies, it saves that one. Aircraft with no station on air there saves "Volmet Europe", "NAT air traffic" or the like: the family's short name.

| Dimmed button | Says |
|---|---|
| Show in Local | "They're all on air all day." Only when none of them is part-time |
| Filter in Special | "Special always shows them all." |
| Memory on a country or a kind | "Open it and choose a station." |
| Memory on Search's box | "Choose a station first." |
| Listen to or Open, with an empty list | "There's nothing here to choose." |

## Knobs and other buttons

- **Outer ring** chooses. In a list of 50 or more, turning quickly moves 3 and then 10 rows a click. The chosen row stays in the middle.
- **Press** tunes to the row, in the station's mode, and the app stays open. If the station is on several frequencies now, or is off air and has several times a day, a press opens them first; so does a country or a kind.
- **Inner ring** changes which of its frequencies a row shows, when it says "3 frequencies" or the like: only those on air now. The "3 frequencies" becomes "2 of 3", and a press then tunes to the one shown. On any other row it does nothing.
- **Hold** does nothing.
- **The big knob, BAND, AM/FM, CW, SSB, A/B, FST:** as always. The mark for "you're here" follows.
- **APP** goes to the apps menu, **GEN** to the main screen. You stay on the station.
- **While transmitting,** a press says "Wait until the radio has finished sending."

**What opens where.** The app opens on the list, level and button settings you left, on the row the radio is on if there is one, otherwise the row you left. Special opens at the top, because its rows move.

**The list refreshes** on the minute, every minute. The chosen station stays chosen; if it has gone off air and left the list, the next one is.

## Messages

| When | Words |
|---|---|
| Saved | "Saved to Memories." |
| The same frequency and mode is there already | "Already in Memories, as Shannon Volmet." |
| 100 memories | "Memories is full. Delete one first." |

These are messages as in notices.md. The app asks no questions.

## Empty, waiting and error

In the middle of the list, `text_dim`; the second sentence on its own line.

| When | Words |
|---|---|
| The lists are being read | "Reading the stations..." |
| Local, no grid square | "Local needs to know where you are. Choose your town first, in Settings, System, Grid square." |
| Local, a country with no list | "No list of local stations for this country yet. Global has the stations of the world." |
| Local, nothing strong enough | "No station near enough to IO91WM to be heard." With Filter: "No FM station ..." |
| Nothing on air with this filter | "Nothing on air here now. Show, All has every time of day." |
| Filter leaves nothing | "Nothing in this part of the dial. Turn Filter to All." |
| The clock isn't set | Dots are left out, Show is All and dimmed: "Set the clock first, in Settings, System." |
| The timetable is out of date | Header, before the time, `warn`: "Last season's times". Nothing else changes. Update is in Settings, System, Updates |
| Station names isn't up yet, or has restarted | As in notices.md, section 5 |

## Remembered

For good: the list, Filter (for Local and for Global with Countries apart), Show, View, Area. Until you switch off: the level and row in each list.

## What it borrows

Nothing. You picked somewhere to go, so you stay there.

## Data and actions

**Stations**, Look. Times are minutes after 00:00 UTC.

| Ask | Answer |
|---|---|
| `local {part: "all", "fm", "am"; on_air}` | rows `{hz, name, mode, bars (1 to 4), on, hours ("", "day", "night")}`, and `part_time` (is there one that isn't on all day) |
| `countries {part: "all", "mw", "sw"; on_air}` | `{itu, iso, name, stations, on}` |
| `global {country, part, on_air, search, from, max}` | `total` and rows `{id, name, itu, iso, country, on, times, best, freqs[]}`; `best` is which of `freqs` the row shows |
| each of `freqs` | `{hz, mode, digital, start, stop, days, lang, target, site_iso, site, slots, on}` |
| `special {view: "guide", "kinds"; kind}` | rows `{id, when ("on", "next", "all_day", "no_times"), start, stop (UTC seconds), name, iso, freqs[], text}`, or `{kind, name, on, stations}` |
| `aircraft {area: "europe", "americas", "asia", "airlines", "all"}` | `{code, name, kind, here, freqs: [{hz, on (the station on air there now, or empty)}]}` |
| `lists` | `season_over`, `updating` |

`local`, `global` and `special` send `Changed` on the minute when something has changed. Search asks `find {text, from, to, on, ...}` (Filter gives `from` and `to`: Medium wave is 525 to 1705 kHz, Shortwave all above it to 30 MHz, FM 87.5 to 108 MHz), and `station {id}` for one of its rows. All of these are built in Stations; `docs/services.md` has only their names yet, so its source and tests (`src/stations/answers_test.cpp`) are what to go by.

**Radio**, Listen: `tune {hz, mode}`. Look: `state` (`hz`, `mode`, `sending`). **Settings**, Listen: `memory_add {hz, mode, name}`. **Scanner**, Listen: choose HF aircraft.

## On the web page

The same six lists, buttons and wording. Search is the box at the top there, over every list, and on a wide screen the country, language and hours in every row. On a phone the frequency goes under the name.

## It never

Transmits, moves the radio by itself, or needs the internet.

**Credits** for the lists (EiBi, Ofcom, FCC, with their exact words from maps/station-data.md) are in Settings, System, About, Licences, and at the foot of the web page's Broadcasts.

## From OpenX6X00

- **As it is:** Local, Global, Special and Aircraft, their rows and order, the filters, on air or all, countries, kinds, opening a station's frequencies, quick turning, the row the radio is on, the refresh on the minute, returning to the row you came from. `src/broadcasts.c` and `src/special_stations.c` have the rules and tests.
- **Refined:** The middle button is what you've chosen, everywhere (owner, 31 December). To make room, Group is gone and the countries are a list of their own under List. Show in Special and Aircraft never did anything there, so it made way. Save channel is **Memory / Save**, on one press with no name to type (Rename is in Memories). MW is AM in Local, because that's the button on top of the radio. HF Air Band was an app of its own and is the fourth list. Its headings say what they are, with the code at the right. Days have a column, so the hours line up. In words where the picture has "+2", "MW" and "SW", UTC beside every time, and a second status line that says what the dot means. "On air" everywhere, for "on the air". The ring passes over headings. The inner ring picks a frequency without opening the list. No message after tuning, because the frequency is right above. Minutes past the hour ("x05,x35") are out of the names and in the status line.
- **Left out:** the locator row and Update button (Settings has both). The pop-up list of the day's stations on the main screen (the name at the top left does it).

## Not certain

The bars are worked out, not measured: a hill in the way isn't known. How 300 rows scroll on the real radio's processor hasn't been tried.
