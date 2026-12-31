# The main screen

**Its reason:** where you are, how strong it is, what is around it, and the settings you touch most, without a menu.

Written from `DESIGN.md` (sections 4 to 7), `playback.md`, `maps/ui-parts.md`, `maps/decisions.md` and the pictures. Where they differ, decisions win. What is in another spec isn't repeated: Playback in `playback.md`, the messages in `messages.md`, the Morse box in `morse.md`, sentences in `notices.md`, every setting in `settings.md`.

## 1. What is on it

| Part | Where | Shows |
|---|---|---|
| Three top panels, frequency bar | `ui-parts.md` | the same on every screen |
| Spectrum | y 116, `display.sp_size` percent of the 267 dots it shares with the waterfall (33 is a third: 89) | the line, its fill, held peaks, grid |
| Scale | 26 high, under the spectrum | a number at every round frequency that fits |
| Band strip | 18 high, under the scale | the ham plan of your part of the world |
| Waterfall | from there to y 427 | newest at the top. Outside the ham plan there is no strip, and it starts right under the scale (y 231), as in `station-names.png` |
| Grid | in the spectrum | a line up at each number of the scale (`grid`, 60 %) and three across at quarters of the height (35 %), as in `main-screen.png`. "Both" adds the ones up to the waterfall (40 %) |
| Sound view | x 590, 204 wide, from 6 under the top of the waterfall to y 382 | off on a new radio. What you hear, as a graph, a waterfall or both, from 0 to as far as the filter lets through. Names and Morse words then stop left of it |
| 3D | scale y 121, strip y 152, picture y 170 to 427 | the size of the spectrum changes nothing here |
| Two knob boxes | x 6, y 352 and 390 | volume knob, double knob. **Signed off: exactly as in `ui-parts.md`** |
| Names on the band | two lines under the strip | section 5 |
| Words of Morse | `morse.md` | beside the knob boxes |

- Tuning moves the picture under the red line. With **View** on Fixed the line moves, and the picture jumps when it is 40 % of the width from the middle.
- **Words that are a little too wide for a button** stand a dot closer together ("Noise reduction", "Hold to record"); only when that isn't enough are they cut. The same function serves the rows of Settings.
- **1-bit:** Morse letters that aren't sure are dotted, as there is no paler ink. "Starting the radio..." has paper behind it, or the grid's dots would run through it.
- **Nobody has sent a line yet:** "Starting the radio..." in the middle of the spectrum. **The chip doesn't answer:** picture and meter are empty, and the message of `notices.md` says why.
- **Sending:** the signal panel shows power and match, TX stands where RX would, and a sender from the web page takes the name's place in red.

## 2. The five buttons

GEN, KEY, MSG, DFN and DFL each show a row. The row stays until another is chosen. A press of the same button again changes nothing. GEN from anywhere is back to the main screen with GEN's row.

| Row | 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|
| GEN | AGC: Auto, Slow, Fast, Off | PRE: On, Off | ATT: On, Off | Waterfall: 2D, 3D | Memory: Save VFO |
| KEY | Speed: 18 wpm | Tone: 600 Hz | Chat: Open | Tone volume: 30 | Break-in: 200 ms |
| MSG | the five messages, `messages.md` | | | | |
| DFN | Noise reduction: On, Off | NR strength: 20 | Noise blanker: On, Off | NB strength: 10 | Notch: On, Off |
| DFL | Default and its width | the second preset | the third preset | Filter width | Filter shift |

- **On** in DFN and the chosen preset in DFL are lit (`sel_*`). PRE and ATT aren't: they have tags at the top.
- What is off, the presets not chosen and Save VFO have their second line in `text_mute`.
- **A button with a number** gives the number to the inner ring: the button is lit, and the name and value stand in the double knob's box. That goes on until GEN is pressed, another number is chosen, or the outer ring is turned, which chooses from its own list again.
- **Saving a memory:** "Saved to Memories."
- **Chat** opens the Morse app in its Chat. Until that app is there it is dimmed: "The Morse app isn't here yet."

### The presets

| Mode | 1 | 2 | 3 | Width by | Shift |
|---|---|---|---|---|---|
| LSB, USB | Default | DX | Crowded | 100 Hz | yes |
| The -D modes | Default | PSK | WSPR | 100 Hz | yes |
| CW, CW-R | Default | Crowded | Weak | 50 Hz | no |
| AM, SAM | Default | Crowded | Weak | 500 Hz | no |
| FM | Default | Narrow | Weak | 500 Hz | no |
| FM radio | Default | Crowded | DX | 1 kHz | no |

- The width under each preset is worked out from `filter.GROUP.N`, so one changed in Settings shows here.
- **Width** keeps the middle and moves both edges; at 0 Hz the low edge stays and the high one goes on. **Shift** moves both by 50 Hz and says how far the middle is from that of the preset last used in this kind of mode, or of Default.
- Where there is no shift the button is dimmed: "The filter has to stay centred on the signal."
- Radio knows the limits. What the screen shows is what Radio says; only while a turn is being answered it shows what was asked.

## 3. The volume knob

A press steps through **Volume** (0 to 100), **Squelch** (0 is "Off") and **RF gain** (0 to 100). Holding it turns MCP on or off: "MCP is on." / "MCP is off."

**Muted** (from the hand microphone or the web page): "Volume Muted". A turn of the knob ends it and changes the volume.

## 4. The double knob

The outer ring chooses, the inner ring changes. The same six in every mode, in this order, not round:

| | Shows | A click | From, to |
|---|---|---|---|
| Zoom (starts here) | ×4 | twice or half | ×1 to ×32 |
| Filter width | 2.5 kHz | as in the table above | what Radio allows |
| RIT | 0 Hz, +50 Hz, -50 Hz | 10 Hz | what Radio allows. Zero again when you tune |
| TX power | 5 W, 2.5 W | 0.1 W | 0.1 W to the limit in Settings, 8 W at most |
| Memories | Sunday net | the next one, and the radio jumps there; round at the end | |
| Brightness | 70% | 5 | 5 to 100 % |

- **Turned quickly**, a number with more than 50 steps goes 5 steps a click, as in Settings.
- **Memories** begins from the one the radio is on. On none of them it says how many there are ("7 saved"), and the first click takes the first or the last. None at all: "None saved". A long name is cut.
- **A press** opens and closes Playback. The inner ring is Playback's while it's open.

## 5. Names on the band

One question to Stations: who is between these frequencies. Each kind has its switch in Settings, Display, Marks.

| Switch | Kinds | Colour |
|---|---|---|
| Station names | local, broadcast, volmet, utility, special, aircraft | `text` |
| Memories | memory | `accent` |
| Activity | activity | `warn` |
| Calling frequencies | calling, digital | `text_dim` |
| Birdies | birdie | "Birdie", in `err`; the last to get room |

- A thin line stands at the frequency, from the coloured strip down, the name right of it (left at the right edge), role `strip`, on the ground of the knob boxes. The names begin 3 dots under the strip. Two rows. **A name with no room isn't drawn at all, and neither is its line** (owner, 31 December: "if you can't show the label, don't show the line"). It comes when you zoom in or tune closer.
- **Every line looks the same** (owner, 31 December): one dot wide, with one dot of dark on both sides all the way down.
- **Nothing lies over the red line.** A name that would cross it goes to the other side of its own line, or to the second row. The station you're tuned to has the red line as its own: its name stands right beside it.
- Memories get room first, then stations, activity, calling frequencies; of the same kind the one nearest to where you're tuned.
- The name in the frequency bar isn't written a second time.
- Nothing is asked again while you tune inside what was already asked for. Once a minute it is asked again, as stations come and go.

## 6. The small line

A red dot, the same as on the Record button, only while a recording runs, at the left end (owner, 31 December: a dot, not REC). With RX only on there is no SPL or XIT, and while sending no RIT, so there is always room. TRAINER stands in RX's place in `warn`.

While a page is in control its name stands under the name at the left: "Phone is in control".

## 7. What the screen asks for

| Door | What |
|---|---|
| Radio Listen | `filter`, `rit`, `tune`, `mute`, `nudge` |
| Settings Change | everything else on the rows and knobs |
| Sound Listen | `play`, `play_stop`, `record`, `record_stop` |
| Sound Send | `message_send`, with the press that began it |
| Morse Listen | `read {on}`, while it's on the main screen in CW with Morse text on |
| Stations Look | `names {from, to, kinds, max}` |

Nothing on this screen but a message, the talk button and holding ATU can lead to sending. Playback, the knobs, KEY's row and the names never do.

## 8. When something is missing

- **A service restarts:** what it said stays until it's back. A press that can't be answered shows its sentence.
- **Nonsense from a service** is shown as nothing, never as a wrong number.
- **Sound gone:** MSG's five are dimmed, "Sound is restarting."; Playback goes back to live.
