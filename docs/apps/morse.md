# Morse

**Its reason:** one place for one skill: learning Morse, and using it.

**Frame.** The same as Broadcasts and Digital modes. The top bar and the frequency bar stay; the frequency bar is the same as on the main screen, with the band or the station's name at its left, never the app's. Below, on 800 x 480: a header line (y 138), the middle (y 152 to 387, 770 px wide), a status line (y 398), a second one (y 418), and the five buttons. Header and list type is 10 px a character, status type 9 px, "big" is 32 px high and 17 px wide. Colour roles carry the same names as in the other app specs. Nothing is told by colour alone, so 1-bit works. Pressing a dimmed button shows the reason as a small message.

**Its first page is a list in plain words** (owner, 31 December: the app before it "looks confusing how to use"). **All its screens are drawn, and the drawings are binding:** `docs/images/morse-read.png` (1 to 8) and `docs/images/morse-learn.png` (9 to 16). Where the sketches below differ, the drawings win. Somebody who knows no Morse must get along without a manual.

| Row | What it says | What it is |
|---|---|---|
| **Chat** | See the words as they're sent, and reply | the only one that can transmit |
| **Learn the letters** | The radio plays one, you send it back | Learn (Koch) in OpenX6X00 |
| **Write what you hear** | The radio plays, you write it down | Copy |
| **Callsign game** | Send each callsign back, faster every time | Calls |
| **Send freely** | Use your key, and see what came out | Practice |

Status: "The only one that can transmit" on the first, "Needs a Morse key plugged into KEY" on Learn the letters, Callsign game and Send freely, "No key needed" on Write what you hear. Buttons: **Open** on button 1, the others empty. The ring chooses, a press opens. The app opens here, on the row used last; if something is running (a reading with text, a lesson that isn't stopped) it opens in that.

Below, "Practice" stands for the four lessons together and "Letters", "Copying", "Callsigns" and "Free sending" for the rows. On the screen each has its row's name, and the word Practice isn't used.

**In the lessons and in Chat the inner ring is the speed.** The lessons show it at the right of the header.

## Practice

Letters, before Start. Copying looks the same, with its own level and scores:

```
+------------------------------------------------------------------------------+
| MORSE   Learn the letters                                             15 wpm |
|                                                                              |
|     [K]    [M]    [R]    [S]    (U)     A      P      T      L      O        |
|     98%    95%    90%    85%    60%                                          |
|      W      I      .      N      J      E      F      0      Y      ,        |
|                                                                              |
|      V      G      5      /      Q      9      Z      H      3      8        |
|                                                                              |
|      B      ?      4      2      7      C      1      D      6      X        |
|                                                                              |
| 5 of 40 letters. 9 right out of 10 brings the next one, or turn the double   |
| Needs a Morse key plugged into KEY                                           |
+---------------+---------------+--------------+---------------+---------------+
|      Back     |   At a time   |    Start     |  Clear scores |               |
|               |   3 letters   |              |               |               |
+---------------+---------------+--------------+---------------+---------------+
```

All 40 characters in the order they're taught, ten to a row, tiles of 64 x 52 px every 74 px. Those in use have a frame, `text_value`, and how many of the last 20 tries were right (`ok` from 90, `warn` from 70, `err` below, "-" never tried). The rest are `text_mute`. The **outer ring moves the last one in use** (here U), from 2 to 40, so that's also where you choose your level.

Letters, your turn:

```
+------------------------------------------------------------------------------+
| MORSE   Learn the letters                                             15 wpm |
|                                                                              |
|   Your turn                                                                  |
|                                                                              |
|   [  K  ] [  M  ] [  R  ]   It played this           Right        7 of 9     |
|   [ -.- ] [ --  ] [ .-. ]                            Last 10      7 right    |
|                                                                              |
|   [  K  ] [  M  ] [     ]   You sent this                                    |
|                                                                              |
|                                                                              |
| Send them back with your key                                                 |
| Nothing is transmitted                                                       |
+---------------+---------------+--------------+---------------+---------------+
|      Back     |   At a time   |              |   Play again  |      Stop     |
|               |   3 letters   |              |               |               |
+---------------+---------------+--------------+---------------+---------------+
```

On the left the state in big type, then a tile for each letter that was played, with its dots and dashes, and under those a tile for each one you sent. On the right the scores. The letters played stay on screen, to learn them; in Copying they stay hidden until you've answered.

| State | Big words | Colour |
|---|---|---|
| Playing | "Listen" | `accent` |
| Waiting for you | "Your turn", in Copying "What did you hear?", and what you've sent so far | `accent`, `text_value` |
| Answer right | "Right" | `ok` |
| Answer wrong | "Not quite", with the wrong tiles in `err` and their own dots and dashes in them. Status: "R will come up more often until you have it" | `err` |

**The rules, for the service**

- Playing starts 1 second after a press, so your hand is off the knob. The next group follows 1 second after a right answer and 2.5 seconds after a wrong one, until **Stop**. Stop ends it at once, and an unfinished answer doesn't count.
- An answer ends when it's as long as the group, at a word space, or after a silence of 30 dots and half a second, never less than 3 seconds. Something keyed that isn't a character counts as wrong and shows as `<?>`.
- **Moving up:** 9 right of the last 10 adds the next character. Message: "New character: A." Turning the ring by hand starts the ten again.
- **More of what you find hard:** a character's chance is 10, plus 2 for every percent it was wrong, plus 1 for every try short of 20; one never tried has 60. The newest also takes one place in three at first, fading out over its first 20 tries.
- **At a time** is how many characters are played at once, 1 to 5. It starts on 1.
- Order taught: `K M R S U A P T L O W I . N J E F 0 Y , V G 5 / Q 9 Z H 3 8 B ? 4 2 7 C 1 D 6 X`.

### Copying

```
+------------------------------------------------------------------------------+
| MORSE   Write what you hear                                           15 wpm |
|                                                                              |
|   What did you hear?                                                         |
|                                                                              |
|   [ K ] [ M ] [ _ ]                                  Right        12 of 14   |
|                                                      Last 10      8 right    |
|                                                                              |
|    K   M  [R]  S   U   Del                                                   |
|                                                                              |
|                                                                              |
| Turn the double knob to a letter, or type it on a keyboard                   |
| Nothing is transmitted                                                       |
+---------------+---------------+--------------+---------------+---------------+
|      Back     |   At a time   |   Enter R    |   Play again  |      Stop     |
|               |   3 letters   |              |               |               |
+---------------+---------------+--------------+---------------+---------------+
```

- With a keyboard, type; Backspace rubs out, Enter ends the answer. Without one, the **outer ring** moves along the keys (32 x 28 px, two rows of up to 21) and **Enter R** puts it in, with the letter it's on. On Del the button says **Delete**.
- You can start while it's still playing. No silence ends the answer: take your time. The last box does, or Enter on a keyboard.
- **After a right answer** the next one follows. **After a wrong one it waits**, with what was played under yours, and the middle button is **Next**. Play again plays it with the answer on the screen.
- A missed character costs only its own place, not the rest of the answer.

### Callsigns

```
+------------------------------------------------------------------------------+
| MORSE   Callsign game                                                 19 wpm |
|                                                                              |
|   Right                                                                      |
|                                                                              |
|   It played                                          Score        618        |
|   OK2ABC                                             Right        6 of 7     |
|                                                      Best score   3,120      |
|   You sent                                           Fastest      28 wpm     |
|   OK2ABC                                                                     |
|                                                                              |
| Next one at 20 wpm                                                   7 of 50 |
| Nothing is transmitted                                                       |
+---------------+---------------+--------------+---------------+---------------+
|      Back     |    Your key   |              |   Play again  |      Stop     |
|               |   Same speed  |              |               |               |
+---------------+---------------+--------------+---------------+---------------+
```

- 50 callsigns to a run, made up from real prefixes, some with /P, /M or a visitor's prefix. Not shown until you've answered.
- Each right one adds its length times its speed to the score, and the next is 1 wpm faster. Each wrong one is 1 wpm slower. The inner ring sets the speed of the next one.
- A pause while you key doesn't end the answer here, only its length or the silence.
- **Your key:** Same speed as the callsign, or KEY speed, your own from KEY. It makes no difference to a straight key.
- Before Start: "50 callsigns" in big type, "Send each one back with your key." and what a right and a wrong one do. At the right the best score, the fastest and the last time. After 50: the score in big type under "Finished", or "Your best yet" when it is, then "41 of 50 right, fastest 26 wpm".

### Free sending

```
+------------------------------------------------------------------------------+
| MORSE   Send freely                                       You send at 17 wpm |
|                                                                              |
|   THE QUICK BROWN FOX JUMPS OVER THE LAZY                                    |
|   DOG  CQ CQ DE N0CALL_                                                      |
|                                                                              |
|                                                                              |
|                                                                              |
|                                                                              |
|                                                                              |
|                                                                              |
| Your letters appear as the radio understood them                             |
| Nothing is transmitted                                                       |
+---------------+---------------+--------------+---------------+---------------+
|      Back     |     Clear     |              |               |               |
|               |               |              |               |               |
+---------------+---------------+--------------+---------------+---------------+
```

Big type, 44 characters a line, 6 lines, the newest at the bottom; it holds 400 characters. "You send at 17 wpm" is the speed you really key at. Empty: "Key when you're ready. Your text appears here." (`text_dim`).

## Chat

One screen, because in a contact you do both. Above, what's read; below, what you can say, in plain words.

- **The text:** 5 lines of 26 px from y 152 (owner, 31 December: no line of explanations, one more of text), list type, 72 characters a line, the newest at the bottom, scrolling. Theirs `text`, callsigns `accent`, yours `warn` after ">". The last letters are `text_dim` until they're sure. 4 seconds of silence start a new line. The inner ring doesn't scroll it: 16,000 characters are kept and the web page shows them.
- **What you can say:** a line at y 291, then **3 rows** of 30 px from y 295 (owner, 31 December: three, so that the text has more lines): what it does at x 30, what is sent at x 230, dimmed. They never change places, and follow a contact from top to bottom:
  1. **Answer them** (MSG's Answer), or **Call anyone** (CQ) while nobody is there
  2. **Give a report** (Report)
  3. **Say goodbye** (73).

  The wording is MSG's, with everybody's callsign filled in. Your own words are on the Type button. Saving has a button of its own. CQ while somebody is there, or a second goodbye, is on MSG.
- **The likely next one is chosen** while there's somebody to answer: Answer them after a CQ, Give a report once they've used your callsign, Say goodbye after both reports, and nothing once you've said goodbye. The choice moves, not the rows, and not while you're turning the ring or within 3 seconds of it, nor while Send is held down.
- **With nobody there nothing is chosen,** the last two say "Tune to somebody first", and a press does nothing: a stray press must not transmit. Turning the outer ring chooses.
- **The status line says what's going on, in words:** "DL0CALL is calling anyone who can hear" / "DL0CALL is talking to OK0CALL. Wait until they've finished" / "DL0CALL is talking to you", and then "DL0CALL is talking to you, and waits for your answer" / "Sending: DL0CALL DE N0CALL N0CALL K" / "You said goodbye to DL0CALL. This contact isn't in your Logbook yet" / "In your Logbook: DL0CALL, Hans, 599 sent, 579 received" / "Somebody is sending, no callsign yet" / "Nobody is sending here. Turn the double knob to call anyone yourself". It says who only when the callsign was read twice or stands after DE, else "Somebody".
- **When somebody has finished a message, the same line says it in plain English** (owner, 31 December), in place of "... and waits for your answer": "DL0CALL: Good evening, thanks for the call, your report is 579, name Hans, place Berlin, how do you hear me?" Up to two lines of 84 letters (rows y 387 and 405, both `text`), broken between words, longer ones end in "…". It stays until they send again, you send, or you tune away.
  - Finished means K, KN, BK, AR or SK, or 4 seconds of silence. A CQ, or a message of callsigns only, keeps its sentence from the list above.
  - The words are in `data/morse-words.json`: the longest match first, a comma before each word that `starts`, a capital for a `name` and for names already known (theirs, their town, yours). The callsigns at both ends, DE, K and what's sent twice go. In reports N is 9 and T is 0. A word that isn't in the list is shown as it was sent, in small letters.
  - It's put together from a list, not understood: nothing is guessed. If fewer than 9 in 10 letters are sure, there's no translation and the line stays "DL0CALL is talking to you, and waits for your answer".
- **Nothing read yet:** "Tune to a Morse signal and its words appear here." and "Morse is in the CW part of the coloured strip. Turn the big knob slowly through it, and stop where you hear beeps."
- **Lining up is automatic** (owner, 31 December, in place of a Tune in button). The first time you send something to a station, the radio first goes exactly onto their frequency and then sends, so that they hear you. The dial shows the new frequency.
  - Their frequency is the dial less how much their tone is above yours, from their last message (the middle of what was measured, not the last value). Xiegu's firmware: the tone rises as the dial goes up, in CW and CW-R alike, so a tone too high means moving **down**.
  - It moves only when they're 10 to 250 Hz off, and only once for each station: if both sides followed each other, they'd wander off together. After that the big knob is yours. It counts as a new station when you turn to somebody else.
  - It never moves for Call anyone, while you key by hand, while a message goes out, or with RIT, XIT, Split or the lock on. Then it just sends from where you are.
  - The Radio service says that it's there before anything is sent, and checks the new frequency as always (TX allowed, RX only). No answer within a second: nothing is sent, "The radio didn't move. Nothing was sent."
- **Save QSO** (button 2), with "To Logbook" under it (owner, 31 December: as soon as they've confirmed, not only at the end). It's dimmed until the station has come back to you: a finished message of theirs with your callsign and a report in it (the confirmation), or a report received that you filled in yourself under Talking to, for when the reader got your callsign wrong. Pressed while dimmed: "You can save it once they've sent you a report."
  - One press saves what's known: callsign, reports, name, place, start, frequency, mode and power. The button is then "Saved", "In Logbook", dimmed, and the status line says what was saved.
  - **What comes later is added to the same entry:** the report you send, their name, the end. What you typed under Talking to is never overwritten. There's never a second entry.
  - Your goodbye doesn't save by itself. Tuning away, or leaving Chat, keeps an unsaved contact under Talking to, where everybody has a page of their own (`digital-modes.md`, Talking to).
  - **Talking to has the same button in the same place** (owner, 31 December), and the two are one: both say Save QSO, To Logbook, both save with one press and no page in between, both light up at the same moment, and once either is pressed both are Saved. They light up again with the next confirmation, straight away if it comes straight away: `digital-modes.md`, "When it's a new contact with the same person".
- **Talking to** (button 5, the last; owner, 31 December) has the station, or "Nobody", dimmed, while nobody is there. It opens the contact page of Digital modes, to choose another callsign or type one.
- **Type** (button 4), with "Message" under it (owner, 31 December), opens the keyboard. What you type is sent when you press Send.
- **With a real keyboard, just start typing** (owner, 31 December), `docs/images/morse-type.png`. On the main screen, in Morse (CW or CW-R) and with the dial in the Morse part of a band, a letter, a digit or `/ ? = .` opens Chat with that first letter in the box; in Chat itself the same keys open the box too. Nothing is ever sent by typing.
  - **The box** takes the place of the three rows, so what's being read stays in view: the line at y 291, "Your message" at x 24, y 300 (`text_dim`), the field x 20, y 328, 759 x 46, letters 24 px, capitals, up to 64, with the end in view.
  - **Send or Enter** sends it. The field empties and stays for the next one; what's typed while something goes out can be sent too and waits its turn, one at most. Stop ends both.
  - **Clear** (button 4, "Message" under it) or Esc empties the field and brings the three rows back. Esc with nothing in it is Back. With nothing typed for 30 seconds in an empty field the rows come back by themselves. The rings do nothing while the box is open.
  - The line up onto their frequency, the 1-second guard, TX allowed and RX only are as for any message. A refusal says why, and the words stay.
  - Keys learnt as a Morse key (Learn a USB key) never open it, nor do keys together with Ctrl, Alt or Windows. In the voice and digital parts, and in other apps, typing on the main screen does nothing.
- **Send** (button 3) takes no press in the first second after Chat opens, because Chat is on the same button in KEY's row, and a double press must not transmit. It is **Stop** while something goes out, and dimmed with "Choose first" while nothing is chosen. Stop, Esc or touching your key ends it at once, and the text keeps only what was sent. What you key by hand transmits, as on the main screen, and appears as yours.
- **There's one reader, the best one.** The choice between Best and Quick is gone: a beginner can't know which, and Quick writes garbage in noise. The quick one still reads your own key in the lessons.

## Morse on the main screen: the words appear by themselves

Asked for by the owner on 31 December, after OpenX6X00 showed garbage on noise. `docs/images/morse.png`, 1 and 2.

**What you see.** Tune into the Morse part: the radio goes to CW by itself (DESIGN.md, 4). Nobody sending: nothing is shown. Stop on somebody who sends: a box appears with their words. Turn the big knob: it goes at once.

- **The box:** x 180 to 796, y 318 to 420, beside the two knob boxes (Volume 100 ends at 171). If one of them is wider, as with Filter width, it starts 8 after it, and the lines break anew, the same ground (`side`, 90 %), a line `panel_border`. **Three lines** of 49 letters, 22 px, 32 px apart, text from 12 in, nothing else in the box. It fills from the top; when full it scrolls up by a line in 150 ms. Words aren't broken. Letters `text_value`, callsigns `accent`, letters not sure yet `text_mute`. In 1-bit: paper with an ink frame.
- **The speed is in the frequency bar** (owner, 31 December, as OpenX6X00 has it), between the band and the frequency: x 78, m 91, role `text`: the number `text_value`, " wpm" `text_dim`. It comes and goes with the box, and stands there in the Morse app and in Scanner too while somebody is read; so the header of Chat has no speed. While you send it's your own speed. The lessons keep theirs in the header, as that isn't a station's. Where a station's or memory's name stands at the left instead of the band, the speed is hidden: the name matters more.
- **The tuning bars are beside the speed** (owner, 31 December, as OpenX6X00 has them), so you see whether you're lined up with the station. 15 bars, from x 154, one every 7, 4 wide, standing on y 108, the middle one 31 high and each further one lower. One lights up, and it stands **where the station is**, as on the spectrum: lit at the left, turn the big knob down; lit at the right, turn it up.
  - Each bar is 10 Hz; the last one is also for anything further. Lit within 10 Hz `accent`, at 20 Hz `warn`, further `err`; not lit `icon_off`. In 1-bit: not lit 1 wide, lit 4 wide.
  - A lit bar stays for a second after the last tone and fades, so it doesn't flicker between letters, and is out while you send.
  - They're there whenever Morse can be read (CW and CW-R on the main screen, Scanner in a Morse part, Chat), all unlit while nobody keys, so that you can line up before the words come. Not in the lessons or on the app's first page. A name at the left that needs the room hides them.
  - They come from the finder, not from the reader, so they work on somebody too weak or too fast to be read.
- **It comes** once the dial has rested 0.8 s and three letters were read there, **and** somebody keys (the finder of `maps/best-morse.md`), **and** it isn't a data signal. **It goes** when the dial turns, when the mode isn't CW, and after 20 s with nothing read.
- **No garbage, by design and by test:** nothing in an hour of noise from the bands, static crashes, steady carriers, voices, and nothing on RTTY, PSK31, FT8 and tones that jump. OpenX6X00's old reader would have shown a box ten times in the same 26 minutes of plain noise, and in every minute of static; the new one never did, but data signals still fool it. They have two or more tones that take turns, or never pause like letters do.
- **Soon:** measured with sure letters only, the box comes 4.8 s after somebody starts at 16 to 24 wpm (nine in ten in 5.6). Aim for 3 s: the unsure letters may open it when two readings agree, if the test for garbage still passes.
- **Light:** the finder runs all the time in CW (about 2 % of one core). The reader (25 to 41 % of one of the four) starts only when somebody keys, with the last 6 seconds of sound so that nothing is lost, and stops with the box. On noise it costs next to nothing, and the screen mustn't miss a picture while it works.
- **The setting:** Display, Signals, Marks: **Morse text**, `display.mark_morse`, on. "What is being sent, while somebody sends".
- **Playback:** while you listen to the past, the box shows the words of that moment.
- **Scanner:** in a Morse part it stops, and the words appear in its second status line, the callsign in its list's name column (3 in the picture). MCP and `ox62 listen` get the same text.

| Look, service Morse | Fields |
|---|---|
| `reading` | `on`, `live` (somebody is being read), `lines[]` as in `text`, `wpm`, `hz` (their tone), `off_hz` (+ is above your tone, null while nobody keys; at least 5 times a second while somebody does), `quality`, `from` (who is sending, decision 65: only a callsign the reader is sure of, or that it read twice the same; `certain` for one that sent only its callsign once its line has ended) |

Listen: `read {on}`, from Display while the main screen or Scanner needs it, and given up by itself when the asker goes.

## The five buttons

| Screen | 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|
| First page | Open | | | | |
| Letters, Copying, before Start | Back | At a time: 1 to 5 letters | Start | Clear scores | |
| Letters, running | Back | the same, for the next ones | | Play again | Stop |
| Copying, running | Back | the same | Enter, with the letter. Delete on Del, Next after a wrong one | Play again | Stop |
| Callsigns, before Start and at the end | Back | Your key: Same speed, KEY speed | Start | Clear scores | |
| Callsigns, running | Back | the same | | Play again | Stop |
| Free sending | Back | Clear | | | |
| Chat | Back | Save QSO, then Saved | Send or Stop | Type, Message | Talking to |
| Talking to | Back | Save QSO, then Saved | Correct or Add, with the row's name | | |

- **Back** goes to the first page and stops what's running.
- **Clear scores** asks first: "Clear your scores for Learn the letters?" with Cancel and Clear. The level stays.
- Opening Chat shows "Your key transmits here." for 3 seconds (`warn`).

## Knobs and other buttons

| | Letters, before Start | Copying, your answer | Letters and Callsigns, running | Chat |
|---|---|---|---|---|
| **Outer ring** | how many characters | the key on the screen | nothing | the message |
| **Press** | Start | enters it | nothing | sends it, or stops |
| **Hold** | nothing | nothing | nothing | changes its wording |

- **Inner ring:** Practice's own speed, 10 to 50 wpm (the reader can't follow slower keying), or in Chat the Speed on KEY.
- **Big knob** and **BAND** tune as always in Chat. The radio stays in Morse even when you cross into the voice part. In Practice they do nothing: "There's nothing to tune in a lesson."
- **KEY** works in the whole app, so you can change the tone, its volume and Break-in. In this app its middle button, Chat, goes to Chat. Holding KEY has the key type. In Practice its Speed is dimmed: "Turn the inner ring for the speed."
- **MSG:** its five messages are dimmed: "Use the messages on the screen." In the lessons: "The lessons never transmit."
- **AM/FM, CW, SSB, A/B:** "Close Morse first."
- **The talk button** does nothing in Practice. In Chat it stops what's being sent.
- **APP** or **GEN** closes the app and stops everything.

## Words for empty, waiting and wrong

| When | Words | Where |
|---|---|---|
| Chat, nothing read yet | "Tune to a Morse signal and its words appear here." and the lines about the CW part above | middle, `text_dim` |
| Answer them, Give a report or Say goodbye with no callsign | Send dimmed: "Choose the station first. Press Talking to.", or with nobody there "Tune to somebody first." | message |
| No callsign of your own | Send dimmed: "Add your callsign first, in Settings, System." | message |
| RX only, Chat | Send dimmed: "RX only is on, so nothing can be sent." | message |
| Outside TX allowed | the Radio service's own sentence | message |
| Practice opens, and the radio can't be made safe | "This lesson can't start: the radio didn't switch its transmitter off." | status 1, `err` |
| Your turn, nothing keyed for 20 s | "No key heard. Is it plugged into KEY?" | status 1, `warn` |
| The reader can't be started | "Morse can't be read just now." | message |
| No sound for 5 s | "No sound from the radio." | header left, `err` |
| The service crashed | "Morse stopped and has restarted." In Practice also "Press Start to go on." | message |

## Remembered

For good: the row used last, the level, At a time and scores of Letters and of Copying, the best score, fastest callsign and last run, today's tries and minutes, Practice's speed (it starts on 15 wpm), Your key, and a contact you haven't saved. Until you switch off: Chat's text and Free sending's.

A character's scores are its last 20 tries. They're saved after every answer, so a flat battery costs one try.

## What it borrows

- **Practice:** Morse mode, the key as a tone only, and a quiet receiver, so you hear just the tone. Everything goes back when you leave, whatever closes it.
- **Chat:** Morse mode, where you are. If you were already in Morse, nothing changes. If you tuned while Chat was open, you stay there, in Morse, because you picked somewhere to go; otherwise everything goes back.

## Data and actions

One service, **Morse** (`docs/services.md`). Field names follow that document: `time` in UTC seconds, everything else ends in its unit.

| Look | Fields |
|---|---|
| `practice` | `open`, `lesson` (`letters`, `copying`, `callsigns`, `free`), `doing` (`stopped`, `playing`, `your_turn`, `right`, `wrong`, `waiting`, `finished`), `wpm`, `your_wpm`, `played` and `code` (null while they must stay hidden), `answer`, `answer_ok[]` and `played_ok[]` (true or false for each place), `level` (2 to 40), `at_a_time` (1 to 5), `next_character`, `right`, `tried`, `last_ten`, `your_key` (`same`, `key`), `text` (Free sending), `notice` (null, or a sentence) |
| `scores` | for Letters and Copying: `characters[]` {`character`, `tries` 0 to 20, `percent`}; `today` {`tries`, `right`, `minutes`}; `run` {`number`, `right`, `score`, `best_score`, `best_wpm`, `last_right`, `last_score`} |
| `chat` | `open`, `doing` (`listening`, `sending`), `their_wpm`, `snr_db`, `quality` (`none`, `weak`, `fair`, `clear`), `off_hz` (+ is above your tone, null with no tone), `can_save` (null, or the sentence that says why not), `heard_calls[]` {`call`, `time`, `times`}, `sending` (null, or {`text`, `done` characters, `name` of the device that asked}), `can_send` (null, or the sentence that says why not) |
| `text` | `lines[]` {`time`, `yours`, `text`, `sure` (how many characters won't change), `calls[]` as start and length} |
| `contact` | the same as in Digital modes |

| Door | Actions |
|---|---|
| Listen | `chat_open`, `chat_close` |
| Change | `practice_open`, `practice_close`, `lesson {name}`, `start`, `stop`, `again`, `level {n}`, `at_a_time {n}`, `wpm {wpm}`, `your_key {which}`, `type {character}`, `rub_out`, `done` (the answer, and after a wrong one the next), `text_clear`, `scores_clear {lesson}`, `talk_to {call}` (another person's page), `contact {fields}` (corrects this one), `contact_save` |
| Send | `say {text}`, `message {n}`, `send_stop` |

**Practice can't transmit**, and not because of a check in the lessons. It opens by borrowing the radio with `no_sending`, and Radio itself then refuses every transmission, and sets the chip's trainer switch and 0 watts so the key makes only a tone. No note is played until Radio says so. If the service crashes in Practice, Radio must keep that lock until someone presses a button: otherwise the next press of the key goes on the air.

**From others.** Radio: `borrow` (Practice with `no_sending` and `speaker` off; Chat with `touch` "share"), `mode`, `tune`, `give_back`, and in Chat `morse` and `morse_stop`, which key the text. Sound: `ox62.radio` to listen, `ox62.speaker` for the notes, and MSG's `messages` and `message_change`. Settings: callsign, KEY's settings (`morse.wpm` and so on), and Settings' `keep` under the name `morse` for what's under Remembered: the names that start with `morse.` are KEY's. Logbook: `contact_add`, and `heard_add` for a callsign after "DE" or read twice. Stations: `country_of`.

**How the sound works.** The service makes the notes it plays as sound for the speaker, at KEY's tone and tone volume, so nothing is keyed. The key plugged into KEY sounds the radio chip's own tone, and the service reads your answer from that. A USB key is read directly.

**Take from OpenX6X00:** `src/cw_trainer_score.*` and `src/cw_trainer_answer.h` with `tools/cw_trainer`, the callsign patterns in `src/dialog_cw_trainer.c`, the reader in `src/deepcw/` with its weights (MIT licence, by e04), the classic reader, and `src/digi_qso.c`.

## On the web page

- **Copying** works completely on a phone: press Listen for the sound and type the answer. Letters, Callsigns and Free sending show there too, with the key at the radio.
- **Chat** shows the text, the messages and a box to type in. Sending follows Settings, Connect, Web server, Transmit; otherwise Send is dimmed: "Sending from the web page is off. It's in Settings, under Web server." It stops within a second if the page closes or loses its connection, and when anyone touches the radio. The radio's header shows "Sending from Phone".
- There's no key on the page: the delay would spoil the timing.

MCP can read Morse as in Chat, on VFO B. It has no way to send, or to run a lesson.

## It never

Transmits in Practice. Sends anything in Chat without a press or your key. Answers by itself. Writes down a contact you didn't save.

## From OpenX6X00

- **As it is:** the order of the characters, the 9 out of 10, the way hard ones come back, the pauses, the callsign game and its scoring; Chat's one screen for reading and sending, its colours, grey unsure letters and the better of its two readers; one press for each message.
- **Refined:** the names. The scores were on a page of their own and are now what you see before Start, and the level is chosen right on them, in place of two buttons. Stop stops at once. Practice has its own speed, so the lessons don't change the one you use on the air. The notes are made as sound and not by keying the radio. CW Trainer, CW Console and CW Keyboard were three apps and are one. Chat uses MSG's messages, so there's one set to change. "Zero" is "Tune in".
- **Left out:** Skip (key anything and the next one comes). The choice of reader (there's one, the best). Holding Callsigns at one speed (Letters does that). Live, sending each letter as you type (a mistyped letter goes on the air). Its line for typing over the waterfall is Chat with your words in it. Sending 9 as N (what you see is what's sent). Pages for tone, break-in and the reader's settings (KEY has them, and one good value each).

## To prove on a real radio

Nothing here has run on an X6200. OpenX6X00's own screens were run on a PC, with a made-up signal for Chat. To try, with a dummy load and a wattmeter: that a straight key and a paddle in KEY send nothing in Practice (the chip needs both its trainer switch and 0 watts, `radio-chip.md` 8.5); that the tone still sounds then, and with RX only on, where it may be silent (8.4); that the receiver can be made quiet without losing the tone; and how much of the processor the reader uses.
