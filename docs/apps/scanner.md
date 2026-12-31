# Scanner

**Its reason:** it listens while you do something else, and stops when something is on air.

**Frame.** The same as Broadcasts. The top bar and the frequency bar stay; the frequency bar is the same as on the main screen, with the band or the station's name at its left, never the app's. Below, on 800 x 480: a header line (y 138), a gap that can hold small column headings or a thin progress line (y 152 to 170), a list of seven rows of 30 px (y 172 to 387, 770 px wide), a status line (y 398), a second one when needed (then at y 389 and 411, under rows of 29; `maps/ui-parts.md` has the exact places), and the five buttons. List and header type is 10 px a character, status type 9 px, so one column of a sketch is 10 px. `[ ]` marks the chosen row, drawn with `sel_bg`, `sel_border` and `sel_text`. Colour roles are the theme's own names. Nothing is told by colour alone, so 1-bit works. Pressing a dimmed button shows the reason as a small message; the reasons are listed below.

## Screens

Stopped on a signal:

```
+------------------------------------------------------------------------------+
| SCANNER   Scanning airband                                 Stops at Auto, S4 |
| Heard so far                                                                 |
|..............................................................................|
|[ now      121.500 MHz AM    Emergency                        S7     3 times ]|
|  00:13    119.725 MHz AM                                     S6    14 times  |
|  00:11    118.500 MHz AM    Tower                         S9+10    22 times  |
|  23:58    127.825 MHz AM                                     S5      1 time  |
|  23:41    135.375 MHz AM    Volmet                           S8     ignored  |
|                                                                              |
|                                                                              |
|..............................................................................|
| On air: 121.500 MHz. Goes on after 5 s of quiet           47 of 760, round 3 |
+---------------+---------------+--------------+---------------+---------------+
|      Scan     |      Skip     |   Listen to  |     Ignore    |      Wait     |
|    Airband    |               |    121.500   |    121.500    |      5 s      |
+---------------+---------------+--------------+---------------+---------------+
```

Looking (the choice stays where you left it):

```
+------------------------------------------------------------------------------+
| SCANNER   Scanning airband                                 Stops at Auto, S4 |
| Heard so far                                                                 |
|..............................................................................|
|[ 00:14    121.500 MHz AM    Emergency                        S7     3 times ]|
|  00:13    119.725 MHz AM                                     S6    14 times  |
|  00:11    118.500 MHz AM    Tower                         S9+10    22 times  |
|  23:58    127.825 MHz AM                                     S5      1 time  |
|  23:41    135.375 MHz AM    Volmet                           S8     ignored  |
|                                                                              |
|                                                                              |
|..............................................................................|
| Scanning 122.250 MHz                            77 of 760, round takes 2 min |
+---------------+---------------+--------------+---------------+---------------+
|      Scan     |      Skip     |   Listen to  |     Ignore    |      Wait     |
|    Airband    |               |    121.500   |    121.500    |      5 s      |
+---------------+---------------+--------------+---------------+---------------+
```

Just opened, nothing heard:

```
+------------------------------------------------------------------------------+
| SCANNER   20m voice, 14.101 to 14.350 MHz                        Stops at S5 |
|                                                                              |
|..............................................................................|
|                                                                              |
|                                                                              |
|                                                                              |
|                              Nothing heard yet                               |
|                                                                              |
|                                                                              |
|                                                                              |
|..............................................................................|
| 83 frequencies, 3 kHz apart. Press Start                                     |
+---------------+---------------+--------------+---------------+---------------+
|      Scan     |     Start     |   Listen to  |     Ignore    |      Wait     |
|   This band   |               |              |               |      5 s      |
+---------------+---------------+--------------+---------------+---------------+
```

**The list** is what it has heard, one row for each frequency, the latest at the top. It holds 100; the oldest go first, but never one you ignore.

| Column | Starts, width (characters) | Side | Colour |
|---|---|---|---|
| Time last heard, local, or "now" on the row that is on air | 0, 5 | left | `text_dim`; "now" `ok` |
| Frequency, "121.500 MHz", a fourth decimal in every row as soon as one needs it | 9, 11 | right | `accent` |
| Mode, "AM", "USB", "WFM" | 21, 4 | left | `text_dim` |
| Name, from the memory or the Station names service | 27, 28 | left | `text` |
| Strongest, "S7", "S9+10" | 56, 6 | right | `text` |
| "1 time", "14 times", or "ignored" | 66, 8 | right | `text_dim` |

A row you ignore is all `text_mute`. The chosen row is all `sel_text`.

**Header.** Left: "SCANNER" (`text_head`), then what is being scanned (`accent`): "Scanning memories", "Scanning airband", "Scanning HF aircraft, Europe", "Scanning 40m Morse". While it isn't scanning only the name, for This band with its edges. Under it, at y 148, "Heard so far" (`text_dim`) as soon as there is something, because the list is what it has heard, not a list to choose from first. Right: the level that stops it, "Stops at S5", or "Stops at Auto, S4" where S4 is what Auto works out to here, or "Stops at Auto, learning" until it knows.

**The signal meter in the top bar** gets a thin `text_value` line at that level while Scanner is open. This takes the place of a second meter.

## The five buttons

Decided by the owner on 31 December: Pause is gone, and what you choose in the list has its own button in the middle. `docs/images/morse.png`, 3.

| | 1 Scan | 2 | 3 Listen to | 4 Ignore | 5 Wait |
|---|---|---|---|---|---|
| Before you start | steps what it scans | **Start** | the chosen row, dimmed while the list is empty | the chosen row | steps |
| Looking | the same, and starts again with it | Skip, dimmed | the same | the same | steps |
| On air | the same | **Skip**: on to the next | the same | the same | steps |
| Listening, because you chose one or turned the big knob | the same | **Carry on**: from the next one | the same | the same | steps |

- **Scan** steps through Memories, This band, Airband, HF aircraft. This band is missed out while you're tuned to airband, because it would be the same thing.
- **Listen to** goes to the chosen frequency and stays there; a press of the double knob is the same. On the row that's on air it stays where it is. This is also how you stop the scan. So does turning the big knob.
- **Ignore** works on the chosen row and shows its frequency: the scan won't stop there again. If that's the one on air, it moves on. On a row already ignored it says **Use again**. Dimmed with nothing in the list.
- **Wait** is how long it must be quiet before it moves on: 2 s, 5 s, 10 s. It starts on 5, long enough for a reply.

| Scan | What it scans | Mode | Step |
|---|---|---|---|
| Memories | Every memory the radio can receive, in the order of the Memories app | each memory's own | |
| This band | The part of the band you're in, as on the coloured strip: Morse, digital or voice. On a broadcast band or FM radio, all of it. In the grey beacon part, the next part up | the one you're in | Morse 0.5 kHz, LSB and USB 3, AM 5 (below 1.8 MHz 9, or 10 in the Americas), FM 10, FM radio 100 |
| Airband | 118.000 to 136.975 MHz | AM | 25 kHz |
| HF aircraft | The list in Broadcasts > Aircraft, for the area chosen there | USB | |

A list never has more than 1,000 frequencies: This band doubles its step until it fits. Birdies are skipped (within 1 kHz), except in Memories.

## Knobs and other buttons

- **Outer ring** chooses a row. When it stops on a signal, the choice jumps to that row, unless you turned the ring in the last 10 seconds. **Press** is Listen to.
- **Inner ring** changes the level that stops it: Auto, S1 to S9, S9+10, S9+20. It starts on Auto.
- **Hold** does nothing.
- **Big knob:** stops the scan, then tunes from where it is.
- **BAND:** stops, changes band as always, and Scan becomes This band, or Airband when you land there.
- **AM/FM, CW, SSB, A/B:** stop the scan where it is, then do their usual job.
- **Talking or keying:** blocked while it's looking, so you can't send on a frequency you didn't choose. On air, or while you listen to one, it works as usual and holds the scan there; the quiet time counts from the end of your turn.
- **APP or GEN** ends the scan. The screensaver doesn't: the scan carries on under it.

The speaker is quiet while it looks and comes on when it stops.

## How it decides (service)

Take the engine from OpenX6X00 `src/scan.c` with its test, and these numbers:

- **Each look** ends at the second meter reading after tuning, and lasts at least 120 ms. The first reading can still belong to the frequency before, so it's never used. No reading after 750 ms: go on.
- **A fixed level:** busy when the mean reading is at or above it.
- **Auto:** busy at 10 dB over the quiet level. A frequency's quiet level is its lowest reading, let up 0.5 dB on every visit. New here: if five or more frequencies in the same band are known, it's never taken as higher than the lower quarter of those, so a signal that was there from the start is still found. A first visit with fewer than that known only learns.
- **Once stopped** it stays busy down to 3 dB under the level.
- **In a Morse part** the words read stand in the second status line and the callsign in the name column (`morse.md`, "Morse on the main screen").
- **Start** begins at the frequency you're on if it's in the list, otherwise at the top.

## Status line

| State | Left | Right |
|---|---|---|
| Before you start | "760 frequencies. Press Start". This band: "83 frequencies, 3 kHz apart. Press Start" | |
| Looking | "Scanning 122.250 MHz" | "77 of 760", and once a round has been timed "77 of 760, round takes 2 min" |
| On air | "On air: 121.500 MHz. Goes on after 5 s of quiet" | "47 of 760, round 3" |
| Listening | "Listening to 121.500 MHz" | "47 of 760" |

## Empty, waiting and error

| When | Words | Where |
|---|---|---|
| Nothing heard | "Nothing heard yet" | middle of the list, `text_dim` |
| No memories | "No memories yet. GEN, then Memory, saves one." Start is dimmed | status left |
| This band, but no band here | "There's no band here. Tune to one, or press Scan for something else." Start is dimmed | status left |
| All ignored | "You ignore them all. Choose one, then press Use again." It stops | status left, `warn` |
| Start while transmitting | "Wait until the radio has finished sending." | message |
| No readings for 3 s | "Stopped: the radio chip isn't answering." | status left, `err` |
| The Scanner service restarted | "Scanner stopped and has restarted." | message |

There are no pop-ups that ask anything.

## Remembered

Scan, level and Wait, for good. What it heard and what you ignore, until you switch off, whatever you scan.

## What it borrows

Frequency, mode, filter and the speaker, from the Radio service, with sending blocked while it looks. On closing, everything goes back to how it was. If the last thing you did was Listen to or turning the big knob, you stay there instead. If the service crashes, the Radio service puts it back.

## Data and actions

**Scanner service**

| Field | Type | Unit, values |
|---|---|---|
| `list` | text | `memories`, `this_band`, `airband`, `hf_aircraft` |
| `list_name` | text | ready to show: "20m voice" |
| `from_hz`, `to_hz`, `step_hz` | whole number | Hz; 0 where there's no one range |
| `total`, `position`, `round` | whole number | position and round start at 1 |
| `round_s` | whole number | seconds a round takes, 0 not known |
| `state` | text | `stopped`, `looking`, `on_air`, `listening` |
| `cannot_start` | text | empty, `no_memories`, `no_band`, `all_ignored`, `transmitting`, `no_readings` |
| `hz`, `mode`, `name` | whole number, text, text | where it is now |
| `stop_level` | text | `auto`, `s1` to `s9`, `s9+10`, `s9+20` |
| `stop_dbm` | number | dBm, what stops it here; empty while learning |
| `wait_s` | whole number | 2, 5 or 10 seconds |
| `heard[]` | list | `hz`, `mode`, `name`, `last` (UTC seconds), `peak_dbm`, `times`, `ignored` (yes or no), `live` (yes or no) |

These are on Look `state`; `birdie_search` on Look is null, or {`hz`, `found`, `percent`}.

| Door | Actions |
|---|---|
| Listen | `open`, `close`, `list {name}`, `start`, `stop` (stays where it is, for the big knob and the mode buttons), `carry_on`, `skip`, `listen_to {hz}`, `ignore {hz, on}`, `stop_level {level}`, `wait {s}` |
| Change | `birdie_search {on}`, for the Birdies app (`birdies.md`). It takes the radio for minutes and replaces the list of birdies, so it isn't on Listen, where MCP could start it |

The scan ends when no screen has the app open.

**It needs from others:** Radio: borrow with sending blocked and speaker off, tune (Hz, mode), signal level (dBm) with a running number for each reading, transmitting yes or no, give back or keep. Settings: memories (Hz, mode, name). Station names: name for a frequency, band plan parts (name, kind, from, to), birdies, the HF aircraft list and its area.

## On the web page

All of it, with the same buttons under the list, and the level as a list to choose from. It listens only, so nothing is left out. On a phone the Time and Times columns go under the name.

## It never

Sends anything, records, changes AGC, PRE, ATT or the ATU, or tunes to a birdie.

## From OpenX6X00

- **As it is:** the engine, the quiet speaker while looking, Lock out (now Ignore), Skip, stopping when you touch the big knob, holding while you talk, the "Scan" button in Broadcasts > Aircraft that opens this app on that list.
- **Refined:** one page of buttons instead of two. The heard list fills the screen in the normal type size, with one row a frequency and how often, because an evening on airband filled OpenX6X00's list with repeats. No second meter or second frequency, as both are already above. The level moved to the inner ring, like a squelch. Auto finds signals that never stop. This band skips the beacon part, where OpenX6X00 scanned a single frequency.
- **Left out:** Speed (one radio has one right speed), Pause (Listen to and the big knob stop it), Clear (switching off does it, and Use again undoes a mistake), stepping by hand (that's what Memories and the big knob do), and CB on the Scan button: the CB channels app has it, with this service's engine (`cb-channels.md`).

## To prove on a real radio

Whether the microphone's talk button can be blocked while it looks (section 14 of the design). If it can't, the scan holds on the frequency it's on instead. How soon the meter follows a tune. At 0.15 s a look, a round of airband takes about 2 minutes, so short calls will be missed. If that's too slow, the next step is to look for peaks in the spectrum, which shows many channels at once. Airband here has only 25 kHz channels; most European ones are 8.33 kHz apart, and two in three of those aren't in the list.
