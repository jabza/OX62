# CB channels

**Its reason:** CB goes by channel number, not by frequency. This turns the radio into a CB receiver: pick a channel with the big knob, and see which of them somebody is talking on. Decided by the owner on 31 December (an app of its own, not a list in Scanner, Broadcasts or Bands).

The pictures, in `docs/images/page-two.png`, are binding for the look. **Frame:** as Broadcasts, with a strip of bars over a shorter list.

## The screen

- **Header.** Left: "CB CHANNELS", then the channel plan ("Europe"). Right: "40 channels", or "Scanning", or "Stopped".
- **The strip** (y 158 to 228): one bar for each channel, in the order of their numbers, as tall as its signal. Numbers under 1, 5, 9, 14, 19, 23, 27, 31, 35 and 40, and always under the one you're on, which is `sel_text` on `sel_bg`. With Germany's 80 the bars are half as wide, and the numbers are 1, 10, 20 and so on.
- **What the bars are made from:** the spectrum, 384 kHz wide around the channel you're on. A bar is the strongest of the bins within 4 kHz of the channel, over the quiet level. That covers the channels up to 185 kHz away: from 19, channels 4 to 36. The others keep what the last scan saw, dimmer, and fade away after 5 minutes. Status, second line: "The bars show who's talking on 4 to 36. The rest are from the last scan." Before any scan: "... Scan shows the rest."
- **The list,** five rows of 27 px: channel (right edge 3, `accent`), frequency (right edge 15, `accent`; a fourth and fifth decimal only for the UK's own channels), what it's used for (19, `text`), last heard (right edge 58: "now", a time, or "ignored"), strongest (right edge 74). The row of the channel you're on has the `near_bg` ground, the mark for "you're here" (`broadcasts.md`). Times are your own, as in Scanner.
- **The frequency bar** says "CB 19" at its left, as it does for any station's name.

## Buttons: the same middle three as Scanner

| | 1 Channels | 2 | 3 Listen to | 4 Ignore | 5 Memory |
|---|---|---|---|---|---|
| Usual | the plan: your country's own first | **Scan**, Start | the chosen channel | the chosen channel | **Save** |
| Looking | the same, and it stops | Skip, dimmed | the same | the same | Save |
| On air | the same | **Skip**: on to the next | the same | the same | Save |
| Stopped, because you listen to one | the same | **Scan**, Carry on | the same | the same | Save |

- **Listen to** goes to the chosen channel and stays there; a press of the double knob is the same. On the channel you're on, it stays where it is. This is also how you stop the scan. So does turning the big knob.
- **Ignore** is for a channel with noise that never stops. It then says **Use again**. Kept until you switch off, as in Scanner.
- **Memory, Save** names it "CB 19".
- There is no button for the mode: AM/FM and SSB on the front do that, and it stays for the next channel you go to. A channel that allows only one mode gets that one: "Channel 45 is FM only."

## Knobs

- **Big knob:** one channel a click, in the order of the numbers, and you hear it at once. It stops at the first and the last. This is the only app where the big knob doesn't tune freely: that's what a CB set does. For tuning freely, leave the app: you stay on the frequency.
- **Outer ring** chooses a row. **Press** is Listen to.
- **Inner ring:** fine-tune, 10 Hz a click, up to 2 kHz either way, for voices that sound too high or too low in SSB. Status left: "Fine-tune +120 Hz". The next channel starts at 0 again.
- **BAND, A/B, FST:** as always. BAND closes the app, because you've left CB.

**Opening it changes nothing.** If you're on a CB frequency, that's the chosen row. If not, it's the channel you used last, 19 the first time, and the strip is empty until you go to a channel. Status: "The radio isn't on CB yet. Listen to goes to channel 19." The first click of the big knob goes to that same chosen channel, whichever way you turn; every click after it is the next one. Leaving it, you stay where you are.

## The plans

From OpenX6X00 `src/cb.c`, with the regulators' documents it names. Take the table and the CB half of its test, `tools/aerocb/aerocb_test.c` (add what it lacks of: every plan's first and last channel, 23 to 25, and the channels with one mode).

| Plan | Channels | Mode at first | Others |
|---|---|---|---|
| Europe | 1 to 40, 26.965 to 27.405 MHz | FM | AM, USB, LSB |
| UK | 1 to 40, 27.60125 to 27.99125 MHz | FM | none |
| Germany | 1 to 40 as Europe, 41 to 80 at 26.565 to 26.955 MHz | FM | AM, USB, LSB; 41 to 80 FM only |
| USA | 1 to 40 as Europe | AM | FM, USB, LSB |
| Australia | 1 to 40 as Europe | AM | USB, LSB; 11 is AM only and 16 LSB only |
| Poland | 1 to 40, 5 kHz below Europe's | AM | FM, USB, LSB |

In every plan but the UK's, channel 23 is out of step in frequency (above 25). The knob and the strip go by the numbers all the same. **Used for:** 9 "Emergency", 19 "The road" (USA "Highway"), Australia 11 "Calling, AM" and 16 "Calling, LSB".

The first plan comes from the country your grid square gives: Germany, UK, Poland and Australia their own, the USA, Canada and Mexico the USA's, everybody else by their part of the world: Europe and Africa Europe's, the Americas the USA's, Asia and the Pacific Australia's. Button 1 starts there and goes through the rest.

## Scanning

Scanner's engine and its Auto level (`scanner.md`), on this plan, going on after 5 s of quiet. New: it looks at the spectrum first. Two looks cover all 40 channels (three for Germany's 80), so a round takes well under a second instead of 6, and only a channel that shows something is tuned to and listened to. A channel counts as busy only when the meter there says so too, because one strong station also lifts its neighbours.

It's Scanner's service, with the list `cb`. The list isn't on Scanner's own Scan button: this app is where CB is.

## Sending

Nothing special: TX allowed decides, as everywhere. With "Ham bands" the talk button gives the usual message, because CB isn't a ham band. The app says nothing else about it. While the radio sends, the knob doesn't change channel.

## Data and actions

- **Stations** has the plans: Look `cb {plan}` {`plan`, `name`, `own` (yes or no), `channels` [{`n`, `hz`, `mode`, `modes`, `used_for`}, …]}, `cb_plans`. `here` and `name` answer "CB 19", kind `cb`, for a frequency within 1 kHz of a channel of your country's plan, so the main screen says it too. `find` finds "CB 19".
- **Scanner:** Look `cb` {`plan`, `channels` [{`n`, `dbm`, `seen` (UTC), `heard` (UTC), `peak_dbm`, `ignored`}, …]}, a few times a second while the app is open. Listen `list {name: "cb", plan}` and the rest as in `scanner.md`.
- **MCP** may use all of it: "Is anyone on CB?"
- **Remembered:** plan, mode for each plan, the last channel, for good.

**On the web page:** the strip, the list and the buttons; press a bar to go there.

**It never** transmits by itself, or changes a setting about sending.

**From OpenX6X00:** the plans, the channel knob, Save and Scan. **New:** the strip, and the quick scan. **Left out:** the Knob button (Channels or Free), as leaving the app does the same; the Mode button, as the front of the radio has it; and the export sets' bands A, B, D and E, which are no country's channels. The main screen tunes there all the same.

## To prove on a real radio

Whether a weak voice shows in the bars at 750 Hz a bin. How far a strong station lifts its neighbours. Whether two looks a round really take well under a second (the first two packets after a tune can still be old, `maps/radio-chip.md` 6.1).
