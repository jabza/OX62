# Noise finder

**Its reason:** noise from things at home spoils more listening than anything else, and this radio is small enough to carry to where it comes from. Decided by the owner on 31 December.

The pictures, in `docs/images/page-two.png`, are binding for the look. **Frame:** as Broadcasts. Two views, on button 1: **Bands** and **Hunt**.

## Bands: how bad is it, and what is it?

It measures how strong the noise is on each ham band from 160 m to 10 m, in the quietest places between the stations. A pair of bars for each band: before (dark) and now (bright; the chosen one `sel_text`), against S units. In 1-bit the dark one is hatched.

| 1 Show | 2 Measure | 3 Hunt | 4 Read | 5 Before |
|---|---|---|---|---|
| Bands | **Start** the first time, then **Again**; while it measures: Stop | goes to Hunt on the chosen band, shown | Field guide, the page about this kind of noise | **Keep this**: these become the dark bars |

- **Before the first measurement** there are no bars. In their place, three lines in the middle, `text_dim`: "1. Measure shows how strong the noise is on each band." / "2. Keep this remembers it, so that you can compare." / "3. Switch something off at home, and measure again." Keep this and Hunt are dimmed until then: "Measure first."
- **So you can switch things off and see.** Measure, Keep this, switch off the charger, Measure again. Status: "Dark bars: before you switched things on or off. Bright: now."
- The right side says which band is worst and how it was before, what it looks like, and why, with how sure: "Fairly sure", "Perhaps", or "Not sure what it is".
- The outer ring chooses a band; the right side then is about that band. A press is Hunt.

**What it can recognise**, from the spectrum and the sound; each needs a test with made-up noise:

| It looks like | How it knows |
|---|---|
| A switching power supply: a charger, a lamp, a TV or a computer | Humps at even distances, 20 to 200 kHz, that drift slowly |
| Something on the mains: a dimmer, a motor, a bad joint or a power line | A buzz at twice the mains frequency (100 or 120 Hz), over many bands |
| Network over the mains (powerline adapters) | Strong across wide parts, with gaps exactly at the ham bands |
| Broadband on the phone line (VDSL) | Even hiss that starts or stops at known edges |
| Solar panels | A switching supply that is only there by day: it compares with what you kept at night, and only ever says "Perhaps" |
| Clocks in a computer or network box | Steady thin lines that aren't birdies |
| Just nature | Rises evenly towards the low bands, crackles, more at night |

Known birdies are left out, so the radio doesn't blame itself.

## Hunt: walk towards it

A line of the last minute, in S units, with the strength now at the top right. The volume knob works, and you hear the noise itself, in AM.

| 1 Show | 2 Mark | 3 | 4 Read | 5 Band |
|---|---|---|---|---|
| Hunt | a numbered mark where you are now, 1 to 9 | **Clear marks** | Field guide: how to hunt | **Higher**: the same noise on a higher band, where it fades faster with distance and the place gets clearer |

- Status: "Louder: you're getting closer. This is the loudest so far.", "Quieter. It was loudest at mark 3.", "About the same."; compared over 5 seconds, 2 dB or more. Second line, a tip.
- It takes a quiet spot between stations by itself. **The big knob** picks another. **AGC** doesn't matter: it reads the strength, not the sound. PRE off, and ATT on when it goes over S9+20, by itself, with the numbers put right for it.
- The marks go with the line, and stay listed when they leave it: "1 S4, 2 S5, 3 S9".
- **Clear marks** asks: "Clear all 3 marks?" with "The line stays. You can't bring the marks back.", Cancel, Clear. With none it's dimmed: "There are no marks yet."

## Data and actions

Every field and action is in `docs/services.md`, Scanner. MCP may use all of them.

**It can say no:** "Watch is running. Stop it first.", "The search for birdies is running. Stop it first.", "Wait until the radio has finished sending.", "This is the highest band.", "There are nine marks. Clear them first.", "Nothing is measured yet. Try again in a moment."

**Borrows** frequency, mode, filter, PRE and ATT (and the speaker while measuring), with sending blocked; everything goes back on leaving. **Remembered:** the kept measurement, for good, with its date. **Never** transmits, or says it is certain.

**On the web page:** the same, and the bars can be watched there while you switch things off in another room.

**From OpenX6X00:** nothing like it. Its level reading and quiet-level code are Scanner's.

## To prove on a real radio

The numbers compare a radio with itself; they aren't a calibrated measurement, and the app says "about". How well the kinds are told apart with real noise, how close one has to be for a clear peak, and whether the radio's own charger is heard while it's plugged in (then: "Unplug the charger first").
