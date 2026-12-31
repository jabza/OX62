# Flights

**Its reason:** see the planes while you listen to airband.

**Frame.** The same as Broadcasts. The top bar and the frequency bar stay; the frequency bar is the same as on the main screen, with the band or the station's name at its left, never the app's. Below, on 800 x 480: a header line (y 138), a gap that can hold small column headings or a thin progress line (y 152 to 170), a list of seven rows of 30 px (y 172 to 387, 770 px wide), a status line (y 398), a second one when needed (then at y 389 and 411, under rows of 29; `maps/ui-parts.md` has the exact places), and the five buttons. List and header type is 10 px a character, status type 9 px, so one column of a sketch is 10 px. `[ ]` marks the chosen row, drawn with `sel_bg`, `sel_border` and `sel_text`. Colour roles are the theme's own names. Nothing is told by colour alone, so 1-bit works. Pressing a dimmed button shows the reason as a small message; the reasons are listed below. `[ ]` here goes round the row in the list at the right.

## Screen

```
+------------------------------------------------------------------------------+
| FLIGHTS   Within 100 km of IO91WM                      12 aircraft, 20 s ago |
|                            Flight   Type  Altitude     Speed  Distance       |
|..............................................................................|
|           N            [  EZY84PL  A20N 10,300 ft v  302 kt    12 km NE     ]|
|      .---~+~---.          G-XXXX   C172  1,200 ft     96 kt    14 km S       |
|    .'  .-.|.  * `.        BAW123   A35K  9,400 ft ^  310 kt    21 km W       |
|   /  ,'  .+. o `. \       DLH9LH   A321 35,000 ft    451 kt    38 km E       |
|  |--+---+-@-+---+--|      RYR42XY  B738    ground     14 kt    44 km NE      |
|   \  `. * `+'  ,' /     ! XYZ1234  E190 22,150 ft v  402 kt    57 km SE      |
|    `._ `--|--' _.'        4CA2B1        37,000 ft    468 kt    83 km N       |
|..............................................................................|
| EZY84PL, G-UZHC, AIRBUS A-320neo                                     1 of 12 |
| Heading SE, down 900 ft a minute, squawk 2037                adsb.lol (ODbL) |
+---------------+---------------+--------------+---------------+---------------+
|     Range     |               |              |               |    Airband    |
|     100 km    |               |              |               |      Off      |
+---------------+---------------+--------------+---------------+---------------+
```

**The plot**, left, 215 x 215 px. North is up and you're in the middle. Three rings at a third, two thirds and all of the range (`text_mute`), each with its distance in small type at the bottom, and an "N" at the top (`text_dim`).

- An aircraft is a dot of 5 px with a 12 px line the way it's flying, `accent`. On the ground: `text_mute`, no line. Emergency: `err`, in a box. The chosen one: `text_head`, 9 px, in a ring.
- **Low and near** (within 30 km and under 10,000 ft, or on the ground there): `text_value`, with a thin ring. These are the ones you're likely to hear.
- Names beside the dots in small type: the chosen one always, then the nearest first, leaving out any that would cover a name or a dot already there.

**The list**, right, 530 px, nearest first:

| Column | Starts, width | Side | Colour |
|---|---|---|---|
| "!" for an emergency | 24, 1 | left | `err` |
| Flight number, else registration, else its 6-character code | 26, 8 | left | `text`; low and near `text_value`; emergency `err` |
| Type, "A20N" | 35, 4 | left | `text_dim` |
| Altitude, "10,300 ft", or "ground" | 40, 9 | right | `accent` |
| Climbing or descending more than 200 ft a minute: an arrow up or down | 50, 1 | left | `text_dim` |
| Speed, "302 kt" | 53, 6 | right | `text_dim` |
| Distance, km or miles as in Settings | 61, 7 | right | `text` |
| Direction from you: N, NE, E ... | 69, 2 | left | `text_dim` |

The gap has these headings in small type (`text_head`). Altitude is always in feet and speed in knots, because that's what you hear on airband. Anything not known is left empty.

**Header right:** how many, and how old. **Status,** two lines on the chosen aircraft: flight, registration, type in full; then heading, climb or descent, and squawk. After it, for low and near: "Low and near: listen on airband." and for an emergency, `err`: "EMERGENCY, squawk 7700". The credit "adsb.lol (ODbL)" is always at the right of the second line, `text_mute`.

## The five buttons

| 1 | 2, 3, 4 | 5 |
|---|---|---|
| **Range** 25, 50, 100, 200, 400 km (15, 30, 60, 120, 250 miles) | empty | **Airband** Off, On |

**Airband** On goes to airband, where you last were. The first time after the radio is switched on, a message says: "Every airport has its own frequencies. Scanner, Airband finds them for you." Off goes back to the frequency and mode you came from. It's lit whenever the radio is on airband, however it got there; if it doesn't know where you came from, it goes to your last ham band. It says "Wait until the radio has finished sending." while you're sending.

## Knobs and other buttons

- **Outer ring** chooses an aircraft. It stays chosen while the list moves, until it's out of range; then the nearest is.
- **Inner ring** changes the range, both ways.
- **Press** and **hold** do nothing: there is nothing to tune to, and everything known is on the screen.
- **The big knob, BAND and the rest** work as always, so on airband you tune with the planes in view.
- **APP** goes to the apps menu, **GEN** to the main screen.

## How it asks (service)

- Only while a screen or a web page has the app open, and not under the screensaver. At once when opened, then every 60 seconds, and every 3 minutes after 3 hours open. The service allows 500 a day for each home, so OX62 counts: the count is kept over a restart and begins again at 00:00 UTC. After 300 it asks every 3 minutes, whatever the hours. At 480 it stops: "That's all adsb.lol gives in a day. More after 00:00 UTC."
- It asks around your position rounded to 0.1 degree, 8 km wider than the range, and works out the distances on the radio from the exact one. A wider range asks again at once, but not within 10 seconds of the last time.
- A position older than 60 seconds isn't shown. 200 aircraft at most, the nearest. An answer over 4 MB is refused.
- Too many requests: it waits as long as the service says, or 15 minutes. Refused: 1 hour, doubling to 24.

## Empty, waiting and error

In the middle of the list, `text_dim`; the plot shows its rings.

| When | Words |
|---|---|
| Asking for the first time | "Looking for aircraft..." |
| None | "No aircraft within 100 km. Only those a volunteer's receiver can hear are shown." |
| No grid square or GPS | "Choose your town first, in Settings, System, Grid square." |
| No Wi-Fi | "Join a Wi-Fi network in Settings, Connect." |
| No answer | "No answer from adsb.lol. Trying again in 1 minute." |
| Too many requests | "adsb.lol is busy. Trying again in 15 min." |
| Refused | "adsb.lol refused. Trying again in 1 hour." |

With aircraft already listed, they stay, the header's age counts on in `warn`, and the words go in the first status line. After 5 minutes the list is emptied, because planes have moved 70 km by then.

If its part isn't up yet or has restarted: as in notices.md, section 5. The app asks no questions.

## Remembered

The range, for good. The chosen aircraft, where Airband goes back to, and that its message has been shown, until you switch off.

## What it borrows

Nothing. Airband is somewhere you chose to go, so you stay there when you leave the app.

## Data and actions

**Flights**, Look `aircraft`, sent again when it changes:

| Field | Type | Unit, values |
|---|---|---|
| `range_km` | whole number | km |
| `updated` | whole number | UTC seconds, 0 for never |
| `state` | text | `asking`, `ok`, `no_place`, `no_internet`, `no_answer`, `busy`, `refused` |
| `again` | whole number | UTC seconds of the next try |
| `credit` | text | "adsb.lol (ODbL)" |
| `list[]` | list | nearest first |
| ... `id`, `call`, `reg`, `type`, `name` | text | the 6-character code, flight, registration, short and full type |
| ... `lat`, `lon` | number | degrees |
| ... `km`, `bearing` | number | km, degrees from north, from your exact position |
| ... `feet`, `on_ground` | whole number or null, yes or no | ft |
| ... `knots`, `track`, `feet_a_minute` | whole number or null | kt, degrees, ft/min |
| ... `squawk`, `emergency`, `low_and_near` | text, yes or no, yes or no | |

Listen: `open`, `close` (a screen that goes away counts as closed), `range {km}`.

**From others:** Stations `place` (position). Radio `state` (`band`, `hz`, `mode`, `sending`), `band {name: "airband"}`, `tune {hz, mode}`. Settings: units.

## On the web page

The same plot and list, the plot as large as the window allows, and you choose by touching. On a phone the list is under the plot, without type and speed.

## It never

Transmits, moves the radio unless you press Airband, sends your exact position, callsign or grid square, or looks up who's on board.

## From OpenX6X00

- **As it is:** the plot and list side by side, the ranges, the two lines of detail, the credit, the rules for asking and for low and near. `src/dialog_flights.c`, `rootfs/usr/sbin/x6100-flights`.
- **Refined:** names on the plot no longer cover each other. The headings say what the columns are. Feet and knots, as spoken on airband, in place of metres and km/h. The age of the list is always in the header. One button to airband and back.
- **Left out:** Update (it can't ask more often than it does). The degrees after the direction (the plot shows it).

## Not certain

adsb.lol may ask for a key one day; then this app stops until OX62 is updated. Whether the airband sounds good enough next to Wi-Fi needs a real radio.
