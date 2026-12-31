# MSG: messages

**Its reason:** the things you say in every contact, one press each.

MSG isn't an app. It's a row on the main screen, with a page behind each button. Its five messages are recordings of you in the voice modes, and text in Morse.

## 1. The row

Voice (LSB, USB, AM, FM):

```
+------------------------------------------------------------------------------+
|                                                                              |
|           (the main screen stays as it is)                                   |
|                                                                              |
|                                                                              |
|                                                                              |
| (dial) Volume 30                                                             |
| (ring) Zoom ×1                                                               |
+---------------+---------------+--------------+---------------+---------------+
|       CQ      |     Answer    |    Report    |       73      |     My own    |
|      8 s      |      4 s      |     6 s      |      5 s      | Hold to record|
+---------------+---------------+--------------+---------------+---------------+
```

Sending, and waiting to repeat:

```
+------------------------------------------------------------------------------+
+---------------+---------------+--------------+---------------+---------------+
|       CQ      |     Answer    |    Report    |       73      |     My own    |
|    Stop 5 s   |      4 s      |     6 s      |      5 s      | Hold to record|
+---------------+---------------+--------------+---------------+---------------+
```

```
+------------------------------------------------------------------------------+
+---------------+---------------+--------------+---------------+---------------+
|       CQ      |     Answer    |    Report    |       73      |     My own    |
|   Again 8 s   |      4 s      |     6 s      |      5 s      | Hold to record|
+---------------+---------------+--------------+---------------+---------------+
```

Morse:

```
+------------------------------------------------------------------------------+
+---------------+---------------+--------------+---------------+---------------+
|       CQ      |     Answer    |    Report    |       73      |     My own    |
|  CQ CQ DE...  |   TO DE...    | UR 599 599...|  TU 73 TO...  | Hold to write |
+---------------+---------------+--------------+---------------+---------------+
```

| Button | Second line | Colour |
|---|---|---|
| Voice, recorded | its length, "8 s" | `text_value` |
| Empty | "Hold to record", or "Hold to write" in Morse | the whole button `btn_off_text` |
| Morse | its first 10 letters, then "..." | `text_value` |
| Sending | "Stop 5 s", counting down | `tx_bg`, `tx_text` |
| Waiting to repeat | "Again 8 s", counting down | frame `err` |

First lines are the names, `text_soft`, up to 12 letters.

| | Press | Hold |
|---|---|---|
| A message, idle | sends it | opens its page |
| A message, sending or waiting | stops it, and its repeating | the same |
| Another one while one sends | stops the first and sends this one | nothing |
| An empty one | "This message is empty. Hold to record it." Never sends | opens its page |

**The first time** the row opens on a radio with a message in it that isn't empty, a message says once: "A press sends it. Hold to change it."

In a digital mode the five are dimmed: "Messages work in voice modes and Morse." On FM radio and airband too: "FM radio and airband are only for listening." 

**The knobs** keep their main-screen jobs. MSG lit means you're here; GEN leaves. A message goes on sending if you leave.

**Holding MSG** opens all five as rows, "MSG > Voice" or "MSG > Morse": name and length, text or "Empty". Buttons: Back | **Voice** | Open, with the name | **Morse**. It opens on the one for the radio's mode, on Voice where neither fits, and Open goes to that message's page for that side. Nothing here sends (decision 59).

## 2. A message's page

Voice, and while recording:

```
+------------------------------------------------------------------------------+
| MSG > CQ                                      What you say, up to 60 seconds |
|                                                                              |
| [Name                            CQ ]   Wait between          O------ 10 s   |
|  Repeat                       (off)                                          |
|                                                                              |
|   Recorded 31 December, 8 seconds                                            |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|      Back     |      Play     |    Change    |     Delete    |     Record    |
|               |  Only to you  |     Name     |               |               |
+---------------+---------------+--------------+---------------+---------------+
```

```
+------------------------------------------------------------------------------+
| MSG > CQ                                      What you say, up to 60 seconds |
|                                                                              |
|                                                                              |
|   Talk now, into the hand microphone                                         |
|                                                                              |
|   [##################--------]   0:08 of 1:00                                |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|     Cancel    |               |              |               |      Stop     |
+---------------+---------------+--------------+---------------+---------------+
```

Morse:

```
+------------------------------------------------------------------------------+
| MSG > CQ                     {MY} is you, {TO} is them, {RST} is the report  |
|                                                                              |
| [Text      CQ CQ DE {MY} {MY} K                                            ] |
|  Name                            CQ     Wait between          O------ 10 s   |
|  Repeat                       (off)                                          |
|                                                                              |
|   Goes out as: CQ CQ DE N0CALL N0CALL K        12 seconds at 18 wpm          |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|      Back     |               |    Change    |   Usual text  |               |
|               |               |     Text     |               |               |
+---------------+---------------+--------------+---------------+---------------+
```

Rows are Settings rows (`settings.md` 2); Text is as wide as the screen. The outer ring chooses, the inner ring changes Repeat and Wait, a press, or **Change** on button 3, opens Name or Text in the keyboard and switches Repeat. On Wait between, button 3 is empty.

| Entry | Values | Starts as |
|---|---|---|
| Name | 1 to 12 letters, for voice and Morse together | CQ, Answer, Report, 73, My own |
| Repeat | on, off | off |
| Wait between | 3 to 300 s: by 1 to 20, by 5 to 60, then by 30 | 10 s |
| Text, Morse | 1 to 64 letters, digits, `/ ? . , =` and the four below | see section 3 |

| Buttons | 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|
| Voice | Back | Play, Only to you, or Stop | Change, with the row's name | Delete | Record |
| Voice, recording | Cancel | | | | Stop |
| Morse | Back | | Change, with the row's name | Usual text | |

- **Record** replaces the old one only at Stop. Cancel keeps the old one. Quiet at both ends is cut off, and it's made as loud as it can be without harm.
- **Delete** asks: "Delete this recording? You'll have to say it again." The name stays.
- **Play** plays it only to you and never sends. Your recordings (Settings, Tone and levels) sets how loud.
- **Recording needs the hand microphone.** The radio chip keeps the built-in one off while it receives. 3 seconds with nothing heard (under -40 dBFS): "Nothing heard. Recording needs the hand microphone." Pressing its talk button while recording stops it, because that sends.
- Longest: 60 seconds, then it stops and keeps it.

## 3. Morse messages

| | Usual text |
|---|---|
| CQ | `CQ CQ DE {MY} {MY} K` |
| Answer | `{TO} DE {MY} {MY} K` |
| Report | `UR {RST} {RST} {TO} DE {MY} K` |
| 73 | `TU 73 {TO} DE {MY} E E` |
| My own | empty |

- The same five are the Morse app's, in Chat. Change one and it's changed in both.
- `{MY}` your callsign with its ending. `{TO}` theirs. `{RST}` the report, 599 unless you change it in Chat. `{NAME}` your name.
- **`{TO}` fills itself in** from what the station sends, shared with Chat (decision 65). Read twice the same, it's on the button and a press sends. Read once, it has a question mark, and a press opens the keyboard with it typed. One the reader isn't sure of isn't taken at all: the next time they send it, it's read again. A repeating message ends while you look. Nobody known: the button says TO in its place, and a press opens the keyboard, "Callsign", capitals, with Send on button 5. Tuned to a station from Activity, it's already filled in, and stays when others call that station; only somebody who calls CQ there takes its place.
- **No callsign of your own:** "Add your callsign first, in Settings, System."

## 4. Sending

1. Radio Send `start {why: "message", name, sound: "linux", at_most_s: length + 5}` for voice; `morse {text}` for Morse.
2. Voice: 100 ms, then the recording to `ox62.send`. Radio's own checks apply: RX only, TX allowed, power, antenna.
3. A refusal shows Radio's sentence, and nothing is sent.

**Repeat:** sends, waits, sends again. It ends when you press it, touch the talk button or the key, change frequency, mode, band or VFO, open an app that uses the radio, switch RX only on, or switch off. It never starts again by itself. The wait counts from the end of the sending. There's no other limit at the radio; from the web page it also ends with the page, and after 3 minutes.

Break-in stays as it is set while a Morse message goes out, so you hear between words.

## 5. Recording what you hear

Not here: `playback.md`.

## 6. Empty, waiting and error

| When | Words |
|---|---|
| No recordings, in Logbook | "Nothing recorded yet. Press GEN, then the double knob, then Record." |
| Cannot send | Radio's sentence: `notices.md` 3 |
| The Sound service restarting | the row is dimmed, "Sound is restarting." A recording up to then is kept |
| A file can't be read | "This recording is damaged." with Delete |
| No room for a message | "The card is full. Delete some recordings." |

## 7. Data and actions

| From | What |
|---|---|
| Sound Look `messages` | 5 of {`n`, `name`, `seconds` (0: empty), `recorded` (time), `text`, `repeat`, `wait_s`} |
| Sound Look `state` | `recording` (null or {`since`, `file`}), `message` (null or {`n`, `state`: "sending", "waiting" or "recording", `left_s`, `level_db`}), `playing` {`file`, `at_s`} |
| Sound Look `recordings` | [{`file`, `time`, `hz`, `mode`, `seconds`, `name`, `bytes`}] |
| Sound Listen | `record`, `record_stop`, `play {file}`, `play {message}`, `play_stop` |
| Sound Change | `message_record {n}`, `message_record_stop {keep}`, `message_change {n, name, text, repeat, wait_s}`, `message_clear {n}`, `recording_delete {file}` |
| Sound Send | `message_send {n, his, name}` (`name`: the device that asked), `message_stop` |
| Radio, Stations, Settings | `state`, `here`, callsign and name |

The texts, names, Repeat and Wait are kept by Sound and are in the backup, the five voice recordings too. Recordings of what you hear aren't. These are the names Sound has built, and `docs/services.md` has the same.

**Borrows:** nothing. It uses the frequency and mode you're on.

**On the web page:** the five buttons under the picture, with the same words. Sending needs Transmit on and being in control, as in `notices.md` 4. Recordings can be played and downloaded there. New voice messages are recorded at the radio only.

**It never** sends an empty message, starts by itself, sends after a restart, repeats unless you turned it on for that message, or is reachable by MCP (it's on the Send door).

## 8. From OpenX6X00

- **As it is:** recordings of your voice with a level meter, the 60 seconds, the filter for clean speech, the lead-in, one press stops, the talk button stops it, texts with your callsign filled in, a repeat with a wait of 3 to 300 s, MP3.
- **Refined:** five messages always in the same place, where there was a list and three pages of buttons. The buttons say what's in them. It says what to do when no microphone is heard.
- **Left out:** more than five messages, the QRSS slow Morse and beacon as separate buttons (Repeat does it), and swapping messages between radios.

## 9. To prove on a real radio

That recording from the hand microphone works in every mode, and that a voice message in LSB, USB, AM and FM goes out clean at this level.
