# Playback

**Its reason:** hear, see or save what you just missed. Everything about what you **hear** is here; MSG is only what you **send**.

Decided by the owner on 31 December. This page wins over any other page.

## 1. The menu

Main screen only. **A press of the double knob toggles it.** It is a row of five buttons, the second knob box, and a line; the rest of the main screen stays. Picture: `docs/images/playback.png`.

| Button | First line | Second line | Press |
|---|---|---|---|
| 1 | Last minute | Save | the whole ring becomes a recording. "Last minute saved in Logbook." Changes nothing about what you hear. With less than a minute in the ring, what there is. Under 3 s: "Nothing to save yet." |
| 2 | Record | Off, or how long, "0:42" (`sel_*`, a dot in `err`) | starts, stops |
| 3 | Recordings | Open | closes the menu and opens Logbook at Recordings. GEN there returns to the main screen, as everywhere |
| 4 | Skip back | 10 s | 10 s further back, to the start of the ring at most, and plays from there |
| 5 | Back to | Live | live, the menu stays. Dimmed while live |

- **Opening changes nothing**: still live, no sound borrowed, no gap. The owner asked for exactly this.
- **A press of the knob that closes the menu stops and saves any recording, and goes to live** (owner, 31 December): "Recording saved in Logbook."
- **A front button or opening an app** also closes the menu and goes to live, but a recording goes on, so you can use DFN or an app meanwhile. With a recording running and the menu closed, a press of the knob on the main screen stops and saves it, and does not open the menu. So a press of the knob always ends a recording.
- **Knob box**: "Playback Live" or "Playback -12 s". **Line**: box x 278, y 390, 516 x 30; "-60 s", the track, "LIVE". The track is dim where the ring holds nothing, or a picture with no sound.
- **Inner ring**: 1 s a click, 5 s when turned quickly, 0 to 60 s. From live, the first click back starts playing. While turning, the picture follows at once and the sound starts 150 ms after the last click, so it doesn't chatter. **Outer ring**: nothing while the menu is open. After closing, both rings are as before.
- **Live again**, with the menu open: button 5, the end reached, a change of frequency, mode, band or VFO, or anyone sending.
- No holds. MCP cannot open it: it uses `record`.

## 2. The ring

- **Sound** keeps 60 s of `ox62.radio`, 48 kHz mono 16 bit, 5.8 MB, in memory only. It is never written to the card unless you save it.
- **Display** keeps the same 60 s of spectrum frames: time, centre frequency, span, meter value, about 28 a second. It goes on saving while an older moment is shown. Spectrum, waterfall (2D and 3D) and signal meter are all drawn from the one moment being heard. Clock and frequency bar stay live. Lines from before a tune are drawn at their own frequency.
- Both use CLOCK_MONOTONIC, so sound and picture agree to 50 ms.
- **Speaker and wired phones**: playing borrows the speaker from Radio (chip bit 3, `radio-chip.md` 10.3). The receiver's sound then doesn't reach Linux, so the ring gets a marked hole, and decoders and a running recording get silence of the same length. Skipping about inside the ring keeps the loan; it is given back within 100 ms of going live.
- **Bluetooth and the web page**: the ring goes on filling. Normal speed, no catching up. Each browser has its own place in the ring and never touches the speaker. A place that falls off the old end moves up with it.
- While sending there is no receiver: a hole too.

## 3. Recording what you hear

- **Record starts 5 seconds before the press.** The button starts at 0:05.
- **Gone back, it starts at the moment being heard**, up to 60 s ago, goes to live at once, and carries on.
- A hole in the ring becomes half a second of silence in the file, not its full length. The same for Last minute.
- Sound records `ox62.radio`: after the filter, before the volume. So the volume can be down, and your own sending isn't in it.
- WAV, mono, 24 kHz, 16 bits, as Sound has built it: 173 MB an hour, so 100 hours are 17 GB. It needs no encoder while you listen, and a file cut off by a power cut can be made whole. The file's name says when (your own time), frequency in kHz and mode: `2026-12-31 0014 14205 USB.wav`.
- It goes on when you tune, press a front button or open an app; the name keeps where it began. The red dot stays in the frequency bar.
- It stops at a press, when switching off, or with 500 MB left on the card: "The card is nearly full, so recording stopped."

## 4. Recordings, in Logbook

```
+------------------------------------------------------------------------------+
| LOGBOOK   Recordings                                      24 GB free         |
|..............................................................................|
| [  31 Dec 00:14   14.205 MHz   USB   0:42   20m                             ]|
|    30 Dec 21:03    6.070 MHz   AM    3:10   Channel 292                      |
|    30 Dec 20:47  121.500 MHz   AM    0:09   Emergency                        |
|                                                                              |
|..............................................................................|
+---------------+---------------+--------------+---------------+---------------+
|      List     |      Add      |     Play     |     Delete    |     Record    |
|   Recordings  |   Name, note  |              |               |               |
+---------------+---------------+--------------+---------------+---------------+
```

Columns: date and time 3, 13; frequency 17, 11, right; mode 31, 4; length 37, 5, right; name 45, 28. Newest first. `text`, the frequency in `accent`, the name in `text_dim`. **Play** plays the chosen one; a press of the double knob is the same. While one plays, the **inner ring** goes back and forward by 5 seconds and a thin line under the row shows how far. Playing stops the receiver's sound, and stops when you leave, or when anything sends. Delete asks: "Delete this recording?"

Buttons there: 1 List (Contacts, Heard, Recordings, Pictures), 2 Add or Correct, Name, note, 3 Play or Stop, 4 Delete, 5 Record (`logbook.md`, "Adding by hand"). Times in this list are your own, like the file names; the header says "Your time". Only Contacts and Heard are in UTC.

## 5. Data and actions

| Door of Sound | What |
|---|---|
| Look `state` | also `back`: {`has_s` how much the ring holds, `holes` [[from_s, to_s], ...]} for the radio's own output |
| Listen | `play {back_s}` and `play_stop` (live), `record` (starts 5 seconds back, or at the moment being heard), `record {last_s}` (saves the last so many seconds of the ring and stops there), `record_stop`; each answers {`file`} |

`play {back_s}` belongs to the radio's screen and the web page in control; Sound must refuse it from MCP's user. The names are those Sound has built (`src/sound/service.cpp`). While going back, its `state` has `playing` {`past`: true, `behind_s`, `time`}; `has_s` and `holes` are still to be added.

## 6. To prove on a real radio

How quickly the speaker changes over and whether it clicks; whether spectrum packets go on arriving with bit 3 set; how long the first sound takes after live is chosen.
