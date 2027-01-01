# Messages, questions and codes

**Its reason:** the radio tells you what happened, or asks before it does something you can't undo, in the same way everywhere.

Display draws all of these. Other services ask for one with `tell` or `code` (section 8), or it follows from their state.

## 1. Four kinds

**A message.** It goes away by itself and never takes a knob or button.

```
+------------------------------------------------------------------------------+
|                                                                              |
|           (whatever was on the screen stays as it is)                        |
|                                                                              |
|                                                                              |
|                  +------------------------------------------+                |
|                  |  (tick)   Saved to Memories              |                |
|                  +------------------------------------------+                |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|     Radio     |    Transmit   |  (Display)   |    Connect    |     System    |
+---------------+---------------+--------------+---------------+---------------+
```

**A question.** Only for what can't be undone, or stops the radio working for a while.

```
+------------------------------------------------------------------------------+
|                                                                              |
|           +------------------------------------------------------+           |
|           |                                                      |           |
|           |  Delete this recording?                              |           |
|           |                                                      |           |
|           |  31 December 00:14, 14.205 MHz, 0:42.                |           |
|           |  You can't bring it back.                            |           |
|           |                                                      |           |
|           +------------------------------------------------------+           |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|     Cancel    |               |              |               |     Delete    |
+---------------+---------------+--------------+---------------+---------------+
```

**Something that takes a while**, when you can't go on meanwhile:

```
+------------------------------------------------------------------------------+
|                                                                              |
|           +------------------------------------------------------+           |
|           |                                                      |           |
|           |  Joining Home Wi-Fi                                  |           |
|           |                                                      |           |
|           |  [##############----------------------------]        |           |
|           |  Try 2 of 3                                   40%    |           |
|           |                                                      |           |
|           +------------------------------------------------------+           |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|     Cancel    |               |              |               |               |
+---------------+---------------+--------------+---------------+---------------+
```

**A code** (section 6).

| | Message | Question, wait, code |
|---|---|---|
| Box | centred, 54 high (80 with two lines), as wide as its words, 528 at most. Bottom edge at y 410; on the main screen at y 340, above the two knob lines | centred between y 116 and 427, 560 wide; `veil` over what's behind |
| Ground, frame | `dialog`, `control_border` | the same |
| Words | 20 px, `text_value`, at most 40 letters a line, 2 lines | title 20 px `text_value`, up to 44 letters; words 17 px `text`, up to 48 letters, 4 lines |
| Sign, 26 px | tick `ok`, i `info`, triangle `warn`, cross `err` | none |
| Stays | 3 s, 5 s with two lines, 6 s for `warn` and `err` | until answered or done |

- A new message replaces the one that's there. The same one again within 3 s only starts its time again.
- The two knob lines at the bottom left of the main screen are never covered.
- **Buttons under a question:** 1 is always the safe one, 5 does it, the rest are empty. 5 is `tx_bg` when it deletes or sends. A press of the double knob does nothing here, so a slip can't delete.
- **APP and GEN** are button 1. Volume and the big knob go on working.
- What a dimmed button or row says when pressed is a message with the triangle.

**Which wins:** empty battery, then a code, a question, a wait, a message. A lower one waits until the higher is gone; a message waits at most 10 s and is then dropped.

## 2. How they're worded

One plain sentence. What happened, then what to do. No numbers of errors, no "Error", no "please". A question's button says the deed: Delete, Install, Remove, never Yes or OK.

## 3. Sentences used everywhere

Why it can't send, from Radio (`state.can_send`). Digital modes, Morse, MSG, Antenna check and the web page show them as they are. The words are those in `src/radio/rules.cpp` and `sending.cpp`:

| When | Words |
|---|---|
| RX only | "RX only is on, so nothing can be sent." |
| Outside TX allowed | "This is outside the ham bands. TX allowed is in Settings, under Transmit." |
| FM radio, airband, and above | "FM radio and airband are only for listening." Over 137 MHz: "Above 55 MHz the radio is only for listening." |
| Outside 0.1 to 55 MHz | "The radio can only send from 0.1 to 55 MHz." |
| Trainer | "The trainer is on, so your key only makes a tone." |
| Chip silent for 3 s | "The radio chip isn't answering." |
| Too hot, and it isn't somebody at the radio who talks | "The radio is too hot to send by itself. Let it rest." On the web page: "The radio is hot, so nothing is sent from the web page. Let it rest." |
| An app listens by itself, like Scanner | "An app has the radio for listening only." |
| A few seconds after RX only or TX allowed changed | "The radio isn't ready to send here yet. Try again in a few seconds." |
| Another radio than an X6200, like an X6100 | "This radio isn't an X6200, so nothing can be sent." |
| Its firmware is being written | "The radio's firmware is being updated." |
| The chip's own settings can't be right | "The radio chip's own settings are damaged, so nothing is sent. Switch the radio off and on." |
| Something else is sending, the tuner too | "The radio is already sending." Tuning, or starting something that needs the radio, then says "Wait until the radio has finished sending." |
| Web page, Transmit off | "Sending from the web page is off. It's in Settings, under Web server." |
| Web page away, Transmit is At home | "Transmit is only on at home." From the Web server, as only that one knows where the page is |
| Web page not in control | "Take control of the radio first." |

| Other | Words |
|---|---|
| Bad match for 300 ms | "Bad antenna match, so the power is lower." Once in each transmission |
| Built-in tuner | "Tuning..." then "Tuned. SWR 1.3", "No match found. Try the other antenna or a new length." or "The tuner didn't start." |
| Locked, any knob or button | "Locked. Hold FST to unlock." |
| MCP by the volume knob | "MCP is on." / "MCP is off." |
| MCP has borrowed the radio | staying, `info`: "MCP is listening on 7.074 MHz. Touch anything to stop it." for its first 5 s |
| A person ends it | "You have the radio back." |
| Chip's own warnings, in every app, on receive too. The same one again after 30 s while sending, else after 5 minutes | "The battery is too hot." / "The battery is too cold." / "The radio is hot. Let it rest." / "The power supply is too low." |
| Esc in another app while a message goes out or waits to repeat | "The message has stopped." |
| A message ends before it was whole | Radio's reason for it, like "RX only is on, so nothing can be sent." |
| The Morse key, with Bluetooth headphones | "Bluetooth headphones don't have your own Morse tone." Once each time they're put on |
| The hotspot goes off by itself | "The hotspot has stopped. Turn it on again." |
| Saved | "Saved to Memories." and the like: the thing, then where |
| Sleep timer, a minute before | staying, `warn`: "Switching off in 1 minute. Press any button to stay on." Any button, knob or key at the radio takes it away and turns the timer off (`stay_on`) |

**Tags in the frequency bar** are the small line above your callsign, signed off by the owner: RX (RX only, `tx_bg`), SPL, RIT, XIT, each only while it's on, then NR, NB and DNF. TX takes RX's place while sending, and TRAINER does in `warn`. MCP isn't there: it has its icon at the top left. REC belongs to the same line but isn't drawn yet, see `maps/gaps.md`.

## 4. Sending from the web page

- **While it sends:** the station name at the left of the frequency bar gives way to **"Sending from Phone"** on `tx_bg`: the device's name as you gave it. The signal meter shows power and match, as for any sending.
- **It stops** when the button is let go, 0.9 s without a renewed hold, after 3 minutes, when the connection drops, when RX only comes on, and **when anyone touches a knob, button, key or microphone at the radio**. That touch only stops it and takes control back; it does nothing else.
- Afterwards on the radio, only if it was cut off: "Stopped Phone, you have control." / "Phone's connection dropped, so it stopped sending."
- On the page: "You're sending" with the seconds. Then what ended it: "Someone is at the radio." / "3 minutes is the limit. Press again." / "The connection dropped, so the radio stopped." / "Sending from the web page was turned off." / "Somebody else took control of the radio."
- **Someone takes control without sending:** 3 s message, "Phone is in control. Touch anything to take over." Its name stays in small letters under the station name.
- Radio keeps the hold and its limits, not the Web server and not Display. If either of them stops, sending stops too.

## 5. Starting, restarting and not working

Every part is watched. One that stops is started again within 1 s, and so is one that has hung for 10 s. Sound, Station names, Digital modes and System have 30 s, as some of their work takes long.

| When | What you see |
|---|---|
| Switching on | the splash. The main screen comes when Display and Radio are up, with everything as you left it. The rest follows and nothing waits for it |
| Not up yet | battery dimmed until its value can be trusted (about 15 s); the clock `--:--` until something has set it; icons dimmed; the picture says "Starting the radio..." until the first packet |
| An app whose part isn't up yet | the app opens, with "Starting Morse..." in the middle, and goes on by itself |
| The radio chip doesn't answer in 60 s | question, no buttons but 5: "The radio chip doesn't answer. Switch off, wait 10 seconds, and switch on again." Switch off. **Not when a firmware write was broken off** (decision 74): then it's "The radio firmware isn't finished. Leave the radio on and plugged in, and press Write again." Button 5: Write. Settings and the web page still work under it, with GEN |
| It goes silent later, 3 s | meter and picture empty, `warn` message staying: "The radio chip isn't answering." Sending stops. Goes away by itself when it's back |
| Not firmware 1.0.8 | message once a start: "Radio firmware 1.0.7 isn't the one OX62 was tested with. See Updates." |
| A part stopped and is back | "Morse stopped and has restarted." 5 s |
| Three times in 5 minutes | it's left off until the next start. "Morse keeps stopping. See System, About, Fault reports." Its tile says "Not working" |
| Radio itself stops | sending ends within 1 s, sound and picture pause about 2 s: "The radio part has restarted." Three times: the whole radio restarts |
| Display stops | the picture stands still for up to 3 s, then the main screen: "The screen has restarted." You go on hearing |
| Everything hangs | the processor's own timer restarts the radio after 30 s |
| A setting, or that RX only is on, can't be written to the card | "Your settings aren't being saved. The card may be full." `err`, once until it works again. Everything goes on from memory |
| The settings file can't be read | the last good copy is used: "Your settings were damaged. Yesterday's copy is back." None: the first switch-on starts |
| Started from the other copy | `care.md` 1 |

| Part | Is called | If it's off |
|---|---|---|
| Radio, Settings, Display | The radio part, Settings, The screen | the radio restarts |
| Sound | Sound | no messages, recordings or Bluetooth sound; the speaker goes on, the chip does that |
| Stations | Station names | names, Broadcasts |
| Digital, Morse, Scanner, Antenna | the app's name | that app |
| Activity, Flights, Weather, Bands | Online | those four apps |
| Web, Mcp, Usb | The web page, MCP, The USB cable | that way in |
| System | System | Wi-Fi menus, updates, backup |

Each time a fault report is saved: which part, version, the last 200 lines it wrote, where it was. Callsign, grid square, passwords, keys and network names are taken out first. The newest 10 are kept.

## 6. Codes

**A device on the web page, or an MCP connection:**

```
+------------------------------------------------------------------------------+
|                                                                              |
|           +------------------------------------------------------+           |
|           |                                                      |           |
|           |  Let a new device in                                 |           |
|           |                                                      |           |
|           |              4 8 2   9 1 6                           |           |
|           |                                                      |           |
|           |  Type this at x6200.local on "Phone".                |           |
|           |  [########################----------]        1:24    |           |
|           |                                                      |           |
|           +------------------------------------------------------+           |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|     Cancel    |               |              |               |               |
+---------------+---------------+--------------+---------------+---------------+
```

| | Web page | MCP connection |
|---|---|---|
| Asked for by | the page at home, or Settings, Web server, Show the code | the web page, New connection |
| Title | "Let a new device in" | "Let MCP in" |
| Words | `Type this at x6200.local on "Phone".` or, from Settings, "Type this in the browser." | `Type this on the web page to add "Laptop".` and "It can listen and tune. It can never transmit." |
| Right code | "Phone is in." | "Laptop is added. MCP is on." The key shows once, on the page |

- Six digits, 48 px, two groups of three. Good for 2 minutes, with a bar. Cancel ends it.
- **3 wrong tries** end it: "Three wrong tries, so that code is gone." The next one from the page: after 30 s, then twice as long each time, to an hour. The page says "Wait 4 minutes, or press Show the code at the radio." Showing it at the radio, or a right code, starts that again.
- One code at a time. A second request: "Another code is on the screen."
- A page away from home can't make a code appear. It says: "At the radio, open Settings, Connect, Web server, and press Show the code."
- While a six-digit code is on the screen, and 2 s after, the Screen tab's video is blank and says "Look at the radio itself." (`maps/web-and-mcp.md` 5). A password's box alone is empty there (`keyboard.md`). In a screenshot the box of either is empty: Display fills it in the copy it saves, never on the screen.
- It comes through the rain and a dark screen. It isn't shown while sending; the page says "The radio is sending. Try again."
- 16 devices and 8 connections at most: "Remove a device first, in Settings."

**SSH**, when it's turned on, and again with Show the password:

```
+------------------------------------------------------------------------------+
|                                                                              |
|           +------------------------------------------------------+           |
|           |                                                      |           |
|           |  SSH is on                                           |           |
|           |                                                      |           |
|           |  User      ox62                                      |           |
|           |  Password  h7Km-p3Wt-x9Rd                            |           |
|           |  Address   x6200.local  or  192.168.1.50             |           |
|           |                                                      |           |
|           |  Off again when you restart.                         |           |
|           |                                                      |           |
|           +------------------------------------------------------+           |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|     Close     |               |              |               |    Turn off   |
+---------------+---------------+--------------+---------------+---------------+
```

With Root access on, the user line says "ox62 or root" (`terminal.md`). 12 letters and digits that can't be mixed up (no 0, O, 1, l, I), new each time. Close leaves it on. On your home network only, 3 tries a connection. Not on a network: "Join a network first."

**The hotspot's password** and **square code** are cards of the same kind, with Close.

## 7. When left alone

| After (Settings, Display) | What happens |
|---|---|
| Rain after | falling code over the whole screen, in `saver` and `saver_head`; in 1-bit, ink on paper. Sound goes on |
| Dim timer | the light goes to Dim to |
| Dark timer | dark, nothing drawn |

- They count together from the last touch at the radio. Dimming works on the rain too.
- **The first touch only brings the screen back** and does nothing else. Except the talk button and the Morse key: they work at once. Volume too, because you want that without looking.
- **It ends at once and doesn't start** while: sending, by anyone; the battery is at 5% or less; a question or code is on the screen; the big knob has moved in the last minute; a picture or chart is coming in on the screen you're looking at.
- A message doesn't end it, except `err` ones.
- The web page and MCP don't wake the screen by listening or tuning.

## 8. Data

Display `tell {text, kind}` with `kind` ok, info, warn or err; `code {kind: "web", "mcp", "bluetooth" or "ssh", code, name, seconds}`, and the same with `seconds` 0 to take it away. Everything else Display reads from the services' Look doors.

**Which door a press comes through matters.** `press`, `turn`, `type`, `code` and `tell` are on **Change**, which MCP can't open. A press that may send is on **Send**, as its own action, which only the Web server can open. So nothing MCP asks for can end in sending.

**On the web page** messages show at the bottom, questions in the middle, same words. A question asked on the page is answered on the page, one asked at the radio at the radio. Codes never show on the page.

**Never:** a message that needs a press to go away, a question for something you can undo, a sound without Button beeps on, or a code sent anywhere.

## 9. From OpenX6X00

- **As it is:** messages that don't take the focus, the six-digit code with its waits, the blanked video, the rain, the chip's warnings, and the battery rules.
- **Refined:** one look for all of them, plain sentences, the safe answer always at the left, and who is sending is always on the screen.
- **Left out:** the list of messages waiting in line (the newest matters), spoken messages, and pop-ups for news.
