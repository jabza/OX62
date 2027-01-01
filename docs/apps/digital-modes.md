# Digital modes

**Its reason:** only the radio can turn these signals into text and pictures.

**Frame.** The same as Broadcasts. The top bar and the frequency bar stay; the frequency bar is the same as on the main screen, with the band at its left: the header already says the mode. Below, on 800 x 480: a header line (y 138), the middle (y 152 to 387, 770 px wide), a status line (y 398), a second one (y 418), and the five buttons. List rows are 30 px, header and list type 10 px a character, status type 9 px, so one column of a sketch is 10 px. `[ ]` marks the chosen row. Colour roles carry the same names as in the other app specs (`sel_*` chosen, `vfo_line` the red of where you're tuned). Nothing is told by colour alone, so 1-bit works. Pressing a dimmed button shows the reason as a small message.

## One app, ten modes, four screens

| Screen | Modes | What's on it |
|---|---|---|
| **Stations and messages** | FT8, FT4, JS8 | sound strip, a list of what was heard, press to answer |
| **Running text** | RTTY, PSK31, PSK63, Olivia, and one conversation in JS8 | sound strip, text, a row of messages to send |
| **Spots** | WSPR, HFDL | a list of who was heard and how far away |
| **Pictures** | SSTV | a picture, and the list of pictures |

These are the same on all four:

- **Button 1 is Mode** and opens the choice of modes. Inside a level it's Back.
- **Button 5 is the one that sends**, except in running text, where it's button 3. While anything is being sent or repeated it says **Stop**, on a `tx` ground, and stops at once.
- **The outer ring chooses. A press answers, opens or sends what's chosen, and is on button 3 where there's room. The inner ring is the power**, except inside a level, where it changes the value you're on.
- **The big knob moves your mark** through the sound you hear. BAND goes to the mode's own frequency on the next band.
- **Nothing is ever sent until you press something**, and one press is one contact, one message or one picture. Two things go on by themselves until you press Stop: WSPR, because that's what it's for, and FT8 and FT4 with **Auto** switched on.

**The sound strip** is the top of the middle in every mode where the place in the sound matters: 200 to 3,000 Hz across the full width (WSPR: 1,400 to 1,600 Hz). A line of callsigns (y 150, 16 px, `text_dim`, each above its signal, strongest first, those that don't fit are left out), then a waterfall (y 166 to 198). Your mark is a `vfo_line` line with a shade as wide as the signal, and `v` in the sketches. 

**Turn the big knob and the list or text fades away** (owner, 31 December), in 0.2 s, and the waterfall fills its place down to y 375, so that a gap is easy to see: about 80 seconds, both sides' turns. The callsigns stay above it, your mark runs all the way down, and the status line says where you are and whether it's free: "Your spot: 1,325 Hz. Nobody is here." or "Your spot: 1,850 Hz. DL1ABC is here." (`warn`). The list fades back 3 seconds after the last click, or at once with the ring or any button. Nothing is lost meanwhile, and nothing is sent by turning.

## Choosing a mode

```
+------------------------------------------------------------------------------+
| DIGITAL MODES                                                      14:31 UTC |
|                                                                              |
| +--------------+--------------+--------------+--------------+--------------+ |
| |   (clock)    |   (clock)    |   (clock)    |   (bubble)   |   (beacon)   | |
| |   > FT8 <    |     FT4      |     FT2      |     JS8      |     WSPR     | |
| |Short contacts|Short, faster |Fastest       |Typed messages|  Range test  | |
| +--------------+--------------+--------------+--------------+--------------+ |
| |  (keyboard)  |  (keyboard)  |  (keyboard)  |  (picture)   |  (aircraft)  | |
| |     RTTY     |     PSK      |    Olivia    |     SSTV     |     HFDL     | |
| |Radio teletype|  Typed chat  |Chat in noise |Still pictures|From aircraft | |
| +--------------+--------------+--------------+--------------+--------------+ |
|..............................................................................|
| Short contacts that get through when voice can't. 15 seconds a turn.         |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|      Back     |               |     Open     |               |               |
|               |               |              |               |               |
+---------------+---------------+--------------+---------------+---------------+
```

Ten tiles, 5 x 2, each 150 x 112 px: icon, name (`text_value`), and what it's for (`note`, `text_dim`). The mode you're in is chosen when it opens. Outer ring chooses, press opens. The **inner ring changes the kind** where there's a choice. The second status line then says which it is: "Normal speed. Turn the inner ring for Fast, Turbo or Slow.", "Ham, 45 baud. Turn the inner ring for Ham reversed or Weather.", "8/250. Turn the inner ring for 16/500 or 32/1000." While you turn, and for 2 seconds after, the kind stands on the tile in place of what it's for, framed in `edit`:

| Mode | Kinds, the first is the start | Status line |
|---|---|---|
| FT8 | 15 s | "Short contacts that get through when voice can't. 15 seconds a turn." |
| FT4 | 7.5 s | "Like FT8, twice as fast, for stronger signals." |
| FT2 | 3.75 s | "Like FT4, twice as fast again, for strong signals." |
| JS8 | Normal, Fast, Turbo, Slow | "Typed conversations at FT8 strength. This is the speed you send at; every speed is read." |
| WSPR | 2 min | "Shows how far a tiny signal gets. Nobody answers." |
| RTTY | Ham, Ham reversed, Weather | "Radio teletype. Ham is 45 baud. Weather is 50 baud, from the German weather service." |
| PSK | PSK31, PSK63 | "Typed conversations at typing speed." and "Like PSK31, twice as fast." |
| Olivia | 8/250, 16/500, 32/1000 | "Slow typing that survives bad conditions. Both ends need the same kind." |
| SSTV | none | "Still pictures, in one or two minutes each." |
| HFDL | none | "Messages from airliners far out at sea. Listening only." |

Back returns to the mode you came from. The very first time, the app opens here and Back is dimmed; after that it opens in the last mode used.

## Stations and messages: FT8 and FT4

A contact under way:

```
+------------------------------------------------------------------------------+
| FT8   Listening, 6 s left                                 14:31:24 UTC   5 W |
|     W0CALL   EA0CALL          v     PY0CALL DL1ABC      OK0CALL   JA0CALL    |
| ~~~~~~#~~~~~~~~#~~~~~~~~~~~~~~|~~~~~~~~#~~~~~~~#~~~~~~~~~~~#~~~~~~~~~#~~~~~~ |
|..............................................................................|
|  14:31:00 > DL1ABC N0CALL IO91                                               |
|  14:30:45 CQ JA0CALL PM95        New     JP Japan           9,551 km -14 dB  |
|[          CQ DL1ABC JO31                 DE Germany           497 km  -7 dB ]|
|           CQ EA0CALL IN80       Contacted ES Spain          1,245 km   3 dB  |
|           PY0CALL G0CALL IO82            GB England           153 km  -2 dB  |
|           PA0CALL OK0CALL R-15           CZ Czechia         1,030 km -11 dB  |
|..............................................................................|
| DL1ABC: at 1,842 Hz, 0.2 s late.                                     3 of 64 |
| Calling DL1ABC, try 1 of 6. Listening for an answer.                         |
+---------------+---------------+--------------+---------------+---------------+
|      Mode     |      View     |   (Answer)   |      Auto     |      Stop     |
|      FT8      |      All      |   (DL1ABC)   |      Off      |               |
+---------------+---------------+--------------+---------------+---------------+
```

Six rows, **the newest turn at the bottom, and the list scrolls down by itself** (owner, 31 December), as text does in Chat and RTTY. Rows come in one at a time and the list glides (`maps/ui-parts.md`, "Lists glide"). A thin `line` divides the turns. The sketch above is older and has it the other way round; `docs/images/ft8.png` is right. The turn's time is on its first row in view.

| Column | Starts, width | Side | Colour |
|---|---|---|---|
| Start of the turn, UTC, on the first row of each turn only | 0, 8 | left | `text_dim` |
| Message, cut at 22; yours starts with ">" | 9, 22 | left | `text`; to you `text_value`; yours `warn`; from somebody contacted `text_mute` |
| Tag: "For you" (filled), "New" (you've never contacted that country), "Contacted" (in your Contacts on this band and mode; the owner's word, instead of "Worked") | 32, 9 | left | `ok`, `accent`, `text_mute` |
| Flag, then country, cut with "..." | x 445 and x 469, 13 | left | `text_dim` |
| Distance, from their grid square or else their country | 58, 9 | right | `text_dim` |
| How strongly you hear them | 68, 6 | right | `text` |

- **A CQ from somebody you haven't contacted** has a 4 px `ok` edge at the left (">" stays yours alone).
- **Order inside a turn, from the bottom up:** For you, New, CQs from people you haven't contacted, CQs from those you have, then the rest, each strongest first. So what's worth answering is always in view, however many came in.
- **Header left:** "Listening, 6 s left", "Reading" (while the turn is worked out), "Sends in 4 s", "Sending, 9 s left" (`warn`). A 3 px line under it (y 150) shows how much of the turn has gone.
- **Nobody is chosen until you turn the ring** (owner, 31 December), because the choice has a button that transmits. The first turn takes the lowest CQ in view. While somebody is chosen the list stands still, new ones come in below, and the right end of the status line counts them: "5 new". Turning past the last row lets go and follows again. 30 seconds without a turn, a contact that has ended or been stopped, and a new band or mode: nobody again. Status line then: "Turn the double knob to choose who to answer."
- **The middle button is always Answer** (owner, 31 December), and does what a press of the double knob does. With somebody chosen their callsign is under it. With nobody chosen it says "Choose first" and is dimmed. It's dimmed too on your own rows, and on the station you're already in contact with. On somebody else's row during a contact it drops this contact and answers them, as below. Stop is always button 5.
- 500 rows at most, 60 minutes. Changing band or mode empties the list, because those stations can't be answered from here.

### A contact from one press

Pressing a row answers whoever sent it. The radio then picks the next message by itself, from the last one they sent you:

| Last from them | You send |
|---|---|
| CQ, or anything not to you | `DL1ABC N0CALL IO91` |
| your callsign and their grid square | `DL1ABC N0CALL -07` (how strongly you hear them) |
| a report, `-12` | `DL1ABC N0CALL R-07` |
| a report with R, `R-12` | `DL1ABC N0CALL RR73`, and it's saved |
| `RR73` or `RRR` | `DL1ABC N0CALL 73`, and it's saved |
| `73` | nothing, the contact is over |

- **When:** in the turn opposite to theirs, starting 0.5 s in. A press up to 1.5 s into the right turn (FT4 1.0 s) still goes out in it, without the part already gone; later than that it waits for your next turn.
- **Tries:** each message goes out up to 6 times. Then it stops: "No answer from DL1ABC. Not saved."
- **Saved once**, to Contacts, as soon as both reports are known and one side has confirmed. Message: "DL1ABC saved to Contacts." If they repeat themselves in the next 4 turns, your last message is sent again, and a late RR73 still saves the contact.
- **Pressing another row** drops this contact and answers that one. Pressing the station you're already working, or one of your own rows, does nothing.
- **Your mark doesn't move** to the station you answer. Two stations calling on the same spot block each other.

**Call CQ** sends `CQ N0CALL IO91` in the next turn and every second turn after it. Of the stations that answer in the same turn, **one from a New country goes first, then the strongest** (owner, 31 December), the same rule as in Auto. That one is worked to the end as above, and then it stops. The others stay in the list as For you: press one to work it next. With no answer it stops after 6 minutes: "Nobody answered in 6 minutes. Press Call CQ to go on."

**Someone calls you** when you aren't calling: the row says For you and the status line "PY0CALL is calling you." Nothing is sent until you do, unless Auto is on.

### Auto

**Auto makes contacts by itself: it answers whoever calls you, and CQs from people you haven't contacted yet** (owner, 31 December). FT8 and FT4 only. It's button 4 on the main row (owner, 31 December: "one of the main FT8 buttons along the bottom"), "Auto" with "Off" or "On" under it, lit while on, and it starts off.

- **One at a time, in this order:** people who send your callsign, then CQs. In both, New countries go first, then the strongest. Each is worked to the end as above, and then the next is picked from the turn just heard.
- **CQs it answers:** from anybody who isn't in your Contacts on this band and mode, the ones without the Contacted tag. A CQ for certain people only when you're one of them: `CQ DX` when they're on another continent, `CQ EU` and the like when you're there. `CQ POTA` and `CQ SOTA` yes. Contest CQs (`CQ TEST`, `CQ FD`, `CQ RU`) no, because they want other messages.
- **If they answer somebody else** it stops calling them at once, and may try again at their next CQ.
- **With Call CQ** the radio answers only its own callers, and goes on calling after each contact. 6 minutes without an answer end the calling, and Auto stays on.
- **Left for you to answer:** a caller you've already contacted on this band and mode today, and anybody it tried within the last 30 minutes without luck.
- **You can see it's on** by the button. With nobody calling, the second status line says "Auto is on. It answers callers, and CQs from anyone new. Stay near the radio."
- **Pressing Auto again** switches it off and lets the contact under way finish. **Stop ends the contact and turns Auto off**, so that the next caller doesn't start it again. Pressing a row yourself goes first, and Auto carries on after it.
- **It goes off by itself** when you leave the app, switch off, choose another mode than FT8 or FT4, turn on RX only, the antenna protection stops a transmission, or nobody has touched the radio for 30 minutes: "Auto is off, because nobody has touched the radio for 30 minutes." It never cuts a contact short for that. Another band or frequency turns it off too: "Auto is off, because the band has changed." Nothing that sends by itself goes on with another antenna setting than the one it was switched on for.
- **With RX only on** the button is dimmed: "RX only is on, so nothing can be sent."
- **On the web page** it's there when sending from the web page is allowed and you're in control, and it goes off when the page that turned it on goes away. MCP can see that it's on, and can't change it.

**A quiet spot is found for you**, so FT8 and FT4 have no button for it (owner, 31 December: Auto has its place). When the app opens or changes band, your mark goes to the quietest 50 Hz (FT4 90 Hz) between 300 and 2,700 Hz over the last two turns. If someone lands on it, it moves again by itself, never in the middle of a contact. The big knob moves it 10 Hz a click, and further when you turn faster. It doesn't snap to anything (owner, 31 December): FT8 has no fixed places in frequency, only turns in time. Once you've set it, it stays exactly where you put it until the band changes, and if somebody lands on it: "Someone else is on your spot. Turn the big knob to move." (`warn`). JS8 and WSPR keep their Quiet spot button, which does the same on a press.

**There is no Save QSO here** (owner, 31 December), as a finished contact saves itself. If their last message never comes, the tries run out: "No answer from DL1ABC. Not saved." A late RR73 still saves it, and Logbook's New adds it by hand.

### The map: FT8, FT4, JS8, WSPR and HFDL

**View: Map** puts the stations on a map in place of the list and the strip (owner, 31 December: "a live map view to complement the list view", the big one, option A). Picture: `docs/images/ft8-map.png`. RTTY, PSK, Olivia and SSTV have no map: nothing in those signals says where they come from.

- **Places:** map 600 x 225 px at x 16, y 152, with you in the middle; the right side from x 632, 15 letters a line, five lines of 24 px about the chosen station: callsign, country, distance, strength, and "New country" or "Calling you". Under them what the marks mean, at y 304. Header, status lines and all five buttons are the list's.
- **Three marks, three words** (owner, 31 December): a filled dot is **Contacted**, a ring is **Heard**, a dot in a circle is **You**. Contacted means what it means in the list: in your Contacts on this band and mode. When a contact is saved, their ring fills in. What somebody is doing is said in words, in the status line, for the chosen one: "UA0CALL is talking to OK0CALL.", "JA0CALL is calling CQ.", "PY0CALL is calling you.", "ZS0CALL was heard 6 min ago."
- **Night:** the map shows day and night with a sharp edge, one dot wide at every zoom, as in Bands (owner, 31 December: "let's show night on the live maps", "Have a sharper border on the day-night feature"). Marks and callsigns stay readable on both sides.
- **Live:** it changes by itself after each turn. Those heard in the last minute have their callsign beside them, `text_value` when the last thing they sent was a CQ, else `text_dim`; for older ones the mark gets smaller and dimmer and the callsign goes. After 15 minutes without hearing them they leave (WSPR and JS8 60, HFDL 30, as in their lists). A new band or mode empties it.
- **Calling you:** the callsign is filled like the For you tag, so it doesn't depend on colour.
- **A callsign never covers another one.** Room is given in this order: the chosen one, For you, New, CQs, the rest. Several stations on one spot are one mark: "DL0CALL +2". The ring still goes to each of them.
- **The outer ring goes from person to person** (owner, 31 December). The first click chooses the one most worth answering, the same as the list's first; after that a click right is the next to the east, a click left the next to the west, round from the last to the first. Everybody on the map takes part, also those without a callsign beside them. The chosen one has a box, their callsign, and a dashed line to you along the shortest path. Choice and follow-up rules (nobody chosen at first, let go after 30 seconds) are the list's, and changing Show keeps the one chosen.
- **A press, or Answer,** does what it does in the list. During a contact the line to them is `warn` while you send, `accent` while they do, and dashed like every other line on a map (owner, 31 December).
- **The big knob** still sets your spot: the map fades away as the list does, the strip and the waterfall fill the space, and it comes back after 3 seconds. The inner ring is the power.
- **Zoom is by itself:** World, 8,000 km, 2,000 km, the nearest one with everybody on it. It goes out at once when somebody is beyond the edge, and in only when everybody has fitted for 5 minutes, so that it doesn't jump about. There's no button for it: all five are taken.
- **Where a station is:** from its grid square, else the last one it sent, else the middle of its country, and then the distance says "about". Without your own grid square the map is centred on 0 degrees, with no line and no distances.
- **Coasts:** the built-in ones; from 8,000 km inwards the finer ones of `tools/coast` in OpenX6X00 (Natural Earth, 1:50m, public domain, 314 kB), which are part of the system.
- **Empty:** "Listening. Stations appear here at the end of each turn." in the middle of the map.
- **JS8:** View steps Stations, Messages, Map. A press opens the conversation. **WSPR:** View steps Newest, Farthest, Map; a press does nothing. **HFDL:** View steps Aircraft, Messages, Map: an aircraft symbol where the aircraft said it was, the flight as its name, the ground station you're listening to as a ring with its name; the marks' words are "Aircraft", "Station", "You". WSPR has no contacts, so there every station is a ring and Contacted isn't listed.

## Stations and messages: JS8

```
+------------------------------------------------------------------------------+
| JS8   Listening                                           14:31:24 UTC   5 W |
|       PA0CALL                      v     OH0CALL           DL1ABC            |
| ~~~~~~~~#~~~~~~~~~~~~~~~~~~~~~~~~~~|~~~~~~~~#~~~~~~~~~~~~~~~~~#~~~~~~~~~~~~~ |
|..............................................................................|
|[ 14:31 OH0CALL    N0CALL HOW IS THE ANTENNA?  For you FI  1,818 km   -12 dB ]|
|  14:30 DL1ABC     CQ CQ CQ JO31                       DE    497 km    -3 dB  |
|  14:28 PA0CALL    HB JO22                   Contacted NL    358 km   -18 dB  |
|  14:21 W0CALL     K1ABC SNR -14               New     US  6,762 km   -21 dB  |
|                                                                              |
|                                                                              |
|..............................................................................|
| OH0CALL: hears you at -14 dB, 3 min ago.                              1 of 4 |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|      Mode     |      View     |  Quiet spot  |   Heartbeat   |    Call CQ    |
|      JS8      |    Stations   |   1,500 Hz   |               |               |
+---------------+---------------+--------------+---------------+---------------+
```

| Column | Starts, width | Side | Colour |
|---|---|---|---|
| Time last heard, UTC | 0, 5 | left | `text_dim` |
| Callsign | 6, 10 | left | `text`; "For you" `text_value` |
| Last thing they sent, cut with "..."; grows while it's coming in | 17, 25 | left | `text_dim`, to you `text_value` |
| Tag, as in FT8 | 43, 9 | left | as in FT8 |
| Flag | 53, 2 | left | |
| Distance | 56, 9 | right | `text_dim` |
| Strength | 68, 6 | right | `text` |

- **View: Stations** is one row for each station, newest first, for 60 minutes. **View: Messages** is every message in the same columns. **View: Map** is under "The map" above.
- **A press opens the conversation** with that station, on the running-text screen below.
- **Heartbeat** sends one short "I'm here" (`N0CALL: HB IO91`). Other people's radios answer how well they heard you, and that shows in the status line. **Call CQ** sends one CQ.
- All four speeds are read at once. You send at the one chosen under Mode, starting on that speed's turn: Slow 30 s, Normal 15, Fast 10, Turbo 6. A long message takes several turns, and the header counts them: "Sending, 2 of 3".

## Running text: RTTY, PSK31, PSK63, Olivia

```
+------------------------------------------------------------------------------+
| PSK31   DL1ABC, clear                                        14:33 UTC   5 W |
|                                    v                                         |
| ~~~~~~~~~#~~~~~~~~~~~~~~~~~~~~~~~~~|~~~~~~~~~~~~~~~~~~~#~~~~~~~~~~~~~~~~~~~~ |
|..............................................................................|
| CQ CQ CQ de DL1ABC DL1ABC DL1ABC pse k                                       |
| > DL1ABC DL1ABC de N0CALL N0CALL N0CALL kn                                   |
| N0CALL de DL1ABC - gm, tnx for the call, ur rst 589 589, name Karl -         |
| N0CALL de DL1ABC kn                                                          |
|                                                                              |
|                                                                              |
|..............................................................................|
|     CQ         Answer       [Report]        73         Message               |
| Sends: DL1ABC de N0CALL - tnx for the call, ur rst 599 599, loc IO91 ...     |
| DL1ABC was picked up from the text.                                          |
+---------------+---------------+--------------+---------------+---------------+
|      Mode     |    Save QSO   |     Send     |  Next signal  |   Talking to  |
|     PSK31     |   To Logbook  |    Report    |    1,497 Hz   |     DL1ABC    |
+---------------+---------------+--------------+---------------+---------------+
```

- **The text** (y 204 to 350, 6 lines of 24 px, 76 characters) grows at the bottom like a page: theirs `text`, callsigns `accent`, yours `warn` with ">" in front. Changing frequency puts a `text_dim` line in: "-- 14.070 MHz --". It holds 16,000 characters. Olivia shows its text a few seconds late, RTTY is all capitals.
- **Header left:** the mode, who's there, and how well it's read: "clear", "fair", "weak", or "Nothing here" with the mark on no signal.
- **The messages** (y 356 to 387) are five boxes, 150 px each. The outer ring chooses one, the status line shows exactly what would go out, and a press or button 3 sends it.
- **The likely next message is chosen for you**, never sent: after CQ or Answer it's Report, after Report it's 73, after 73 it's CQ.
- **Holding the knob** on CQ, Answer, Report or 73 lets you change its wording, as holding does on MSG. Emptying it brings the usual wording back. The four are shared by these modes:

| Message | Usual wording |
|---|---|
| CQ | `CQ CQ CQ de {MY} {MY} {MY} pse k` |
| Answer | `{TO} {TO} de {MY} {MY} {MY} kn` |
| Report | `{TO} de {MY} - tnx for the call, ur rst {RST} {RST}, loc {GRID}, name {NAME} - {TO} de {MY} kn` |
| 73 | `{TO} de {MY} - tnx fer qso, 73 es gl - {TO} de {MY} sk` |

`{NAME}` and `{GRID}` come from Settings, System, and a part you haven't filled in is left out. RTTY sends capitals and drops the hyphens.

- **Message:** with a keyboard plugged in, just type. The line shows in place of the first status line, Enter sends it, Esc clears it. While it's being sent you can type the next one. Without a keyboard, button 3 says **Type**, "Message", on it, and a press opens the screen keyboard, where button 5 is Send. A character the mode can't send isn't typed. 200 characters a line.
- **While it's sending** the letters appear in the text as they go out, the header says "Sending", and the big knob does nothing.
- **Their callsign** is picked up from the text after "de". **Talking to** shows it and lets you change it. **Save QSO** lights up once they've sent your callsign and a report, as in Morse's Chat, and what comes later goes into the same entry.
- **The big knob** moves the mark, 5 Hz a click (Olivia 10), and further when you turn faster. When you stop, it settles on the signal under it. At the end of the strip the radio itself tunes on, so you never run out.
- **Next signal** moves the mark to the next signal to the right, and from the last one back to the first.
- **Squelch** is on the page behind Mode, because it's rarely needed. **On** shows text only while there's a signal to read. **Off** shows everything, noise too, for a station too weak to pass.

### Inside a JS8 conversation

The same screen. Button 1 is **Back** and 4 is Quiet spot. The text holds only what this station and you sent each other, each line with its time. The row of messages is JS8's own, seven and Message, 93 px each:

| Message | Status line |
|---|---|
| SNR | "Tells OH0CALL how strongly you hear them: -12 dB." |
| SNR? | "Asks how strongly OH0CALL hears you." |
| GRID? | "Asks where OH0CALL is." |
| HEARING? | "Asks who else OH0CALL hears." |
| AGN? | "Asks OH0CALL to say it again." |
| RR | "Says you got it all." |
| 73 | "Says goodbye." |
| Message | "Your own words. Takes about 45 s to send." once there's text |

It opens on SNR. Other people's radios answer the questions by themselves; yours never does.

### Talking to

The last button in every one-to-one screen: running text, a JS8 conversation, SSTV and Morse's Chat. The owner asked on 31 December for the same buttons in the same places everywhere; a new contact in Logbook has them too.

```
+------------------------------------------------------------------------------+
| PSK31   Talking to DL1ABC                                          14:35 UTC |
|                                                                              |
|..............................................................................|
|[ Callsign             DL1ABC            heard 1 min ago                     ]|
|  Report sent          599                                                    |
|  Report received      589                                                    |
|  Name                 Karl                                                   |
|  Grid square          JO31              497 km, Germany                      |
|  Started              14:32 UTC         14.071497 MHz, PSK31                 |
|                                                                              |
|..............................................................................|
| The inner ring steps through the last callsigns heard.                1 of 6 |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|      Back     |    Save QSO   |    Correct   |               |               |
|               |   To Logbook  |   Callsign   |               |               |
+---------------+---------------+--------------+---------------+---------------+
```

Label at 0, 20 (`text`), value at 21, 16 (`text_value`), note at 39, 35 (`text_dim`). The outer ring chooses a row. The inner ring steps the callsign through the last six heard after "de", and a report through its usual values (RST 111 to 599, JS8 -30 to +20): there the status line says "Turn the inner ring to change it." A press opens the keyboard, and so does button 3: **Correct** (owner, 31 December), or **Add** while the row is empty, with the row's name under it (Callsign, Report, Name, Grid square). Not "Type": the owner took that for Chat's Type, Message, which sends. Nothing typed on this page is ever sent. **Started** can't be changed, so button 3 is empty there; it's when you first sent to them. **Everybody has a page of their own** (owner, 31 December, in place of a button that emptied it), for the last six callsigns heard or typed here:
- The inner ring on Callsign turns to another person and shows their page. Turned back, everything is still there.
- **It turns by itself** to whoever answers you, when you haven't begun with anybody or the last contact is over (a goodbye, sent or heard). Never in the middle of a contact.
- **Typing a callsign corrects it** on this page. Only when this contact is saved and over does another callsign start a new page.
- An unsaved page is never dropped while a saved or empty one can go instead.

**When it's a new contact with the same person** (owner, 31 December: "it can be immediately, you just have to receive the appropriate confirmation"). You may talk to somebody as often as you like, straight after each other too, and each is a contact of its own. No clock and no band decides, only messages:
- **The confirmation is a message of theirs with your callsign and a report in it.** It means they heard you. It lights Save QSO.
- Once saved, the next confirmation lights it again, and saving makes a new entry with its own reports and time. The name, place and grid square stay.
- **Not a new one:** a goodbye or anything else without a report; and a report they repeat because you missed it, when you've neither said goodbye nor answered them afresh in between. Those go into the entry you have.
- The note beside the callsign says "Contacted today on 40m at 14:32 UTC", so nobody saves the same one twice by mistake.

**Save QSO**, "To Logbook", on button 2 as in Morse's Chat (owner, 31 December), puts it in Contacts: "In your Logbook: DL1ABC, Karl, 599 sent, 589 received". It's the same button as on the screen before, and lights up at the same moment: with their confirmation (above), or once you've filled in the report received yourself. Until then: "You can save it once they've sent you a report.", or without a callsign "Add their callsign first." Once saved it's "Saved", "In Logbook", dimmed, and whatever you change afterwards goes into the same entry. Closing the app without saving: "Contact with DL1ABC wasn't saved." and it's still here next time.

## Spots: WSPR

```
+------------------------------------------------------------------------------+
| WSPR   Listening, 1:12 left                              Not sending   0.2 W |
|          OH0CALL   VK0CALL            v            W0CALL                    |
| ~~~~~~~~~~~#~~~~~~~~~#~~~~~~~~~~~~~~~~|~~~~~~~~~~~~~~#~~~~~~~~~~~~~~~~~~~~~~ |
|..............................................................................|
|[ 14:30 VK0CALL    AU Australia      QF22   16,902 km     5 W  20m    -24 dB ]|
|  14:30 W0CALL     US United States  FN42    5,265 km   0.2 W  20m    -19 dB  |
|  14:30 OH0CALL    FI Finland        KP20    1,818 km   0.2 W  20m     -8 dB  |
|  14:28 PA0CALL    NL Netherlands    JO22      358 km     1 W  20m    -21 dB  |
|  14:28 EA0CALL    ES Spain          IN80    1,245 km   0.5 W  20m    -15 dB  |
|                                                                              |
|..............................................................................|
| VK0CALL, 14:30 UTC: 14.097112 MHz, drifts 1 Hz a minute, 0.3 s late. 1 of 41 |
| Last turn: 3 stations, farthest 16,902 km.                                   |
+---------------+---------------+--------------+---------------+---------------+
|      Mode     |      View     |  Quiet spot  |      Send     |     Start     |
|      WSPR     |     Newest    |   1,500 Hz   |  1 turn in 5  |    sending    |
+---------------+---------------+--------------+---------------+---------------+
```

Columns: time UTC (0, 5, `text_dim`), callsign (6, 10, `text`), flag (17, 2), country (20, 14, `text_dim`), grid square (35, 6, `text_dim`), distance (42, 9, right, `text`), their power (53, 6, right, `text_dim`), band (61, 4, `text_dim`), strength (68, 6, right, `text`). 500 rows, kept when you change band.

- **View:** Newest, Farthest, or Map ("The map" above).
- **Start sending** sends in the next turn, then in about 1 turn in 10, 5, 3 or 2 (button 4), picked at random and never two in a row, until **Stop** or you leave the app. It never starts by itself, and it isn't remembered. Header right: "Sends next turn", "Sending, 0:48 left" (`warn`), "Next send in 6 min".
- **Power** has its own steps: 0.1, 0.2, 0.5, 1, 2 and 5 W. It starts on 0.2 W. The power is part of the message, so it can't be anything in between.
- **The big knob** moves the mark between 1,410 and 1,590 Hz, 1 Hz a click.
- A press does nothing here: nobody answers a WSPR signal.

## Spots: HFDL

```
+------------------------------------------------------------------------------+
| HFDL   Shannon, Ireland, 8,942 kHz                                 14:31 UTC |
|  UTC                                                                         |
|..............................................................................|
|[ 14:31 XX123   XX-ABC  870 km W      Request weather for Shannon, Dublin    ]|
|  14:29 XY456   XY-ABC  2,350 km W    Position 51.2 N, 34.6 W                 |
|  14:22 XZ789   XZ-ABC                (no text)                               |
|  14:20         XZ-DEF  1,120 km S    Position 41.6 N, 4.1 W                  |
|                                                                              |
|                                                                              |
|                                                                              |
|..............................................................................|
| XX123: 3 messages.                                                    1 of 4 |
| Heard 212 signals since 14:02 UTC.                                           |
+---------------+---------------+--------------+---------------+---------------+
|      Mode     |    Station    |     Open     |      View     |               |
|      HFDL     |    Shannon    |              |    Aircraft   |               |
+---------------+---------------+--------------+---------------+---------------+
```

Seven rows, no sound strip. Columns: time (0, 5, `text_dim`) under the small heading "UTC" (`small`, `text_head`), flight (6, 7, `text`), registration (14, 7, `text_dim`), distance and direction from you (22, 12, `text`), last message on one line (36, 38, `text_dim`). An aircraft leaves the list 30 minutes after it was last heard; 64 at most. Only a position the aircraft reported counts, never one it plans to be at.

- **A press** opens the aircraft's messages, newest first, in full. Button 1 is Back, the others are empty.
- **View:** Aircraft, one row each, Messages, one row for each message (100 at most), or Map ("The map" above).
- **Station** opens the 16 ground stations, nearest first: a dot for the one you're on (0, 1, `ok`), name (2, 26), distance (29, 9, right), "8 frequencies" (41, 14). A press, or **Listen to** with its name on button 3, goes to it and comes back. The app starts on the nearest one, on its frequency nearest 10 MHz by day or 6 MHz by night. Without a grid square it starts on Shannon.
- **BAND** steps through that station's frequencies. **The big knob** tunes, as always; HFDL is only read within about 20 Hz of the right place, so the status line says "Off the station's frequency. Press BAND to go back." once you've moved.
- Button 5 is empty: nothing here can be sent.

## Pictures: SSTV

```
+------------------------------------------------------------------------------+
| SSTV   Receiving Martin 1, 62%                               14:12 UTC   5 W |
|                                Your time                                     |
|   +----------------------------+[ now     14.230 MHz  Martin 1        62%  ] |
|   |############################|  14:05   14.230 MHz  Scottie 1              |
|   |####### picture ############|  13:51   14.230 MHz  Robot 36               |
|   |####### 287 x 215 ##########|  30 Dec  14.230 MHz  Martin 1    not all    |
|   |############################|  30 Dec  21.340 MHz  Scottie 2              |
|   |                            |  29 Dec  14.230 MHz  Robot 36               |
|   |                            |                                             |
|   +----------------------------+                                             |
| Receiving. About 45 s to go.                                         1 of 27 |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|      Mode     |      Send     |  Start now   |     Delete    |   Talking to  |
|      SSTV     |               |              |               |     DL1ABC    |
+---------------+---------------+--------------+---------------+---------------+
```

Picture at the left (15, 172, 287 x 215 px). The list beside it (x 312, 473 px, seven rows): time today or date, your own, under the small heading "Your time" (0, 7, `text_dim`), frequency (8, 11, `accent`), kind (21, 10, `text`), "62%" or "not all" when it was cut short (33, 8, right, `text_dim`). The top row is always "now". A 3 px line under the header shows how far the picture is.

- **Status line 1:** "Waiting for a picture.", "Receiving. About 45 s to go.", or for an older one "30 Dec, 13:51, your time."
- **Receiving starts by itself** when a picture begins. The outer ring looks through the older ones meanwhile, and the picture follows the ring. **A press** shows the picture as big as the screen allows. Then only **Back** is left, on button 1, and a press is the same.
- **Start now** starts drawing in the middle of a picture whose beginning you missed. The kind is worked out from the signal. Dimmed while one is coming in.
- **Delete** asks first: "Delete this picture?" with Cancel and Delete. Dimmed on "now".
- Every picture is saved with the noise cleaned up, 500 at most; the oldest go first.
- **BAND** steps through the calling frequencies, and **the big knob** tunes the radio, as always.

**Send** opens a level:

```
+------------------------------------------------------------------------------+
| SSTV   Send a picture                                        14:12 UTC   5 W |
|                                                                              |
|   +----------------------------+[ Picture    Test card, 1 of 4             ] |
|   |CQ CQ SSTV                  |  Words      CQ                              |
|   |                            |  To                                         |
|   |   (exactly what is sent)   |  Report     595                             |
|   |                            |  Kind       Martin 1, 1 min 54 s            |
|   |                      N0CALL|                                             |
|   +----------------------------+                                             |
|                                                                              |
|                                                                              |
| Pictures you add on the web page show up here.                        1 of 5 |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|      Back     |               |              |               |      Send     |
|               |               |              |               |               |
+---------------+---------------+--------------+---------------+---------------+
```

- **Picture:** the inner ring steps through the test card (coloured bars, built in), your own from the web page, then the received ones.
- **Words** drawn on it: CQ ("CQ CQ SSTV" and your callsign), Reply ("DL1ABC DE N0CALL" and "UR 595"), 73 ("DL1ABC DE N0CALL" and "73"), Callsign only.
- **To** and **Report** are the ones under Talking to, so a press types, and button 3 says **Correct** or **Add** as there. On the other three it's empty. Reply and 73 need a callsign: "Add their callsign first."
- **Kind:** Martin 1 (1 min 54 s), Scottie 1 (1 min 50 s), Robot 36 (36 s). It starts on Martin 1, or on the kind you last received.
- While sending: "Sending, 0:48 left", the line fills, and the frequency can't change.

## The five buttons

| Screen | 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|
| Choosing a mode | Back | | Open | | Squelch: On, Off, on RTTY, PSK and Olivia; else empty |
| FT8, FT4 | Mode | View: All, CQ, Map | Answer, with their callsign | Auto: Off, On | Call CQ |
| JS8 | Mode | View: Stations, Messages, Map | Quiet spot | Heartbeat | Call CQ |
| A JS8 conversation | Back | Save QSO, then Saved | Send | Quiet spot | Talking to |
| RTTY, PSK, Olivia | Mode | Save QSO, then Saved | Send | Next signal | Talking to |
| WSPR | Mode | View: Newest, Farthest, Map | Quiet spot | Send: 1 turn in 10, 5, 3, 2 | Start sending |
| HFDL | Mode | Station | Open | View: Aircraft, Messages, Map | |
| SSTV | Mode | Send | Start now | Delete | Talking to |
| Send a picture | Back | | Correct or Add, on To and Report | | Send |
| Talking to | Back | Save QSO, then Saved | Correct or Add, with the row's name | | |
| Ground stations | Back | | Listen to | | |
| One aircraft | Back | | | | |

**View: CQ** leaves only CQs, messages to you and your own. While something is sent or waiting to be, the button that sends is **Stop** and Heartbeat is dimmed ("Stop first."). Quiet spot and Next signal are dimmed only while the radio is really sending, so you can move between turns. The rest work.

## Knobs and other buttons

- **Outer ring:** the list, the row of messages, the tiles or the rows of Talking to, whichever is on the screen.
- **Inner ring:** the power, 0.5 W a click, never above Settings, Transmit, Power limits, Digital modes. It shows in the header and works while sending. In the choice of modes, Talking to and Send a picture it changes what's chosen. Nothing in HFDL.
- **Hold:** changes the wording of a message; otherwise nothing.
- **Big knob:** the mark; the radio itself in SSTV and HFDL. Nothing while sending.
- **BAND:** the mode's frequency on the next band, round from the last to the first. Stops what's being sent.
- **DFL** works as always. The PSK preset (500 Hz) sits around your mark and follows it.
- **MSG:** its five messages are dimmed: "Use the messages on the screen." They're for voice and Morse.
- **AM/FM, CW, SSB, A/B:** "Close Digital modes first." The mode belongs to the app.
- **The talk button** stops what's being sent.
- **APP** or **GEN** closes the app and stops anything being sent.

## Words for empty, waiting and wrong

| When | Words | Where |
|---|---|---|
| Just opened, FT8, FT4, JS8, WSPR | "Listening. Stations appear here at the end of each turn." | middle, `text_dim` |
| Two minutes with nothing (WSPR ten) | "Nothing heard on 20m yet. Try another band." | middle |
| Running text, nothing yet | "Turn the big knob until your mark is on a signal." | middle |
| HFDL | "No aircraft heard on this frequency yet." | middle |
| SSTV | "Waiting for a picture." | in the picture's box |
| Clock never set | "The clock isn't set, so FT8 can't be read. Settings, System, Clock." | status 2, `err` |
| 5 or more stations are 0.8 s out or more, on average | "Your clock looks 1.4 s fast. Settings, System, Clock." | status 2, `warn` |
| No callsign | the button that sends dimmed: "Add your callsign first, in Settings, System." | message |
| WSPR, no grid square | the same button dimmed: "Choose your town first, in Settings, System, Grid square." | message |
| RX only | the button that sends dimmed: "RX only is on, so nothing can be sent." | message |
| Outside TX allowed | the Radio service's own sentence | message |
| A row whose callsign didn't come through | "There's no callsign to answer in that message." | message |
| Next signal finds none | "No signals here." | message |
| A bad antenna match | the Radio service lowers the power and says so | message |
| No sound for 5 s | "No sound from the radio." | header left, `err` |
| The service crashed | "Digital modes stopped and has restarted." The lists and any contact start again | message |

"FT8" is the mode in use. Status line 2 shows the first that applies: something wrong, the contact under way, someone calling you, then the usual text. In FT8 and FT4 that is, on a row you can answer and may send to: "Answering DL1ABC makes the radio transmit."

## Remembered

For good: the mode, each mode's kind and band, your mark in each mode, View, Squelch, how often WSPR sends, one power for WSPR and one for everything else (it starts on 5 W), the wording of the four messages, the contact you haven't saved, HFDL's station, SSTV's kind and pictures. Until you switch off: the lists and the text.

## What it borrows

From the Radio service, on opening: the frequency, mode, filter and power, with NR, the noise blanker and the notch off (they damage these signals; DFN can switch them back on), and the microphones shut out while it sends. AGC, PRE and ATT stay as you have them. What it borrowed goes back when the app closes, and the Radio service does the same if a decoder crashes. Nothing here counts as "somewhere you picked to go".

It opens on the mode's frequency in the band you're on, else the band last used in that mode, else 20m. Mode USB-D and the 3.1 kHz filter, except: WSPR the 200 Hz one, SSTV below 10 MHz LSB-D.

**Frequencies:** FT8, FT4, JS8, WSPR and FT2 from OpenX6X00 `sql/params.sql` (types 0, 1, 2, 4, 5). PSK and Olivia from `src/digi_freqs.c`, by region from your grid square, without "20m wide". SSTV from `src/app_sstv.c`: 3.735 and 7.165 in Europe, 3.845 and 7.171 in the Americas, 14.230, 18.160, 21.340, 24.975, 28.680, 50.510. HFDL from `src/hfdl.c`. RTTY Weather: 4583, 7646, 10100.8, 11039 and 14467.3 kHz, set 1.5 kHz lower so the signal is in the middle. RTTY Ham has no list to copy, so these are the usual parts: 1.838, 3.585, 7.045 (Americas 7.085), 10.143, 14.083, 18.098, 21.083, 24.923, 28.083 MHz.

## Data and actions

One service, **Digital** (`docs/services.md`), with one decoder running at a time, each in its own thread. Field names follow that document: `time` in UTC seconds, everything else ends in its unit.

| Look | Fields |
|---|---|
| `state` | `mode` (`ft8`, `ft4`, `js8`, `wspr`, `rtty`, `psk31`, `psk63`, `olivia`, `sstv`, `hfdl`, null when closed), `kind` (text), `doing` (`listening`, `reading`, `armed` for about to send, `sending`), `hz`, `band`, `turn_s` and `turn_time` (length and start of this turn, null without turns), `mark_hz`, `mark_busy`, `watts`, `sending` (null, or {`text`, `ends_time`, `part`, `parts`, `name` of the device that asked}), `can_send` (null, or the sentence that says why not), `clock_off_s` (+ is fast, null when not known), `notice` (null, or a sentence) |
| `rows` (FT8, FT4) | `id`, `time`, `text`, `call`, `to`, `grid`, `country`, `flag`, `lat`, `lon`, `placed_by` (`grid`, `country`, null), `km`, `snr_db`, `late_s`, `mark_hz`, `is` (`cq`, `to_you`, `yours`, `other`), `tag` (null, `new`, `worked`) |
| `exchange` (FT8, FT4) | null, or `call`, `step`, `try`, `tries`, `sent_db`, `received_db`, `can_save` |
| `stations`, `messages` (JS8) | as `rows`, with `hears_you_db`, `hears_you_time`, `speed`, `complete` |
| `text` (RTTY, PSK, Olivia, a JS8 conversation) | `lines[]` {`time`, `text`, `yours`, `calls[]` as start and length}, `quality` (`none`, `weak`, `fair`, `clear`), `heard_calls[]` {`call`, `time`}, `squelch`, `signals_hz[]` |
| `spots` (WSPR) | `time`, `call`, `grid`, `country`, `flag`, `lat`, `lon`, `placed_by`, `km`, `power_dbm`, `band`, `snr_db`, `drift_hz` (a minute), `late_s`, `hz`; and once `send_every`, `next_time` |
| `aircraft`, `aircraft_messages`, `ground_stations` (HFDL) | `flight`, `registration`, `lat`, `lon`, `km`, `direction`, `time`, `text`, `count`; for stations `id`, `name`, `lat`, `lon`, `khz[]` |
| `pictures` (SSTV) | `id`, `time`, `hz`, `kind`, `complete`, `yours`, `file`; and once `now` (null, or `kind`, `percent`, `left_s`) |
| `contact` | `call`, `sent`, `received`, `name`, `grid`, `time`, `hz`, `mode`, `saved` |
| `wording` | the four messages |

| Door | Actions |
|---|---|
| Listen | `open {mode, kind}`, `close`, `band {by}`, `tune {hz}`, `mark {hz}`, `clear_spot`, `next_signal`, `squelch {on}`, `ground_station {id}`, `start_now` |
| Change | `picture_delete {file}`, `picture_add {file}`, `picture_change {file, name, note}`, `wording {name, text}`, `talk_to {call}` (another person's page), `contact {fields}` (corrects this one), `contact_save` |
| Send | `answer {id}`, `auto {on}` (point 37; never for MCP), `call_cq`, `heartbeat`, `say {text, to}`, `message {name, to}`, `beacon {every}`, `picture {id, words, kind}`, `watts {watts}`, `stop` |

View belongs to each screen, so the web page can look at another view than the radio does. A Send action is refused while someone else's is going out.

**From others.** Radio: `borrow` (speaker on, `touch` "share"), `tune`, `filter`, `receive`, `give_back`, and `start` with `why` "digital", `sound` "linux", a `hold_ms` of 900 and the watts. Sound: `ox62.radio` to listen, `ox62.send` to send. Settings: callsign, name, grid square, power limit, and Settings' `keep` under the name `digital` for everything under Remembered (it isn't in the list of settings). Logbook: `contact_add`, `contacts` (for New and Contacted), and `heard_add` for every callsign read, in running text only after "de" or when seen twice. Heard feeds the map, and PSK Reporter if Report stations heard is on. Stations: `country_of`.

**Take from OpenX6X00:** `src/ft8/` (qso, worker, gfsk, msg_encode), `src/js8/`, `src/wspr/`, `src/psk*`, `src/olivia*`, `src/rtty*`, `src/sstv/`, `src/hfdl*.c` with dumphfdl, `src/digi_qso.c`, with their tests.

## On the web page

The same modes, lists, text and pictures, with the five buttons under them.

- **Sending** works as at the radio when Settings, Connect, Web server, Transmit allows it. Otherwise the button that sends is dimmed: "Sending from the web page is off. It's in Settings, under Web server." Someone who's only watching sees "Take control of the radio first."
- **It stops within a second** if the page that started it is closed or loses its connection, and when anyone touches the radio: a contact, a CQ, a picture and WSPR's turns alike. The radio's header says which device it is: "Sending from Phone".
- A tap on a row chooses and answers in one go, so the row asks first: "Answer DL1ABC?" On a phone the country, the time and the tag go on a second line.
- Typing is the page's own box. SSTV also has **Add picture** (JPEG or PNG, up to 10 MB, cut to fit) and **Download**. The text has **Copy**.
- The waterfall is the sound strip, tapped to move the mark.
- **On a computer the map stands beside the list,** both at once, and choosing in one chooses in the other. On a phone it's under View, as on the radio. A tap on a station chooses it, and the same question follows before anything is sent.

MCP can use Look and Listen only: every mode, on VFO B, with the same lists. It has no way to reach Change or Send. Opening the app takes the radio back from it, and while the app is open MCP can read the lists but not change the mode, band or mark.

## It never

Sends without a press, or answers a CQ or a question by itself (except with Auto switched on), goes on calling after you leave, moves the radio's clock, or puts a station you only heard into Contacts. MCP can't make it send.

## From OpenX6X00

- **As it is:** the grid of modes; the decoders; the row's order of message, tag, country, distance and strength; the sound strip with callsigns over the signals; the list stepping aside while you turn the knob; the timing, the 6 tries and the late RR73; the text colours; WSPR's columns and powers; SSTV's picture on the left; every frequency list.
- **Refined:** one page of buttons instead of three to seven. FT8 sent by itself here as soon as someone called you; now that only happens with Auto on, and it starts off. Your mark stays put when you answer. Quiet spot does what you did by eye. The newest is at the bottom and the list follows, as it was. The time is on the first row of a turn, which gives a row back to stations. The likely next message is already chosen in running text. SSTV has one level for sending in place of an eight-line menu. WSPR lists country and distance, with the rest in the status line. HFDL starts by itself on the nearest station and shows aircraft, not frames.
- **FT2** is in (decision 66): everything said here of FT4 is true of FT2 too, with turns of 3.75 s, a signal 167 Hz wide and 2.47 s long.
- **Left out:** GhostNet and JTTY (the design leaves them out). Tiles, and the choice of row style (one list is enough). AA CQ and Gatherer as buttons of their own (Auto does both). Hound (for expeditions). CQ modifiers, Retries, Hold Freq, CQ limit (one good value each). Time Sync (the clock has its own settings). Tune for an outside tuner (the ATU button). JS8's groups, relays, inbox, APRS, alerts, translation and automatic answers (each a hobby of its own, or it sends without you). TNX and QRZ messages (Message does it). WSPR band hopping (Bands does the comparing) and WSPRnet (the design has one public map). HFDL's radar view (its map is under Show). Files of received text (the web page has Copy). Robot 8 and Robot 72 for sending.

## To prove on a real radio

Nothing here has run on an X6200. OpenX6X00's own screens were run on a PC with made-up signals to check the lists, not the sending. To try: the delay from our clock to the air (FT8 needs 0.5 s, give or take 0.2); the sound level into the chip (`radio-chip.md` 10.4); decoding FT8 and drawing the screen within a turn; dumphfdl beside everything else; whether the talk button can be shut out in USB-D; the RTTY frequencies, which need a second look against the band plans.
