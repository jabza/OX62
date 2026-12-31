# Go to frequency

**Its reason:** type where you want to go. Without it only the hand microphone could.

It's a card over the screen you're on, opened with **Go to** in the Memories app (owner, 31 December; it was in the row under the apps), or with F-INP on the hand microphone, from anywhere. The frequency bar stays and shows where you are.

```
+------------------------------------------------------------------------------+
|                                                                              |
|                                                                              |
|           +--------------------------------------------------------+         |
|           |                    14.07_  MHz                         |         |
|           +--------------------------------------------------------+         |
|                                                                              |
|           [   1    ]  [   2    ]  [   3    ]  [[  4   ]]  [   5    ]         |
|                                                                              |
|           [   6    ]  [   7    ]  [   8    ]  [   9    ]  [   0    ]         |
|                                                                              |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|     Cancel    |     Point     |    Delete    |               |       Go      |
+---------------+---------------+--------------+---------------+---------------+
```

Card (120, 128), 560 x 288, `dialog` with `control_border`, over the `veil`. Field (145, 150), 510 x 72, `bg`: the number 48 px, `text_value`, centred with its cursor in `accent` and the unit at the right, `text_dim`. Keys 94 x 74, 10 apart, from (145, 236): `row`, chosen `sel_*`, digits 32 px. It opens with key 1 chosen.

While nothing is typed the field shows the frequency you're on, in `text_mute`.

## The five buttons

| | 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|
| Always | Cancel | Point | Delete | | Go |
| Dimmed when | never | there's a point already | nothing is typed | | what's typed isn't somewhere the radio can go |

- **Outer ring** chooses a digit, 1 to 0, and goes round. **Press** types it. **Inner ring** goes between the two rows. **Hold** Delete clears it all.
- **Hand microphone:** digits, the point, CE is Delete, F-INP is Go. F-INP with nothing typed closes it.
- **USB or Bluetooth keyboard:** digits, `.` or `,`, Backspace, Enter, Esc.
- **Volume** works. **The big knob or BAND** closes the pad and tunes. **GEN and APP** close it.
- Used in Settings and in Logbook's forms for numbers too (transverter, addresses, date, time). There button 5 says **Done**, and the unit changes. For a date and a time the dashes and the colon go in by themselves, Point is dimmed, and for a date the unit's place says "year, month, day": 20190503 is 2019-05-03.

## What counts

- You type MHz: `14.074`, `7.1`, `.198`. At most 11 characters, 6 after the point.
- **A whole number that's too big for MHz is read as kHz**, because shortwave stations are listed that way: 6070 is 6.070 MHz. The unit changes to kHz as you type, so you see it.
- The radio goes to 0.1 to 55 and 87.5 to 137 MHz, plus a transverter's range while it's on. Which, Radio says: `bands` on Look has the ends.

| Pressing Go | Then |
|---|---|
| Somewhere it can go | Radio `tune {hz}`: it picks the usual mode if that's a different part. The pad closes. From Memories you're back in Memories, otherwise on the main screen |
| Somewhere it can't | "The radio tunes 0.1 to 55 MHz and 87.5 to 137 MHz." The pad stays |
| Nothing typed | closes |
| Transmitting | "Wait until the radio has finished sending." |
| Buttons locked | it doesn't open: "Locked. Hold FST to unlock." |
| Radio chip silent | "The radio chip isn't answering." |

If an app or MCP had borrowed the radio, that ends first, as with any touch. From an app other than Memories, Go leaves the app.

**Remembered:** nothing. **Borrows:** nothing. **Never** transmits, and never moves the radio before Go.

**On the web page:** a press on the frequency opens a box, with the number pad of the phone. Same rules, same words.

## From OpenX6X00

- **As it is:** F-INP, digits and F-INP again; big digits in one line; MHz; an empty box changes nothing.
- **Refined:** a pad you can use without the microphone, a dimmed Go in place of "Incorrect freq", and kHz.
- **Left out:** the satellite's own frequencies (QO-100), which OX62 doesn't have.
