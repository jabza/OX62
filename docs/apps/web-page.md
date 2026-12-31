# The web page

**Its reason:** you can use the radio from a phone or a computer, at home and away, without installing anything.

Written on 31 December 2026 from DESIGN.md ("The web page"), `maps/decisions.md`, `maps/ready.md`, `maps/rights.md`, `maps/best.md`, `maps/best-rest.md`, `maps/web-and-mcp.md`, `docs/services.md`, the other papers in `spec/`, and OpenX6X00's `remote_server.c`, page and manual. Pictures: `docs/images/web-page.png`, `web-page-phone.png`, `logbook-web.png`.

**Nothing here has been tried on a real X6200.** Numbers marked (measured) were measured on a computer; the rest are limits we set, or sums.

Two programs carry it: the page itself (plain HTML, CSS and JavaScript modules in `/usr/share/ox62/web`, nothing from outside) and `ox62-web`, the web server. Neither knows anything about the radio by itself. They ask the other services, and the services say no where no is the answer.

**Words used here.** *Window*: one open page, a tab in a browser. *Device*: a browser that was let in with a code. *Encrypted address*: the one that begins with https. *In control*: the one window whose presses the radio obeys.

## 1. Getting in

### Three ways to the same page

| Way | Address | Look, listen, tune | Send, passwords, New connection, backups | Screen tab |
|---|---|---|---|---|
| **Home** | `http://x6200.local`, or the number address `http://192.168.1.62` | yes | no | yes |
| **Home, encrypted** | `https://x6200.local`, or `https://192.168.1.62` | yes | yes | yes |
| **Away** | `https://` and your own web address, through the tunnel | yes | yes, but not New connection, and not bringing a backup back. Sending only if Transmit is Home and away | no, and not shown |

- Some older devices can't open names like `x6200.local`. Settings, Connect shows the number address on the radio.
- The radio's own hotspot counts as home. Its number address is `10.42.0.1`.
- Which way a request came is known from the door it came in by, never from anything it says about itself.
- Ports 80 and 443, nothing else. All of it, sound and video too, is on the port the page came from, because Firefox accepts a self-made certificate for one port only.

### The first visit

Not let in yet, so the page is only this card, in the middle, in the radio's theme:

```
+--------------------------------------------------+
|  OX62                                            |
|                                                  |
|  Let this device in                              |
|  Its name                                        |
|  [ Phone                                      ]  |
|                                                  |
|  [              Show the code               ]    |
|                                                  |
|  To talk, send or type passwords, use the        |
|  encrypted address.              [ Go there ]    |
+--------------------------------------------------+
```

1. **Its name** is filled in: "Phone", "Tablet" or "Computer", by the size of the screen and whether it's touched. 1 to 31 characters of `A-Z a-z 0-9 space _ . / ' -`. Anything else can't be typed. If the name is in the list for the same way already, " 2" goes after it.
2. **Show the code.** The radio shows the card "Let a new device in", `Type this at x6200.local on "Phone".`, six digits and a bar (`notices.md`, "Codes").
3. The page now says "Look at the radio. Type the six digits it shows." with a box for six digits (the phone's number pad), the same bar running down, and **Let me in**. The sixth digit doesn't send by itself. Only this browser can use the code it asked for.
4. Right: the page opens on the Radio tab, and the radio says "Phone is in."

**From away** the page can't make a code appear, or any stranger who found the address could cover the radio's screen with codes. Step 2 isn't there. It says: "At the radio, open Settings, Connect, Web server, and press Show the code. Then type it here."

### The code

| Rule | |
|---|---|
| Made by | the kernel's random source, 000000 to 999999 |
| Good for | 120 s, then "That code ran out. Ask for a new one." |
| How many at once | one for the whole radio, whoever asked: "Another code is on the screen." Show the code at the radio takes the place of one that a page asked for |
| Who may use it | one that a page asked for: only that browser, at that address (`ask`, section 6). So nobody can use up or use a code you asked for, and one that was read on plain http is no good at the encrypted address. One shown at the radio: whoever types it first, at any address |
| While the radio sends | "The radio is sending. Try again." |
| Wrong once, twice | "That isn't the code. 2 tries left." / "That isn't the code. 1 try left." |
| Wrong three times | "Three wrong tries, so that code is gone." |
| Next one from the page | 30 s after the last one was asked for. After each one that wasn't used (wrong tries, ran out, Cancel) the wait doubles, up to an hour, so nobody on your network can keep the radio's screen covered with codes: "Wait 4 minutes, or press Show the code at the radio." Under a minute it says seconds |
| The wait starts afresh | after a right code, and after Show the code pressed by a hand at the radio. Pressed on the page, or on the Screen tab, it follows the waits like any other: otherwise somebody with a stolen key to the plain address could try three codes a second until one opens the encrypted one |
| From away | a wrong code, and any code while there's none, get the same answer: "That isn't the code. Gone from the radio's screen? Then show a new one there." So a stranger doesn't learn whether one is there |
| Compared | in constant time. The code is kept in memory only, never on the card or in the log |
| Taken away | by a right code, by the third wrong one, at its end, and by Cancel at the radio |

At the longest wait a stranger on your own network has about 1 chance in 14,000 a day. Tries from every way count together.

### What a device keeps, and what the radio keeps

| Where | What |
|---|---|
| **In the browser**, as a cookie the page's own code can't read | a random key of 256 bits, for 400 days, which is the longest browsers allow. Each visit makes it 400 days again |
| **In the browser**, as ordinary settings | Listen's volume, which row was open under the picture, the lines of a paper log not saved yet |
| **On the radio** (`/data/ox62/web`, readable by the web server only) | for each device: its name, the way (home, encrypted or away), when it was let in, when it was last used, and the SHA-256 of its key. Never the key |

- **The code is asked for once for each address.** `x6200.local`, the number address, their encrypted twins and the address from away each have a key of their own. The page says so under the box when it's asked again: "Each address needs its own code."
- **Why the encrypted address asks again:** the key you got over plain http may have been read by someone else on the network. With it they can do what the plain address allows ("What stays possible", section 6) until you remove that device. If it opened the encrypted address too, they could send with your radio.
- The cookie on plain http is `ox62`: `HttpOnly; SameSite=Strict; Path=/; Max-Age=34560000`. On the encrypted address and from away it's `__Host-ox62`, with `Secure` as well. Each door looks only at its own.
- At most **16** devices. The 17th: "Remove a device first, in Settings."
- A device let in over Wi-Fi is still in when the radio changes to the cable, at the same address.
- The list is left out of backups and fault reports. A factory reset of everything empties it.

### The list of devices

Settings, Connect, Web server, Devices, on the radio and on the page. Newest use first.

| Column | Example |
|---|---|
| Name | Phone. Yours has "this one" behind it |
| Way | Home / Home, encrypted / Away |
| Last used | now / 5 min ago / 30 Dec |

- **Remove**, on each row: `Remove "Phone"?` "It needs a new code to get back in." Cancel, Remove.
- **Remove all:** "Remove every device?" "Each one needs a new code." Cancel, Remove. Shown from away, and not changeable there.
- Empty: "No devices yet. Use Show the code."
- Removing works at once: its key is gone, its sockets close within a second, and what it was sending ends first. That page then shows the card for the first visit with "This device was removed. It needs a new code."
- **An MCP connection that device added stays.** It has its own list, under MCP server.

### The encrypted address

Why it's there: a browser gives the microphone only to an encrypted page, and a password mustn't cross the network in the open. **On plain http** the page therefore has everything but these, and they aren't hidden:

| On plain http | What you see |
|---|---|
| Hold to talk, while Transmit is on | there, dimmed. A press opens the card below |
| Everything else that sends: messages, Morse, Call CQ, Start in Antenna check, Tune | dimmed: "This needs the encrypted address." A press opens the card below |
| A box for a password or a key | the box is dimmed, with the same words |
| New connection, backups, the certificate for LoTW | the button is dimmed, with the same words |

**The card**, before the browser gets its say:

> **Going to the encrypted address**
>
> Browsers only open the microphone on an encrypted address, and passwords belong there too. This one is https://x6200.local.
>
> Your browser will say that the connection isn't private. The radio made its own certificate, and nobody outside has confirmed it. What you send is encrypted all the same.
>
> - Chrome, Edge: Advanced, then Proceed.
> - Firefox: Advanced, then Accept the Risk and Continue, or Proceed.
> - iPhone, Safari: Show Details, then visit this website.
>
> Do this on your own network. Among strangers, the same warning could mean that somebody is in between.
>
> The warning comes for each address. It comes again when the radio's name or address changes, and in Chrome after about a week. A new code is needed there too, once.
>
> Stay here | **Go there**

- **Go there** opens the same host with https, on the same tab of the page. The radio never sends a browser there by itself, and never tells it to stay there (no HSTS): then the plain address would be lost, and a certificate that is made again would lock you out.
- After Go there the first visit's card comes once more, for the new key.
- On the encrypted address nothing on the page is dimmed for this reason, and the card is never seen.

**The certificate**

| | |
|---|---|
| For | `x6200.local`, the radio's own name with `.local`, its number addresses on Wi-Fi and the cable, `10.42.0.1` |
| Made by | the radio, with a key (P-256) that never leaves `/data/ox62/web`. One of its own for each radio; none is in the download |
| Made when | the clock is right: the year is 2026 or later. A radio without the date can't, and says so: "The encrypted address comes once the radio knows the date. Let this device in here first: it brings the date along." |
| Good for | 800 days. iPhones refuse more than 825 |
| Made again | with the same key: when the name or a number address isn't in it, 30 days before it ends, and when its dates don't fit the clock. Looked at every start and once a day. The server takes the new one without a restart, and open pages stay open |
| What it proves | that nobody can listen in or change anything afterwards. **Not** that it's your radio: only the code on its own screen shows that |
| When the browser forgets that you accepted it | the page can't reach the radio any more and doesn't learn why. So on the encrypted address the bar "The radio doesn't answer" also says after 10 s: "If it's on, load this page again: the browser may ask about the certificate." with **Reload** |

**Downloads there.** Chrome's own downloader doesn't take the exception you made for the certificate. So the page fetches every file itself and hands it to the browser as finished (`fetch`, a blob, a link with `download`). For a recording over 500 MB that needs too much memory: "This one is too big for the encrypted address. Get it at http://x6200.local."

### Away from home

Set up in Settings, Connect, Away from home: Web address, Tunnel key, Status, and the two switches. On the page the group begins with what you should know first:

- "You need a web address of your own at Cloudflare."
- "Cloudflare carries it, so Cloudflare can read what passes, passwords too."
- "Hours of listening from away are a grey area in Cloudflare's terms."

| Step on the page | Words |
|---|---|
| 1 | "At Cloudflare, make a tunnel and copy its key." Tunnel key takes the bare key, or the whole command Cloudflare gives you: the page cuts the key out. Else "That isn't a tunnel key." |
| 2 | "Add these two rows there, in this order." `your address`, path `^/mcp`, to `http://localhost:8082`; `your address`, no path, to `http://localhost:8081`. Each has **Copy** |
| 3 | On. Status goes Off, Starting, No route yet, Running, or Key refused, or No internet |
| On without a key | "Fill in the tunnel key first." |

- **Transmit is the radio's to decide:** Off, At home, Home and away, changed at the radio only. At home, and you're away: "Transmit is only on at home."
- **Not from away:** the Screen tab, a code from the page, New connection, and what's changed only at home (section 4, "Settings").
- Sound is always the small kind there, and stops 30 s after the page is no longer in view.
- `/mcp` that lands here means the rows are the wrong way round. The answer is 404, "MCP's row must be above this one."
- Cloudflare cuts a silent connection after 125 s. Each socket gets something every 10 s at the latest (section 6, "The beat").

### More than one window, and who is in control

- **At most 4 windows at once, 2 of them from away.** The next: "4 windows are open already. Close one first." or "2 windows are open from away already. Close one first." with **Try again**.
- **One window at most is in control,** and only after you pressed for it: a page that opens just watches. That way a look at your phone never takes the radio from somebody's hands.
- There are no kinds of users. Every device that was let in may take control.

**The line of control** is above the row with Listen, always there, one line high:

| Who has it | Left | Right |
|---|---|---|
| Nobody, or somebody at the radio | "You're watching." | **Take control** |
| Another window | "Laptop is in control." | **Take control** |
| You | "You're in control." | **Let go** |
| You, while you send | "You're sending", 0:07 on `tx_bg` | **Stop** |
| Another window, sending | "Laptop is sending." on `tx_bg` | dimmed: "Wait until the radio has finished sending." |
| The radio itself, sending | "The radio is sending." on `tx_bg` | dimmed, the same |
| Nobody, and a touch at the radio took control from a page less than 5 s ago | "Someone is at the radio." | dimmed. Otherwise a page could take it back faster than a hand can turn a knob |

- **Take control** works at once, also from another window: that one then says "Phone took control." It is refused while anything is on air. The radio shows "Phone is in control. Touch anything to take over." for 3 s, and "Phone is in control" stays in small letters under the station name.
- **It ends** with Let go, when the window closes or loses its connection, when another takes it, when the device is removed, and **with any knob, button, key or microphone at the radio**: "Someone is at the radio." It doesn't end by itself when you do nothing. On a phone it also ends when you go to another app or the screen goes dark, because the phone then stops the page.
- **Control belongs to the window, not to the device.** Two windows of one phone are two.
- The lock on the radio (FST) locks its knobs and buttons, not the page.
- If MCP is listening on the radio, the first thing you do in control ends that, as a touch at the radio would.

**What needs control**

| No | Yes |
|---|---|
| Looking at everything, Listen, Playback, Last minute | Whatever moves the receiver or changes what's heard at the radio |
| Every list, map, chart and book | Opening an app that takes the receiver, and all its buttons |
| Logbook: add, correct, bring in, delete, export | Listen to, everywhere |
| Memories: add, rename, move, delete | Every setting, and everything else under Settings that does something |
| Recordings and pictures: play, name, add, delete, download | Pressing on the Screen tab |
| Settings: Save a report, and downloads | Everything that sends |

What needs it is dimmed while you watch. A press says "Take control of the radio first." and the button Take control lights up for 2 s. It isn't taken for you.

### The clock

If neither the internet nor a GPS has set the radio's clock, it takes the time of the page. The page asks for the radio's time, then sends its own and how long the answer took. System changes it only when the difference is over 300 ms and the answer took 1,000 ms at most. Once each time a page opens. Nothing is shown for it on the page.

## 2. The page's frame

### Three tabs

**Radio, Apps, Screen**, the same three on every device, with the icon above the word (the small rail) or beside it. Away from home there are two. The chosen one is `sel_*`. The browser's Back button goes back one step: from a form to its list, from an app to the list of apps.

| Window | Tabs | Radio tab | An app |
|---|---|---|---|
| **Phone**: under 700 wide | a bar at the bottom, 56 high, always there | one column, as in `web-page-phone.png` | list, then a page of its own for what you open. Its buttons stay at the bottom, above the tabs |
| **Phone on its side**: under 500 high | a rail at the left, 56 wide, icons only | the picture takes the height; one row of buttons under it | the same |
| **Tablet**: 700 to 1,099 | a rail at the left, 72 wide, with "OX62" above | as on a wide window; the row under the picture becomes two | one column, as wide as it fits |
| **Wide**: 1,100 and more | the same rail | `web-page.png` | the list at the left, what's open or the map at the right |

Lengths are CSS pixels. Nothing scrolls sideways. A button is 44 high at least. The page can be made bigger with the browser's own zoom, and the letters follow the size set in the browser.

### The top

Three panels, as on the radio, on every tab. On a phone Apps and Screen show only the first line of it.

| Panel | What's in it |
|---|---|
| **1** | the band or the station's name, exactly as at the left of the radio's frequency bar ("20m", "Radio Example"); the frequency "14.100.000"; the mode as a tag, "USB". While somebody sends from a page: "Sending from Phone" on `tx_bg` in the name's place |
| **2** | "SIGNAL" and the bars, with "S7"; while sending "POWER", watts and "SWR 1.3". With squelch closed the bars go to `text_mute` |
| **3** | battery "80%", with the plug while it's plugged in, over the time "00:14", UTC or yours as the radio shows it |

- **The icons,** in one row in panel 3 on a wide window and in the first line on a phone: Wi-Fi, Bluetooth, music, keyboard, GPS, MCP. Same drawings, same rule for lit and dim (`maps/ui-parts.md`). An icon that's dim isn't drawn on a phone.
- **The tags** RX, SPL, RIT, XIT, NR, NB, DNF, TRAINER, and TX while sending, stand under the frequency as on the radio, each only while it's on. "Muted" stands beside the bars while the radio's speaker is muted.
- What isn't known yet is `--`, never a zero.
- The page's title in the browser is the frequency and mode, "14.100 USB", so that you find the tab. While sending "TX 14.100".

### Themes

The page has the theme the radio has (`display.theme`): Matrix, Xiegu or 1-bit, with the radio's own colours, fonts (Share Tech Mono, Ubuntu, Terminus) and any colour you changed. It changes as you change it. The colours are CSS variables made from `maps/theme-tokens.json` when the system is built, so page and radio can't drift apart. No choice for one browser alone.

- The rain isn't on the page.
- In 1-bit nothing fades and the waterfall is dotted, as on the radio.
- What only a colour says on the radio has a word or a mark here too, for screen readers. Each button without words has its name for them.

### Messages and questions

- **A short message** stands at the bottom in the middle, above the tabs, with the radio's words, icon and times (`notices.md`): 3 s, 5 with two lines, one at a time. Those that stay, stay.
- What concerns only you ("Saved.", a refusal) shows on your page and not on the radio. What the radio itself has to say ("Battery 5%. Plug the radio in.") shows on both.
- **A question** stands in the middle with the page dimmed behind it: the question, a line of what happens, Cancel at the left, the deed at the right. Esc is Cancel, and Cancel is the one that Enter presses. A question asked on the page is answered on the page.
- **A question on the radio** that only a hand may answer (WR12, a pairing, a code) shows on the page as "Answer this at the radio." without buttons.
- **A minute before the sleep timer** ends: "Switching off in 1 minute. Press any button to stay on." with **Stay on**. That works for a window that only watches as well.

### When something isn't there

| What happened | What the page shows |
|---|---|
| **No beat for 3 s** (the radio's off, out of reach, or the network is gone) | a bar under the top on `warn`: "The radio doesn't answer. What is shown is from 12 s ago." with **Try now**. The picture stands still and dims, values stay, every button dims. What you held is let go long before: a window in control that hears nothing for 0.9 s lets go of it |
| It tries again | after 1, 2, 4, 8, then every 15 s, and at once with Try now, when the page comes back into view and when the browser says the network is back |
| **Back** | the whole state comes anew, the bar goes, the sound goes on if Listen was on. Control isn't taken again by itself |
| **Switched off** at the radio, or by the sleep timer or battery | "The radio is switched off." It tries again every 15 s |
| **Restarting** | "The radio is restarting. This page goes on by itself." |
| **Updating** | the steps as in `care.md`, then "The radio is restarting with OX62 1.0.1. This page goes on by itself." |
| **Back with another version** | the page loads itself again, to have the new files. If something typed isn't saved: "OX62 was updated. Save this, then reload the page." with **Reload** |
| **The web page was turned off** | "The web page was turned off. Turn it on at the radio, in Settings under Connect." |
| **The web server alone** started again | as Back. What was sending has ended |
| **One other part stopped** | its tile and its buttons dim, "Not working". A press: "Morse isn't running. It's being started again." or, after it gave up, "Morse keeps stopping. See System, About, Fault reports." |
| **The radio chip is silent** | "The radio chip isn't answering." where the picture was, as on the radio |
| **Starting** | "Starting the radio..." where the picture will be |
| **An old browser** (no WebAssembly) | everything but the Screen tab and the small kind of sound: "This browser is too old for that." |

A button you pressed while the answer was lost isn't pressed again by the page. For something you were saving, the page asks the radio whether it arrived (section 6, "Twice") and says "Saved." or keeps it on the screen with "Not saved yet. Try again."

### With nothing to show

The words of each app's own paper, in the middle of the list, in `text_dim`. A list that hasn't come yet shows "..." after half a second, not before.

## 3. The Radio tab

From the top: the three panels, the spectrum, the scale, the strip of the band, the waterfall, then the rows. This is `web-page.png` and `web-page-phone.png`, with the line of control and the block below the rows added.

```
|  14.050    14.075    14.100    14.125    14.150  |
|  CW     DIG        SSB                           |
|  (waterfall)                                     |
+--------------------------------------------------+
| [ - ] [ Step 1 kHz ] [ + ]  [Band 20m] [Mode USB] [Filter 2.5k]
| You're watching.                   [Take control]
| [ Listen ] ----o------------  [   Hold to talk  ]
| GEN | KEY | MSG | DFN | DFL | Knobs | Playback
| (the rows of the one that's open)
```

### Every way to tune

| How | What it does |
|---|---|
| **Turn the mouse wheel** over the picture | one step for each notch, up is higher |
| **Drag** the picture | the band moves with your finger or mouse; where the red line ends up is the frequency, on a whole step |
| **Press** a spot in the picture | goes there, on a whole step. In CW the signal pressed lands on your tone. On a name (a station, a callsign) it goes to that one's own frequency and mode |
| **Press − or +** | one step. Kept down: again after 400 ms, then 8 a second |
| **Arrow keys** left and right | one step, with Shift ten. Page Up and Page Down: the next band and the one before |
| **Press the frequency,** or type a digit | the box "Go to", filled with nothing. On a phone its number pad comes up |

- **Go to** takes MHz, with `.` or `,`, 11 characters at most. A whole number that's too big for MHz is kHz: 6070 is 6.070 MHz, and the unit beside it changes as you type. **Cancel**, **Go**; Enter is Go, Esc is Cancel. Nowhere the radio can go: "The radio tunes 0.1 to 55 MHz and 87.5 to 137 MHz." With a WR12 ready: "The radio tunes 0.1 MHz to 1 GHz." A transverter's range counts too while it's on. Same rules and tests as `go-to-frequency.md`.
- **While you turn or drag,** the page sends at most 10 a second, always the newest. The new frequency shows faint (`text_dim`) until the radio says it's there. Refused, or nothing heard for 2 s: it goes back to the radio's own.
- The keys work only on the Radio tab and not while a box has the cursor. **Space and Enter never talk.** Enter sends only a line you typed into a box for sending.
- While the radio sends: "Wait until the radio has finished sending."
- **A turn of the wheel with Ctrl,** or two fingers on the picture, is Zoom, ×1 to ×32.

### The rows under the picture

| Control | What a press opens or does | Asks |
|---|---|---|
| **Step 1 kHz** | the list of steps for where you are, from the setting it belongs to (`radio.step_voice_hz` and its sisters). The radio says which with `step_hz` | Settings `set` |
| **Band 20m** | the list of all BAND stops, ham bands first, the one you're on chosen. It goes where you last were on it | Radio `band {name}` |
| **Mode USB** | LSB, USB, LSB-D, USB-D, CW, CW-R, AM, FM, SAM. Between 87.5 and 108 MHz: WFM, AM, FM, SAM | Radio `mode` |
| **Filter 2.5k** | the three presets of this mode with their widths ("Default 2.7k", "DX 2.1k", "Crowded 1.8k"), then two sliders: Filter width, Filter shift. Where it can't be shifted: "The filter has to stay centred on the signal." | Radio `filter` |

A list opens as a small card above its button, on a phone from the bottom. Choosing closes it, Esc or a press beside it too.

### The block with the radio's own buttons

The same rows as behind the radio's buttons, with the same words (`main-screen.md`). On a phone one is open at a time, on a wide window too. Which one, this browser remembers. A switch is a switch, a list a list, a number a slider with its value.

| Tab | Rows |
|---|---|
| **GEN** | AGC (Auto, Slow, Fast, Off), PRE, ATT, Memory (**Save VFO**: "Saved to Memories.") |
| **KEY** | Speed "18 wpm", Tone "600 Hz", **Chat** "Open", Tone volume "30", Break-in "200 ms". Chat opens the Morse app's Chat, and the browser's Back returns here |
| **MSG** | the five messages, below |
| **DFN** | Noise reduction, NR strength, Noise blanker, NB strength, Notch |
| **DFL** | the three presets, Filter width, Filter shift: the same as behind Filter |
| **Knobs** | Radio volume, **Mute**, Squelch (0 is "Off"), RF gain, Zoom, RIT (10 Hz steps, **Zero**), TX power (0.1 W to the limit in Settings, 8 W at most), **A/B**, **A = B**, Split, ATU, **Tune** |
| **Playback** | below |

- **Waterfall 2D and 3D** isn't in GEN here: the page's own is always flat. It's in Settings for the radio's screen.
- **Radio volume** is the radio's own speaker, and says so: "The radio's own speaker". It has nothing to do with Listen. Volume moved while muted ends Mute, as the knob does.
- **RIT** is forgotten when you tune elsewhere, as on the radio. Split follows `transmit.split`, and then the panel shows where it sends in small letters: "TX 14.105.000".
- **Tune** sends, so it follows the rules for sending: "Tuning...", then "Tuned. SWR 1.3", "No match found. Try the other antenna or a new length." or "The tuner didn't start." 30 s at most.
- With an app that has borrowed the radio, a control that isn't yours to turn dims with that app's words: "Scanner has the radio."

### Spectrum and waterfall

| | |
|---|---|
| Where from | the ring `/run/ox62/spectrum`, about 28 lines a second, in dBm, right for PRE, ATT, RF gain and zoom |
| What goes out | every second line, so 14 a second, each brought down to 512 points (the strongest of each group, so that a thin signal doesn't vanish) |
| One line | 528 bytes: `u16` 65535, `u16` number of points, `u32` centre in Hz, `u32` width in Hz, `u32` number of the line, then one `int8` for each point in dBm. Little endian |
| Data | 7.4 kB/s, 27 MB an hour, the same at home and away |
| Slow network | the page says with each beat which line came last. With more than 32 on the way, or 12 for the window in control so that they don't hold up its beat, a line is left out. None is ever kept for later. What the system still has waiting says too little: away it all looks sent as soon as the tunnel has it |
| Not in view | the page says so, and no line is sent until it's back |
| Two or more windows | each has its own place; a slow one holds up nobody |

- **Drawn** with one canvas each. The waterfall moves up by itself and only the new line is drawn. After tuning, older lines move sideways by what you tuned, and what's beyond them stays dark.
- Colours, contrast and level follow the radio's settings in Display, Signals, by the same rule as the radio's own picture. So do the marks: names on the band, birdies, the filter's shade, the red line, "SPL" at the other frequency.
- **The strip:** CW, DIG and SSB in the radio's colours, from Radio's `bands`. Stations' names come from Stations `names` whenever the range changes, at most once a second.
- Text from a station or from the air is always put in as plain text, never as page code.

### Listen

**Listen** starts the receiver's sound in this browser. Pressed again it stops. The slider beside it is this browser's own volume, 0 to 100, and never the radio's. Keys `[` and `]` turn it by 5.

| Sound quality | What goes over | Data | When |
|---|---|---|---|
| **Normal** | the sound as it is: 16 bit, 24 kHz, one channel, 512 samples a message with a `u32` number and a `u32` rate before them | 48 kB/s, 173 MB an hour | at home |
| **Low** | Opus, 24 kHz, one channel, 48 kbit/s, 20 ms a packet, effort 5, "audio". One packet a message, with a `u32` number | 6 kB/s, 22 MB an hour | chosen at home, and always away |

- Low needs no more from the browser than WebAssembly: `opus-decoder` 0.7.12 (68 kB, MIT) turns it back. The number says when one is missing: the decoder is told, and fills the gap.
- Low is meant for ears. A program that reads FT8 from it loses 7 in 100 messages (measured on a computer), so choose Normal to feed another program.
- **It's what the receiver hears** after the filter and before the volume, so muting the radio or turning it down doesn't change it. Beeps and played recordings aren't in it.
- **Played** with ordinary buffers, one put after the other: browsers keep their newer way (`AudioWorklet`) for encrypted pages. Hold to talk may use it.
- **Delay:** the browser starts 150 ms after the first sound. About a third of a second in all at home (a sum, not measured).
- **Slow network:** a gap is silence, not a stop. With more than 500 ms waiting, or after it has fallen behind, it jumps to the newest. The page says four times a second which message came last, and with more than 0.8 s of sound on the way the server leaves some out. Three gaps within 10 s at Normal: "The network is slow. Low needs less." with **Use Low** for this window only.
- **While the radio sends** there is no receiver, so it's quiet, and the slider dims. While you talk, Listen is quiet whatever comes.
- The browser allows sound only after a press, so Listen is never on by itself when a page opens. After a lost connection it goes on by itself.
- It goes on with the page out of view, at home for as long as you like. Away it stops 30 s after: "Listen stopped, as the page was out of view." when you're back.
- The word is "Listen", and "Listening" on `sel_*` while it runs, with the headphones as the icon.

### Playback

The tab **Playback** in the block, the last minute again, in this browser alone. It never touches the radio's speaker, needs no control, and each window has its own place.

| Row | What |
|---|---|
| "Live", or "-12 s", with a line from "-60 s" to "LIVE" to drag along | 0 to 60 s back. The picture follows at once, the sound 150 ms after you stop |
| **Last minute**, Save | Sound `record {last_s: 60}`: "Last minute saved in Logbook." Under 3 s: "Nothing to save yet." |
| **Record**, Off | Sound `record`: from 5 s before the press, whatever you're hearing then. Then "0:42" with a dot in `err`, and a press stops it: "Recording saved in Logbook." |
| **Recordings**, Open | opens Logbook at Recordings |
| **Skip back**, 10 s | 10 s further, to the oldest at most |
| **Back to**, Live | dimmed while live |

- Listen has to be on; going back turns it on. It plays at normal speed, and stays as far back as it was. What falls off the old end moves up with it. While the radio was sending there's a hole, and the line is dim there.
- While you're back, the picture, the meter and the Morse box show that moment. The frequency stays the radio's.
- Tuning, or anyone sending, goes back to Live.
- `ox62-web` keeps the minute itself: 60 s of sound (2.9 MB) and of lines (0.45 MB), from when the first window opens, and lets go of it 60 s after the last one closed. So right after opening there may be less than a minute.
- **Record** is the radio's, one for everybody: it goes on when the page closes, and anyone may stop it. "The card is nearly full, so recording stopped." at 500 MB left.

### Sending: the rules for everything

What the page can send: your voice, messages, Morse, everything in Digital modes and Chat, Antenna check, the ATU's Tune, and a press on the Screen tab that ends in sending.

**Before anything is sent, all of this must be true.** The server looks at the first four, and Radio looks again at control and at Transmit, and at all the rest, so a mistake in one doesn't open the other. Whether you're at home or away only the server knows.

| | If not |
|---|---|
| The page is on the encrypted address, or away | "This needs the encrypted address." |
| The press is fresh and the line quick enough: it carries a number that the server sent less than 0.9 s ago (section 6, "The beat") | "That came too late, so nothing was sent. Press again." |
| This window is in control | "Take control of the radio first." |
| Transmit isn't Off; from away it's Home and away | "Sending from the web page is off. It's in Settings, under Web server." / "Transmit is only on at home." |
| RX only is off | "RX only is on, so nothing can be sent." |
| Not FM radio, airband, or outside 0.1 to 55 MHz | "FM radio and airband are only for listening." / "The radio can only send from 0.1 to 55 MHz." / "The WR12 is only for listening." |
| Inside TX allowed | "This is outside the ham bands. TX allowed is in Settings, under Transmit." |
| Nothing else is sending, tuning or silent | "The radio is already sending." / "Wait for the tuner." / "The radio chip isn't answering." |
| The battery holds | "The battery is empty." |
| Nothing has the radio for listening only | "An app has the radio for listening only." / "The trainer is on, so your key only makes a tone." |

- Radio's own reason is in its `state` (`can_send`), so the button is dimmed with it before you press. With Transmit Off, **Hold to talk isn't there at all** and Listen's slider takes the whole width. The other buttons that send are there, dimmed.
- **What it ends with.** The same for all of it:

| What ends it | Who notices | How soon | On the page |
|---|---|---|---|
| Let go, or Stop | the page | at once; for voice, what's on the way is still played, 0.2 s at most | |
| It's finished (a message, a sweep) | the service | | |
| The page closes, the browser or phone stops, the network goes or gets too slow | the server, by the beat; for voice and Tune Radio too | within 1 s, also between two turns of Call CQ, when nothing is on the air | "The connection dropped, so the radio stopped." when it's back |
| 3 minutes | Radio | 180 s | "3 minutes is the limit. Press again." |
| Any knob, button, key or microphone at the radio | Display and Radio | at once | "Someone is at the radio." |
| Transmit is turned Off | Radio | at once | "Sending from the web page was turned off." |
| RX only is turned on | Radio | at once | "RX only is on, so nothing can be sent." |
| This device is removed, or the web page turned off | the server | at once | the card or the words of section 2 |
| `ox62-web` stops or hangs | Radio: its name leaves the D-Bus, or nobody renews (section 6, "The beat") | within 1 s | as a lost connection |
| The chip stops, or doesn't start | Radio | | "The radio chip stopped sending by itself." / "The radio didn't start sending." / "The radio chip didn't do it. Try again." |
| Bad antenna match | Radio | after 300 ms the power is lowered, it isn't ended | "Bad antenna match, so the power is lower." |

- **On the radio** meanwhile: "Sending from Phone" on `tx_bg`. If it was cut off, afterwards: "Stopped Phone, you have control." or "Phone's connection dropped, so it stopped sending."
- **What was ended stays ended.** A hold or a packet that comes in late gets "That has already ended." and nothing goes out. A new transmission needs a new press.
- **What goes on by itself** (a contact in FT8, Call CQ, Auto, the beacon, a repeated message, Antenna check on Repeat) ends with the page that started it, also while it waits for its turn, and never starts again by itself. The 3 minutes above are for each time on the air. As a whole it has the ends it has at the radio: Call CQ after 6 minutes without an answer, Auto after 30 minutes in which you pressed nothing. A repeated message from the page ends after 3 minutes.

### Hold to talk

Red frame, a microphone, "Hold to talk". Held: `tx_bg`, "Talking" with the seconds.

1. **The first press asks for the microphone.** The browser shows its own question. Nothing is sent by this press, whatever you answer: "The microphone is ready. Hold to talk." Refused: "The browser doesn't let this page use the microphone. Allow it in the browser's settings for this page." No microphone: "This device has no microphone."
2. **Down:** the page gives this press the next number and asks. It turns red only when the radio says it's on the air. That takes about 0.3 s (a guess: Radio also changes over). **A short buzz** on phones that can.
3. **While held:** sound goes over, 16 bit, 24 kHz, one channel, in packets of 20 ms, each with the number of the press and its own. 48.4 kB/s.
4. **Let go:** it ends.

**It ends, and that press is over for good, when:**

| | |
|---|---|
| you let go, anywhere on the screen, or a second finger comes down on the button | |
| the finger or mouse is taken away by the system: a call, a menu, a notice you pulled down | |
| the page goes out of view, another tab of the browser comes to the front, the window loses the focus, the screen locks | |
| the microphone goes away, is muted by the system or changes to another | "The microphone stopped." |
| no packet has reached the radio for 0.9 s, or the beat is older than that | "The connection dropped, so the radio stopped." |
| any row of the table above | its words |

- **A press that has ended can't be brought back.** Packets with an older number are thrown away. You have to let go and press again.
- **Holding only.** There's no press-once-to-talk, no space bar, no headset button and no voice control.
- **A packet renews Radio's hold, never a timer:** `ox62-web` calls `hold` when a packet of this press comes in and the last call is 200 ms old. So a page that hangs with the button down goes quiet within a second.
- **Let go before the radio has answered:** `ox62-web` stops that transmission the moment it learns its number, and none of its sound goes out. The store is emptied at each end, so nothing old goes out with the next press.
- The page itself leaves a packet out while 200 ms of them (9.7 kB) still wait in the browser (`bufferedAmount`). Otherwise a slow line would carry old voice.
- Three packets are gathered before the first goes on the air (60 ms), and at most 200 ms waits. More is thrown away, the oldest first, so the delay doesn't grow.
- The browser's own noise suppression and level control are on, its echo cancelling off. The level in the panel is the power, as at the radio.
- In CW and CW-R it's dimmed: "The radio is in Morse, which has no sound to send." On other refusals of the sound: "The speaker was still busy, so nothing was sent. Try again."

### MSG: the five messages

Five buttons as on the radio, with the name and the second line ("8 s", "CQ CQ DE..."). An empty one says "Record at the radio", or "Add a text" in Morse, and a press on it only opens its form. In a digital mode the five are dimmed: "Messages work in voice modes and Morse." A press sends, a second press stops: "Stop 5 s", "Again 8 s". Rules and words are in `messages.md`, the callsign's rule included. "DL0CALL?" opens a box "Callsign" with it filled in, "Read only once, so check it" and **Send**. With nobody known the box is empty. "The callsign has just changed. Press again."

Behind each, a small pen: **Name** (1 to 12), **Text** for Morse (1 to 64) with "Goes out as:" under it and **Usual text** beside it, **Repeat**, **Wait between** (3 to 300 s), **Play** (in this browser) and **Download** for a voice, **Delete** for a voice: "Delete this recording? You'll have to say it again." Cancel, Save. A new voice is recorded at the radio: "Record it at the radio: hold the button." Nothing of this sends.

### Morse that's being read

As on the radio (`morse.md`), by itself, in CW and CW-R, while Morse text is on in Settings, Display:

- **The box with three lines** comes over the lower part of the waterfall while somebody sends, and goes with them. It's as wide as the picture, 49 letters a line at most, and words aren't broken. Pressed, it opens Chat, where all of it can be read and copied.
- **The speed** ("18 wpm") **and the 15 tuning bars** stand in panel 1 behind the band. Lit at the left: tune down. Lit at the right: tune up.
- While a window has the Radio tab open in CW, `ox62-web` asks Morse for it (`read {on: true}`), as Display does for the radio's own screen.

## 4. The Apps tab

The same tiles as on the radio, in the same order, with the same icons, names and second lines (`apps-menu.md`), as one long list without pages: Digital modes, Morse, Scanner, Antenna check, Bands, Activity, Broadcasts, Flights, Weather, Memories, Logbook, Settings, Field guide, Explore, CB channels, Watch, Noise finder, Birdies. **Terminal isn't there**: over a network it would be a way into the radio.

- Tiles are at least 160 wide and as many across as fit: two on a phone, four to six on a wide window.
- The four switches Wi-Fi, Bluetooth, MCP and RX only aren't under the tiles but at the top of Settings.
- A dot in `info` on Settings while an update is ready.
- A part that isn't running has its tile dimmed, "Not working".

### What holds for every app

- **Same words, same columns, same colours, same order of buttons** as in the app's own paper. A wide window shows more columns, never other ones. The five buttons stand in a row under the list; on a phone they stay at the bottom, and those that would be empty aren't drawn.
- **A click chooses a row and opens it,** as the middle button does. Up and Down move the choice, Enter opens. What sends asks first (below).
- **A list to choose from** opens where the radio steps through values: View, Area, Kind, Stop level. The value stays on the button's second line.
- **Whatever is typed** has an ordinary box, never the radio's keys. The limits are the same.
- **Copy** has to work on plain http too, where browsers have no `navigator.clipboard`: the page chooses the text and calls `execCommand('copy')`. Then the button says "Copied" for 2 s.
- **An app that takes the receiver** opens only for whoever is in control. To the others it shows its lists, dimmed, with "Take control to use this."
- **Leaving closes it.** When you go back to the tiles or to another tab, close the window, lose the connection or lose control, the server closes what this window has opened, within a second, and the radio is back as it was. Two exceptions, as on the radio: a watch goes on, and after Listen to you stay where you are.
- If the app is open at the radio already, the page shows it as it is, and leaving doesn't close it.
- One app has the receiver at a time. Opening a second closes the first, if this window opened it. Otherwise: "Scanner has the radio."
- The page doesn't open the app on the radio's screen, and doesn't wake it.

### App by app

What isn't in the table is as in the app's own paper.

| App, paper | On a wide window | On a phone | Different from the radio |
|---|---|---|---|
| **Digital modes** `digital-modes.md` | the list with the map beside it, night on it too; choosing in one chooses in the other | the map is under View; country, time and tag on a second line | A press on a row chooses and answers, so it asks first: "Answer DL1ABC?" Cancel, Answer. The strip is pressed to move the mark. Text has **Copy**. SSTV has **Add picture** (JPEG or PNG, 10 MB, cut to fit) and **Download**. The header says "Sending from Phone" |
| **Morse** `morse.md` | Practice, with its scores beside it | one below the other | Copying: press Listen and type. Sending practice shows, with the key at the radio. **Chat** has a box, "Your message", 64 characters at most, always there under the three rows. **Send** or Enter sends it; one more may wait its turn; **Stop** or Esc ends both. Send takes no press in the first second. All that was read is there to scroll, 16,000 characters, with **Copy**. No key on the page: the delay would spoil the timing |
| **Scanner** `scanner.md` | all columns | Time and Times under the name | The level is a list |
| **Antenna check** `antenna-check.md` | the graph as wide as the window | the graph on top, results below | Pressed anywhere, the graph shows that spot's values. **Start** sends. **Stop** works for everyone, in control or not, because stopping sends nothing |
| **Bands** `bands.md` | list and map side by side | View steps between them, one column | Check bands works, in control |
| **Activity** `activity.md` | note, reference and country in every row | two lines: callsign, frequency, mode, age; then country and place | **Log** opens Logbook's form here. Each window has its own filters |
| **Broadcasts** `broadcasts.md` | country, language and hours in every row | frequency under the name | **Search** is a box above, over all six lists at once |
| **Flights** `flights.md` | the plot as large as fits, the list beside it | the list under the plot, without type and speed | You choose by pressing in the plot |
| **Weather** `weather.md` | nine tiles and six days at once | one below the other | Charts open at full size, with **Download**. Ship warnings show their whole text. Receive needs control |
| **Memories** `memories.md` | the list | the same | Moved by dragging, or with the arrows on each row. New has boxes for frequency, mode and name |
| **Logbook** `logbook.md` | below | below | below |
| **Settings** `settings.md` | below | below | below |
| **Field guide** `field-guide.md` | contents at the left, the page at the right | contents, then the page | Links are links. A box searches all of it. **Example** plays in this browser (a FLAC file), not at the radio. The pages come from `/usr/share/ox62/guide`, without asking another service |
| **Explore** `explore.md` | the same | the same | Nothing |
| **CB channels** `cb-channels.md` | the strip, the list | the same | A press on a bar in the strip goes to that channel |
| **Watch** `watch.md` | the list, the chosen one beside it | one, then the other | What it caught can be played and downloaded |
| **Noise finder** `noise-finder.md` | bars across the window | the same | The use here: hold the phone and switch things off in another room, watching the bars |
| **Birdies** `birdies.md` | the same | the same | Nothing |

On the page **WR12** shows, tunes and listens like any other place, but turning its unlock on or off, and its questions, are for the radio only: "Answer this at the radio." The first switch-on (`first-switch-on.md`) isn't shown; a browser that connects before it's done sees the ordinary page.

### Logbook

As in `logbook.md`, "The web page". `logbook-web.png` is the picture. Nothing in it needs control but Listen to.

- **Above every list:** Contacts, Heard, Recordings, Pictures, with "248 contacts, 00:14 UTC" at the right. Below, the buttons that add, then Find with bands and dates, List or Map.
- **The columns:** Contacts: UTC, Callsign, Name, Band, Mode, Reports, Country, Note, Online. Heard: UTC, Station (yours with the tag "you"), Band, Mode, Signal, Country, Distance, Note. 100 rows at a time, more as you scroll.
- **A form** has the radio's rows in the radio's order on one page. At the bottom Cancel and Save QSO (Back once something was opened to read), then Listen to and Delete. Typed and left: "Save the contact with DL0CALL?" with Keep editing, Don't save, Save QSO. On a phone these buttons stay at the bottom, and what else the page can do is behind the button with three dots.

| In and out | Where | What |
|---|---|---|
| **Type in a paper log** | Contacts, Heard; only where the table fits (900 wide) | a table, 500 lines at most, kept in this browser until **Save 34 contacts** |
| **Bring in a file** | Contacts | an ADIF file, 4 MB at most. First it counts: "248 new contacts, 12 only heard, 3 already there. Keep the file." Cancel, Bring in |
| **Export** | Contacts | what's in the list now, as `ox62-2026-12-31.adi`, "248 contacts". Every field, also those another program put in |
| **Add a recording** | Recordings | any sound file the browser can play, 10 minutes at most. The browser makes it one channel, 24 kHz, 16 bit (29 MB at most) |
| **Add a picture** | Pictures | any picture the browser can show. The browser makes it a JPEG of 2,000 dots at most along the longer side |
| **Download** | Recordings, Pictures, on each row | the WAV, the JPEG or PNG, under the radio's own file name |
| **Clear** | Heard | "Delete the 1,192 stations the radio read by itself?" "The 12 you added or wrote in stay." Cancel, Delete |
| **Sites** | Contacts | LoTW, QRZ, eQSL, Club Log, each with its rows as on the radio. LoTW's certificate is added here: **Add certificate**, a `.p12` file of 64 KB at most and its password. Encrypted address only |

- **Playing** a recording is in the browser, with its own bar to go back and forward. The radio stays quiet, and Listen pauses meanwhile.
- A file that isn't what it should be: "This isn't an ADIF file." / "The browser can't play this file." / "The browser can't show this picture." / "This is longer than 10 minutes." / "This file is too big."
- Under 500 MB free on the card: "The card is nearly full. Delete some recordings first."
- While a file goes over, a bar with percent and **Stop**.

### Settings

The same five pages from the same file (`data/settings.json`), Radio, Transmit, Display, Connect, System, with the groups, order and words of `settings.md`. Beside each other at the top on a wide window, a list on a phone. **At the very top the four switches** Wi-Fi, Bluetooth, MCP, RX only, as under the radio's apps, all four looking alike.

- Every line shows its help. A slider is a slider, a list a drop-down, a text a box, a switch a switch. It changes as you let go or leave the box, and what the radio refuses jumps back with the reason.
- What's inside a line opens below it. **Default** where the radio has it.
- **A password or key** shows "Set" or "Not set", never itself, with an empty box to put in a new one and **Take away**. **Show** shows what you're typing, nothing older.

**What's changed only at the radio.** It's shown with its value and "Change this at the radio." The Settings and System services refuse it from the web server's user, so it doesn't hang on the page. A press on the Screen tab gets the same answer.

| Only at the radio | Why |
|---|---|
| Web server, Transmit | whoever stands at the radio decides whether others may send with it |
| RX only, to off | the same. Turning it **on** works from the page |
| TX allowed, both Power limits, VOX with its rows, everything under Transverter | it would send more, or elsewhere, or by itself |
| SSH; seeing the hotspot's password and square code; pairing a keyboard; Passwords in Backup | a way into the radio, or passwords in the open |
| Radio firmware | the radio must be at hand if it goes wrong |
| Factory reset, both | nobody could get back in |
| First set-up again | it's a set of screens on the radio, and the page has the same things in Settings |
| Switching off | you couldn't switch it on again. **Restart** works |

**What's changed only at home** ("Change this at home."): Networks and the Wi-Fi switch, Hotspot, Network, Away from home, the Devices' Remove all, and bringing back a backup, which changes all of these. A slip would lock you out.

**Turning Wi-Fi off** asks here: "Turn Wi-Fi off?" "You'll lose this page." Cancel, Turn off. With the cable in it doesn't ask. The same for joining another network: "Join Garden?" "This page moves there with the radio: open it again on that network." Cancel, Join. Turning the web server off: "Turn the web page off?" "You can turn it on again at the radio only." Cancel, Turn off.

**System, on the page**

| | |
|---|---|
| **OX62** | check, install, go back a version, with the radio's cards as steps on the page. It goes on by itself after the restart |
| **Backup, Save now** | "Saved on the card. Download it from the web page too." |
| **Backup, the list** | each with **Download** (`ox62-2026-12-31-0014.backup`), **Bring back**, **Delete**. None: "No backups here yet." |
| **Bring back** | "Bring back 31 December?" "Your settings and Memories change to the ones in the file. Contacts are added, and none are removed." Cancel, Bring back. What's changed only at the radio stays as it is |
| **Bring back from a file** | a file of 64 MB at most goes to the radio, is looked at there, and stands in the list. Then the same question. "This backup is from a newer OX62. Update first." / "This file is damaged." |
| **About, Fault reports** | the list, newest first, at most 10. A press shows the text, with **Copy** and **Download**. **Save a report** makes one now |
| **About, Licences** | the list and the texts |
| **Restart** | "Restart the radio?" "It takes about half a minute." Cancel, Restart |

Backups may hold passwords, so making and downloading them works on the encrypted address and from away only, and bringing them back on the encrypted address only. A backup never holds the devices or MCP's keys.

### New connection for MCP

Settings, Connect, MCP server. The switch, **Connections** (name, "Connected" or last used, **Remove**: `Remove "Laptop"?` "Its key stops working at once." Cancel, Remove), **What it did** (time, connection, what, result; the last 200), **Remove all** ("Remove every connection? Their keys stop working."), and only here, not on the radio:

**New connection**, at home on the encrypted address, in control. From away it's dimmed: "Do this at home, next to the radio." The web server makes and shows this code too, because Mcp may change nothing on the radio, not even its screen.

1. **Its name:** 1 to 32 plain characters. **What is it?**
   - "A program on a computer at home"
   - "An app or website on the internet". Needs Away from home with its MCP server switch on: "Set up Away from home first."
2. **Show the code.** The radio shows "Let MCP in", `Type this on the web page to add "Laptop".`, "It can listen and tune. It can never transmit.", six digits and the bar. The rules are those of section 1, with a code, tries and waits of its own.
3. Type it, **Add**. "Laptop is added. MCP is on."
4. **The page shows once,** each with **Copy**:

| | A program at home | From the internet |
|---|---|---|
| Address | `http://x6200.local:8000/mcp`, and with the number address | `https://your.address/mcp` |
| Key | 43 letters and figures | the same |
| How to give it | a header `Authorization` with `Bearer`, a space and the key | sign-in "API key", sent as "Authorization: Bearer". If there's no such choice: no sign-in, and that header |
| Mind | the key goes over your own network in the open | "Bot Fight Mode" at Cloudflare can stop it: turn it off for this address |

   "The key is shown only now. Lost it? Remove this one and add a new one." **Done**.

At most 8: "Remove a connection first." A connection adds nothing to who may use the page, and a device let into the page can't use MCP. **Neither the page nor MCP can turn MCP into something that sends**: MCP's user has no right to it anywhere.

## 5. The Screen tab

What the radio's screen shows, live, with the six buttons of its front. **Only at home**, on both addresses. Away there's no such tab, and the server has no door for it there.

```
+--------------------------------------------------+
| ● LIVE                              [Full screen]|
| +----------------------------------------------+ |
| |                                              | |
| |            the radio's screen, 800 x 480     | |
| |                                              | |
| +----------------------------------------------+ |
|  [ GEN ]  [ APP ]  [ KEY ]                       |
|  [ MSG ]  [ DFN ]  [ DFL ]                       |
|  Turn your phone sideways to fill the screen.    |
+--------------------------------------------------+
```

| Control | What it does |
|---|---|
| **GEN, APP, KEY, MSG, DFN, DFL** | a press of that button. Kept down for a second it's a hold, as at the radio, and answers at that moment |
| **A press on one of the five buttons in the picture** | that button below the screen (`f1` to `f5`). Kept down: its hold |
| **The wheel** over the picture | the double knob's outer ring; with Shift its inner ring. A click for each notch |
| **A press elsewhere in the picture** | nothing. The radio has no touch screen |
| **Full screen** | fills the screen; Esc or a swipe ends it. Where the browser can't (iPhone), turning the phone does the same |
| **When the radio asks for text** | a box opens on the page with the same title, limit and last button. **Send it** puts it there as if typed. For a password: encrypted address only, and what you type is dots |

- Pressing needs control; looking doesn't. A press wakes the radio's screen, as a press at the radio would. Looking doesn't: while the radio's screen is dark the picture is drawn all the same.
- **A press that ends in sending** (MSG, then CQ) goes through the door for sending, and only if all of "Before anything is sent" holds. Otherwise through the ordinary one, which can't lead to sending whatever menu it's in, and answers with the reason.
- **What only the radio may change** can't be reached by pressing here either: "Change this at the radio."

**The video**

| | |
|---|---|
| What | H.264, made by Display with x264: `ultrafast`, `zerolatency`, `baseline`, one thread, CRF, `b_repeat_headers`, `b_annexb`. One maker for everybody who looks, and for MCP's recording of the screen. A new window gets a whole picture first (IDR) |
| How often | up to 10 a second, and only when something changed |
| **Sharp** | full size, crf 26: 15 to 30 kB a picture, the first 73 to 95 (measured on pictures of ours) |
| **Normal** | full size, crf 32: 8 to 16 kB, the first 45 to 61 (measured) |
| **Fast** | half size |
| Quality | the setting Video quality, one for all windows |
| Slow network | one picture on the way at a time for each window. Nothing in between is lost, because each builds on the last: Display makes the next only once everybody has the one before, or has been behind for 1 s. Whoever is further behind starts again with a whole picture |
| Shown with | `@yume-chan/h264bsd` 1.1.1 (WebAssembly, 58 kB, Apache 2.0, its NOTICE beside it) on a canvas with WebGL. Works on plain http too |
| When | only while the Screen tab is open and in view. With nobody looking Display makes none |

**What isn't shown**

| On the radio's screen | In the picture |
|---|---|
| a six-digit code, SSH's or the hotspot's password, the square code | all blank from before it appears until 2 s after it's gone: "Look at the radio itself." Presses do nothing meanwhile |
| a password being typed | the box is empty, the rest shows. While MCP records the screen it's all blank, for everybody, as there is one maker of the picture |
| Terminal | "The terminal is only on the radio itself." and no press gets through |

Without it somebody in the next room could read a code and let themselves in. It's Display that leaves these out, before the picture is made, so nothing in the web server can bring them back.

Starting: "Waiting for the picture..." After 3 s without one, while the beat goes on: "Display isn't running. It's being started again."

## 6. The doors

### How ox62-web is made

One program, user `ox62-web`, on cpp-httplib 0.73.0 with nlohmann json. **It has no network of its own.** systemd opens the ports and hands them over, and says who may come in:

| Socket | Handed over as | Who may come in |
|---|---|---|
| ports 80 and 443 | `home` | this radio, the local network and the cable: 10/8, 172.16/12, 192.168/16, fc00::/7, link-local. Nobody from the internet, even if a router lets them through |
| `/run/ox62/web-away` | `away` | only the tunnel's helper (group `ox62-away`), 24 connections at most |

- They're told apart by name (`LISTEN_FDNAMES`), never by their order, which changes. Port 80 from 443 by asking the socket for its port.
- Three server objects: **plain** (80), **encrypted** (443, TLS 1.2 and 1.3) and **away**. Each knows its way, so no request can claim another one. `/screen` and `/api/code/show` are put in only at the first two, `/talk` only at the last two.
- httplib opens its own ports, and has no call for taking one over. A small class of ours on top of `httplib::Server` puts the number of the handed-over socket where the library keeps it (`svr_sock_`, protected) and calls `listen_after_bind()`. (Read in the source of 0.73.0, not tried.)
- **One loop** for D-Bus and everything it knows; the servers' threads only pass things to it and wait 3 s at most: "That part isn't answering. Try again."
- **Each WebSocket has one thread that reads and one that writes.** httplib's own ping is off (`set_websocket_ping_interval(0)`): it would take a third thread for each, and the beat does its work. What the loop has for it goes into a queue for words, and one place each for the newest line of the spectrum. So a slow phone never holds up the loop.

| Limit | |
|---|---|
| Windows (`/live`) | 4, 2 of them from away |
| Other sockets of a window | one each of `/sound`, `/screen`, `/talk` |
| Threads for requests | plain 4 to 24, encrypted 4 to 24, away 4 to 16. 32 requests wait at most, then 503. With 16 writers, three that accept, the loop, PipeWire's and Opus's 88 at the very most, and `TasksMax` is 100. 256 KB of stack each |
| A connection with nothing to do | closed after 5 s |
| Reading or writing stands still | closed after 10 s |
| Address line and headers | 8 KB each, and all of them within 10 s (httplib counts that as a whole) |
| A body | 1 KB for the two requests about codes; else 64 KB, but: a paper log's lines 256 KB; ADIF 4 MB; uploads below |
| How long a body may take | 30 s in all, ADIF 5 minutes, uploads 30 minutes. httplib limits only each wait, so one byte every 9 s would go on for days: bodies are read piece by piece (`HandlerWithContentReader`), with a look at the clock at each |
| The log | one line a minute at most for what the gate refused, with how often. Never a code, a key, a cookie or what was in a body |
| A WebSocket message to the radio | 8 KB |
| Asks from one window | 40 a second, then it's closed. The page itself stays under 20 |
| Memory | `MemoryMax` 200 MB. A sum of the parts gives 30 to 60 MB; not measured |
| Hangs | systemd starts it again after 30 s without a sign (`WatchdogSec`) |

**What gives way first,** for one window: lines of the spectrum, then pictures, then sound. Never the state, the beat or an answer: a window where those have waited 10 s is closed. In the whole system, when memory or the processor runs short: the tunnel, MCP, the web page, the decoders, in that order; the radio, its sound, the settings and the screen stay longest.

### One gate for everything

`set_pre_routing_handler`, before any route and before a WebSocket is accepted. The first line that isn't right answers, before the body is read:

| # | Looks at | Not right |
|---|---|---|
| 1 | **Host**. At home: a number address, `localhost`, `x6200.local`, the radio's name with or without `.local`; port as it came in. Away: exactly the Web address in Settings | 403 "This isn't the radio's address." This stops other sites that point their own name at the radio (DNS rebinding) |
| 2 | **Origin**, for every POST and every WebSocket: must be there and be the very address of the door it came in by: `http://` at plain, `https://` at encrypted and away, with the Host and port of row 1. `null` is not. So a page from the plain address, which somebody could have changed on its way, can't ask anything of the encrypted one. `Sec-Fetch-Site`, where the browser sends it, must be `same-origin`; for a GET under `/api` also `none`, an address typed by hand | 403 "This came from another site." |
| 3 | **Method and size**: GET or POST. `Content-Length` must be there for a POST | 405, 411, 413 "This is too big." |
| 4 | **Content-Type**: `application/json` for a POST, `application/octet-stream` for an upload. A form on another site can't send either. No packed bodies | 415 |
| 5 | **The device's key**, in the cookie of this way. Not for: the page's own files, `/api/hello`, `/api/code/show`, `/api/code` | 401 "Let this device in first." |
| 6 | **The way**, for what needs the encrypted address or home | 403 with its sentence |

No CORS headers are ever given, and OPTIONS answers 405.

**Headers on every answer**

| Header | Value |
|---|---|
| `Content-Security-Policy` | `default-src 'none'; script-src 'self' 'wasm-unsafe-eval'; style-src 'self'; img-src 'self' blob:; media-src 'self' blob:; connect-src 'self'; font-src 'self'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'` |
| `X-Content-Type-Options` | `nosniff` |
| `Referrer-Policy` | `no-referrer` |
| `Permissions-Policy` | `microphone=(self), camera=(), geolocation=()` |
| `Cross-Origin-Resource-Policy` | `same-origin` |
| `Cache-Control` | `no-cache` with an `ETag` for the page's files, so that after an update nobody has the old page. `no-store` for all of `/api` |
| `Content-Disposition` | `attachment` with the file's name, for every download |

No `Server`, no `Strict-Transport-Security`. `'wasm-unsafe-eval'` is only for the two decoders; the page has no script or style inside its HTML.

### Requests

"Device" means let in. Answers are JSON: `{"ok": …}` or `{"no": "a sentence"}`, which the page shows as it is.

| Request | Who | Body, answer |
|---|---|---|
| `GET /`, `/app/…`, `/fonts/…`, `/guide/…`, `/data/…`, `/licences/…` | everybody | the page's files, the field guide, the licences, and what every OX62 has the same: `settings.json`, the coasts, the flags. Nothing about this radio or its owner is in them |
| `GET /api/hello` | everybody | `{let_in, name, way: "home"/"encrypted"/"away", encrypted: true, or the sentence why not, code: null or {left_s} or {wait_s}}`. `code` at home only. For a device let in it also makes the cookie good for 400 days again |
| `POST /api/code/show` | everybody, home only | `{name}` → `{ask, left_s: 120}`, `ask` 32 random hex digits that the page keeps in memory. 409 while another is on the screen, the radio sends or 16 are in; 429 with `wait_s` |
| `POST /api/code` | everybody | `{name, code, ask}` → `{name}` and the cookie. Without `ask` only a code shown at the radio fits. 403 with `left`, 410 when it ran out, is gone, or was asked for by another browser or at another address: "Ask for a new code." That isn't a try. Away always 403 with the sentence of section 1, without `left` |
| `GET /api/look/SERVICE/WHAT?with=JSON` | device | Look on that service, `with` 2 KB at most → `{ok: value}` |
| `POST /api/do/SERVICE/ACTION` | device | `{once, with: {…}}` → `{ok}`. Only what needs no control, below |
| `GET /api/file/KIND/NAME` | device | a file, with `Range` for playing |
| `POST /api/upload/KIND/NAME` | device | the bare file → `{file}`, the name to hand on |
| `GET /live`, `/sound`, `/screen`, `/talk` | device, as WebSocket | below |
| `/mcp` and below, away | everybody | 404 "MCP's row must be above this one." |
| anything else | | 404 "There's no such page." |

| Answer | Means |
|---|---|
| 200 | `ok` |
| 400 | not JSON, or the wrong fields: a mistake in the page |
| 401 | not let in, or removed. The page goes to the card of the first visit |
| 403, 405, 411, 413, 415 | the gate |
| 404 | no such thing, or not in the lists below |
| 409 | the service said no: its own sentence |
| 429 | wait, `wait_s` |
| 503 | the service isn't running, or too many at once |
| 507 | the card is nearly full |

**Twice.** Each `do` and upload has `once`, 16 random hex digits made by the page at the press (for an upload in the header `X-Once`). The server keeps the last 64 answers of each device for 10 minutes, each 1 KB at most: that something was saved, and where. `export_adif` saves nothing, so its answer isn't kept. The same `once` again gets the same answer, and nothing is done a second time. One that's still being done: the second waits for the same answer. So after a lost connection the page asks again with the same number and learns whether it was saved.

**What `do` may ask,** on D-Bus with the same name. Anything else is 404:

| Service, door | Actions |
|---|---|
| Logbook Change | `contact_add contact_change contact_delete contacts_add heard_write heard_change heard_delete heard_clear export_adif import_adif`, and the ones for Sites, those with a password on the encrypted address only |
| Settings Listen, Change | `memory_add`; `memory_change memory_delete memory_move` |
| Sound Listen, Change | `record` (with nothing or `last_s`), `record_stop`; `recording_change recording_delete recording_add` |
| Digital Change | `picture_change picture_delete picture_add` |
| Weather, Display Change | `chart_delete picture_change`; `picture_change picture_delete` |
| Scanner Listen, Change | `watch_save`; `watch_delete` |
| System Change | `save_report {note}` for "Save a report" |

**What `look` may ask,** and `follow` on `/live`: every What on Look in `docs/services.md` and the apps' papers but Settings `kept` and `place`, and Radio `mic_key`. They stand in the program one by one, so what a service gets later isn't on the page until somebody puts it there. No password is on Look.

**Files**

| KIND | From | Up or down |
|---|---|---|
| `recording` | `/data/ox62/recordings` | down. Up: WAV, one channel, 24 kHz, 16 bit, 30 MB, then Sound `recording_add` |
| `picture` | Digital's pictures | down. Up: JPEG or PNG, 10 MB, then Digital `picture_add` |
| `message` | Sound's five messages | down |
| `screenshot`, `chart`, `watch`, `fault` | Display, Weather, Scanner, System | down |
| `backup` | `/data/ox62/backups` | down: encrypted or away. Up: encrypted, 64 MB, then System `backup_add` |
| `certificate` | | up only: 64 KB, encrypted or away, then to the Logbook with its password. Deleted as soon as it's taken |

- **A name is looked up in that service's list,** never put together into a path. Not in the list: 404.
- An upload is written to `/data/ox62/from-web` as it arrives, never into memory, under a name of the server's own. That folder is for this alone, and Sound, Digital and Settings may read it. `/data/ox62/web`, with the devices' keys and the certificate, stays closed to them. One upload at a time for each device, two in all. Broken off, refused, or not taken within 10 minutes: deleted; and all of them at a start. A backup goes to `/run/ox62/web` instead, where System looks for it, and that is memory: refused if less than 128 MB is free there.
- Under 500 MB free on the card: 507, for `import_adif` and `contacts_add` too.
- What it is is looked at by its first bytes, not by its name, and again by the service that takes it.

### /live

One for each window: the state, the spectrum, and everything that needs control. All words are JSON text; the only binary messages are lines of the spectrum.

**The radio says**

| Message | When |
|---|---|
| `{hello: {version, boot, window, pass, way, name}, state: {…}}` | first. `boot` is a random number for each start of the radio; `window` and `pass` (32 random hex digits) open this window's other sockets |
| `{what: "Radio.state", value: {…}}` | when it changes, looked at every 50 ms, only the fields that changed. The same for whatever the page follows |
| `{what: "Radio.meter", …}` | 10 a second |
| `{control: {who: "nobody"/"radio"/"window"/"you", name, sending, for_s}}` | when it changes |
| `{beat: 412}` | every 250 ms to the window in control, every second to the others |
| `{n: 17, ok: …}` or `{n: 17, no: "…"}` | the answer to ask 17 |
| `{ended: {id, why}}` | something this window sent has ended before its time |
| `{tell: {text, kind, stays}}` | a short message |
| `{bye: "off"/"restart"/"update"/"web_off"/"removed"/"full"/"full_away"/"too_fast"}` | then it closes |
| binary | a line of the spectrum |

**The page says**

| Message | |
|---|---|
| `{beat: 412, line: 90312}` | at once, for each beat it gets, with the number of the newest line of the spectrum |
| `{follow: ["Digital.rows", …]}` | what it wants to hear of besides Radio's `state`, `power`, `atu`, `morse`, `stopped`; the whole list each time, 40 at most |
| `{seen: false}` | the page is out of view: no lines |
| `{n: 17, ask: "Radio.tune", with: {hz: 14100000}, beat: 412}` | an ask. `beat`, the newest number the page has, only for what sends |

**What `ask` may be.** One table in the program, and these are its columns. What isn't in it can't be asked:

- **c** needs control. **e** the encrypted address or away. **h** home only. **s** sends: all of "Before anything is sent". **a** always, for anyone let in.

| Ask | |
|---|---|
| `control.take`, `control.give` | a. Radio Listen `take_control {name, hold_ms: 3000}`, or with an empty name |
| `clock` `{unix_ms, round_trip_ms}` | a. System Change `clock_set` |
| `System.stay_on` | a |
| Radio Listen: `tune nudge step rit mute mode band vfo filter` | c |
| Radio Send: `tune_atu` | c e s |
| Settings Change: `set` | c, and h for Wi-Fi, Hotspot, Network and Away from home |
| Settings Change: `set_secret` | c e, and h for the same |
| Sound Change `message_change message_clear` | c |
| Sound Send `message_send` | c e s |
| Digital Listen: `open close band tune mark clear_spot next_signal squelch ground_station start_now`; Change: `wording talk_to contact contact_save` | c |
| Digital Send: `answer call_cq auto heartbeat say message beacon picture watts` | c e s; `auto` to off is a |
| Morse Listen: `chat_open chat_close`; Change: `practice_open practice_close lesson start stop again level at_a_time wpm your_key type rub_out done text_clear scores_clear talk_to contact contact_save` | c |
| Morse Send: `say message` | c e s |
| Antenna Change: `show width repeat compare keep` | c |
| Antenna Send: `start` | c e s |
| **Stopping:** Radio `stop` (only what this window's voice or Tune began), Sound `message_stop`, Digital `stop`, Morse `send_stop`, Antenna `stop` | a, also on plain http |
| Scanner Listen: `open close list start stop carry_on skip listen_to ignore stop_level wait noise_measure noise_keep noise_stop hunt hunt_mark hunt_clear watch_start watch_stop`; Change: `birdie_search` | c |
| Stations Change: `update_lists add_birdies remove_birdie clear_birdies` | c |
| Weather Listen: `open close update receive area frequency channel straighten opened` | a, but `receive`, `frequency` and `channel` c |
| Flights Listen `open close range`; Activity Listen `open close`; Explore Listen `explored` | a |
| Bands Listen: `open close band follow`; `check listen` | a; the last two c |
| Display Change: `turn` | c h |
| Display Change: `type` | c h, for a password also e |
| Display Change: `press`; Send: `press` | c h. It goes to Send only if everything for **s** is true, otherwise to Change |
| System Listen `wifi_scan`; Change: `wifi_join wifi_button wifi_stop wifi_forget hotspot` | c h, and e for `wifi_join` |
| System Change: `bluetooth_find bluetooth_stop bluetooth_pair bluetooth_connect bluetooth_remove clock_set clock_from_radio update_check update_install update_stop update_go_back restart` | c. The keyboard is refused by System |
| System Change: `backup_save` | c e |
| System Change: `backup_delete` | c |
| System Change: `backup_restore backup_add` | c e h |
| Web's own: `code device_remove devices_clear` | c, the last one h |
| Web's own: `mcp_code {name}`, `mcp_add {code, from: "home"/"internet"}` → {`address`, `key`} | c e h. The first makes a code by the rules of section 1 and shows it with Display `code {kind: "mcp"}`. With the right one the server asks Mcp Change `connection_add {name, from}`, sets `mcp.on` in Settings and has Display say "Laptop is added. MCP is on." The key goes to this window once and is kept nowhere |
| Mcp Change: `connection_remove connections_clear` | c |

- **Every ask on Send carries `user: "ox62-web"` and `name`,** the device's name, put in by the server, never taken from the page. With them Radio holds it to the web page's rules.
- **What a window opened, the server closes** when the window goes: it remembers that for each window.
- Radio knows whoever is in control by name only, and two windows may have the same name. So the server itself keeps to the window, and goes through "Losing control" below before anybody else gets it.
- An ask is answered in the order it came. One that has waited more than 3 s for its service gets "That part isn't answering. Try again." **If it was one that sends, the window loses control as well,** or the service could still do it later: "That part isn't answering, so nothing was sent. Take control and try again."

### The beat

It's what makes "within a second" true for everything, not only for the voice.

1. The server sends a number, every 250 ms to the window in control and every second to the others. The page sends it straight back, from the message itself and not from a timer, because browsers slow timers down in tabs you don't see.
2. **What counts is when the newest number that came back was sent,** not when it came back. On a slow line answers go on arriving for seconds after the page is gone. The server looks every 50 ms. A number it hasn't sent to this window counts for nothing. The window in control loses control when the newest one is older than:

| | |
|---|---|
| 3 s | as long as it hasn't sent anything since it took control |
| **0.9 s** | from its first ask that sends until it no longer has control. Also when nothing is on the air: between two turns of Call CQ, or in the wait of a repeated message. Otherwise a transmission could begin after the page has gone |

3. **An ask that sends carries the newest number the page has.** If the server sent that one more than 0.9 s ago, the press was held up on the way or the line is too slow to be stopped in time, and nothing is sent.
4. **In case the server itself hangs,** each number that comes back also renews its control at Radio, `hold_control {hold_ms: 900}` (3,000 before it has sent anything), once in 200 ms at most. Without that Radio ends it. It isn't `take_control` again: that one, sent just before a hand touched the radio and arriving just after, would take the radio out of that hand.
5. **What Radio sends for the server itself,** the voice and Tune, has a hold of its own of 0.9 s: `hold {id}`, once in 200 ms at most, for the voice when a packet comes in and for Tune when a number comes back. No renewal of any kind comes from a timer: it would go on for a while after the page has gone.
6. The page: in control and nothing for 0.9 s, it lets go of what you hold. Nothing for 3 s, in any window: the radio doesn't answer.
7. A window from which no number has come for 10 s is closed, with all its sockets. `/talk` and `/screen` get an empty message after 10 s of silence, so that Cloudflare keeps them open.

**Losing control,** in this order, however it happened:

1. Radio `take_control` with an empty name. That ends what's on the air, whichever service was doing it. After a touch at the radio Radio has done it already.
2. `stop` to every service this window has asked to send something, for what's waiting. Not after a touch at the radio: whoever stands there may have started something of their own. Those services also end by themselves what a page has started as soon as Radio's `control` is no longer that page's.
3. Nobody gets control until each of these has answered, or its service has gone: "That part isn't answering. Try again."

### /sound, /screen, /talk

Opened with `?window=3&pass=…` from `/live`'s first message, so that nobody else can hang on to a window. They close with it.

| | The page says | The radio says |
|---|---|---|
| **`/sound`** | `{quality: "normal"/"low"}`, `{back_s: 12}`, `{back_s: 0}` for live, `{got: 5120}` 4 times a second | first `{quality, rate}`, then binary as in "Listen". While it's back, the lines on `/live` are those of that moment, and `{past: {behind_s, has_s, holes}}` 4 times a second |
| **`/screen`** | `{got: 88}` for each picture | binary: `u32` number, `u8` 1 for a whole picture, 3 bytes 0, then H.264 (Annex B). `{blank: "Look at the radio itself."}`, `{blank: null}` |
| **`/talk`** | `{press: 7, beat: 412}`; binary: `u32` press, `u32` number, 960 bytes of sound; `{release: 7}` | `{press: 7, on: true}` once it's on the air, `{press: 7, no: "…"}`, `{press: 7, ended: "…"}` |

- `/talk` is opened when the window gets control on the encrypted address or away, with Transmit on, so that a press needn't wait for it. Open, it does nothing.
- A `press` must have a higher number than any before it on this window. The server then calls Radio Send `start {why: "talk", sound: "linux", user, name, hold_ms: 900, at_most_s: 180}`, puts the sound into PipeWire at `ox62.send`, renews with `hold` as above, and calls `stop` at the end.
- Sound is taken from `ox62.radio`, 48 kHz, and halved once for everybody. One Opus encoder serves everybody who's live, and one more each for whoever is back in time: about 3 to 5 % of one core each at 24 kbit/s (measured on a computer and worked out for this chip). At 48 it wasn't measured.
- TCP with `TCP_NODELAY`, and `TCP_NOTSENT_LOWAT` at 16 KB (32 KB for `/screen`), so that the system doesn't store seconds of old sound. From away that says nothing about the way behind the tunnel, so everything that can pile up is counted by what the page says it got: lines with the beat, sound and pictures with `got`.

### What the web server can't do, by construction

These don't depend on a line of code in it being right:

| It can't | Because |
|---|---|
| send while Transmit is off, RX only is on, a hand is on the radio, or out of band | Radio looks itself, each time |
| take anybody's voice over plain http | that server is made without `/talk` |
| go on sending after it crashed or hung | Radio ends it when its name leaves the D-Bus, and after 0.9 s without a hold (voice, Tune) or a renewed control (all the rest, still to be built) |
| turn on Transmit, SSH, or anything else marked `at_radio` | Settings and System refuse its user |
| reach the radio's chip, or the firmware door of Radio | D-Bus lets its user call neither Radio Change nor Usb |
| open a connection to anywhere | it has no network (`PrivateNetwork`, only `AF_UNIX`) |
| give the screen away from home | the away server is made without `/screen`. There's no check that could be forgotten, as there's nothing to open |
| show a code or password in the picture | Display leaves it out before the picture is made |
| hand out a stored password | it may write secrets, never read them; no answer has one |
| change the system or its own files | read-only, `MemoryDenyWriteExecute`, and only its own folder to write in |
| let MCP send | it isn't MCP's way in, and MCP's user has no Change or Send anywhere |

**What does depend on it,** and so is tested most: the gate, who is let in, which window is in control, at home or away for Transmit, the beat, "Losing control", and refusing `take_control` while something is on the air.

### What stays possible

Said here once, so that nobody has to find it out:

| Who | Can | Can't |
|---|---|---|
| **Somebody on your network who can read or change what passes** | take over a key to the plain address, and with it do what that address allows: look, listen, tune, change settings, delete from the Logbook, restart the radio | send, see or use a password, get into the encrypted address |
| **The same one, at the moment you first accept the certificate** | put themselves in between, and then have what you have there. Only the browser's warning tells you | do it later: a changed certificate brings the warning again |
| **Whoever you let in** at the encrypted address or from away | do what you can there, sending too while Transmit is on, until you remove the device | keep control against a hand at the radio, or send with Transmit off |
| **Somebody who found the address from away** | load the page's files, and use up the three tries of a code you've just shown | make a code appear, learn that one is there, get in but by luck, 3 in a million for each code |
| **Anybody on your network** | keep the page so busy that it doesn't answer | stop the radio or its screen. What a page was sending ends, as its beat is lost |
| **Cloudflare** | read what passes from away | |

### What it needs from others

`docs/services.md` has no tables yet for Web, Mcp, Digital, Morse, Scanner, Antenna, Activity, Flights, Weather, Bands and Explore. Until it has, the apps' papers count. For the page itself these are missing:

| From | What | There today |
|---|---|---|
| **Web's own D-Bus door** | Look `devices` [{`id`, `name`, `way`, `created`, `used`, `open`}], `tunnel` {`status`}; Change `code {by_hand}` (Display says whether a hand at the radio pressed it), `device_remove {id}`, `devices_clear` | no service yet |
| **Mcp** | Look `connections`, `history`; Change `connection_add {name, from}` → {`address`, `key`}, `connection_remove {id}`, `connections_clear`. Mcp itself can't show a code or turn itself on, as it has no Change anywhere, so the web server does both | no service yet |
| **Radio** | Listen, from the web server only: `take_control` with `hold_ms`, and `hold_control {hold_ms}`, which renews it and is refused when the page no longer has it. It's for what other services send for a page. Today only the voice and Tune have the 0.9 s. If the web server hung during a Call CQ, Radio would notice when systemd kills it, after 30 s, or after 3 minutes | no |
| **Digital, Sound, Morse, Antenna** | what a page (`user`, `name`) has started or armed ends as soon as Radio's `control` is no longer that page's; `stop` answers only when it has ended. A repeated message for a page ends after 3 minutes | not looked at |
| **Digital** | Send `auto {on}`: `digital-modes.md` has the button but no action. `picture_change`; `picture_delete` takes `id` there and `file` in Display | no |
| **Display** | Look `state` with `typing` {`title`, `secret`, `max`}; Change `type`; the video at `/run/ox62/video`, blank where section 5 says so; `code` of kind "web" from Settings takes the place of one a page asked for | the doors yes; `typing` is only the title so far; the other two no |
| **System** | `save_report {note}`; the tunnel's status | no |
| **Sound** | `recording_change {file, name, note}`, `recording_add {file}` | no |
| **Logbook** | `contacts_add`, `heard_write`, `heard_change`, `heard_delete`; names for Sites: what's on, test, sync, forget, the certificate | no |
| **Stations** | `remove_birdie`, `cb`, `cb_plans` | no |
| **Explore** | a name on D-Bus in `ox62-online`, for Look `explore` and Listen `explored`. `explore.md` says "Online", and no service has that name | no |
| **Settings** | the list of what's only for the radio, as in `rights/work`; a new help line for Sound quality: "Low uses an eighth of the data" | in part |
| **The rights** | a folder `/data/ox62/from-web` (0750, `ox62-web`, group `ox62`) that the units open for reading to Sound, Digital and Settings only. The web server may read `messages` too, to play and download your recorded messages: that folder is 0700 now | no |
| **The radio's name on the network** | `x6200.local` answers with the IPv4 address only. The ports let in no public IPv6 address, and a browser may try that one first | not looked at |

## 7. It never

- sends your voice without a finger on the button, or anything else without a press that says it sends
- sends again what was cut off, or takes control again, by itself
- lets a second window send, or two windows be in control
- keeps a password in the browser, or shows one that's stored
- shows a code anywhere but on the radio
- loads anything from another address, counts visits, or tells anybody that it was used
- asks for your position or your camera
- changes the volume of the radio when you turn the volume of the browser
- stops the radio's own work because a phone is slow
- shows "Saved." before the radio has said so

## 8. From OpenX6X00

Taken from `remote_server.c`, its page and the manual.

| Kept | How it's here |
|---|---|
| The six digits on the radio's screen: 120 s, 3 tries, 30 s doubling to an hour, at most 16 devices, SHA-256 only | the same |
| Any touch at the radio stops the page at once | the same |
| Sending on a lease with numbered presses, 3 minutes at most | the lease is 0.9 s, not 3 s, a late answer doesn't count, and it holds for everything that sends |
| The beat, "What is shown is from 12 s ago", Try now, and 1, 2, 4, 8, 15 s | the same |
| The faint frequency until the radio has it, back after 2 s | the same |
| Arrow keys, Shift for ten, `[` and `]`, two fingers for zoom, wheel for a step | the same, and Page Up and Down |
| 16 KiB of room for each window, and lines left out | the same room, counted by what the page says it got |
| Asking whether something was stored, not storing it twice | for every save |

| Left out | Why |
|---|---|
| Three kinds of users (view, operate, admin) | one kind is enough for one owner. The radio decides what's only for itself |
| Watching without a code | everybody needs one |
| Talking by a press on, press off; by the space bar; by a headset's button | it's too easy to leave it on |
| Separate pages and ports for remote, files, log and settings | one page, one port |
| Pictures as JPEG | H.264 needs a sixth to a third of the data (measured on a computer) |
| A certificate for 10 years | iPhones refuse it, and it was made with a wrong clock |
| The radio's position from the phone | not in the design |
| The page's own settings for colours | it has the radio's theme |

## 9. Tests

### On a computer, with the pretend radio

`tests/run-here.sh` starts everything. The browser is a real one, driven by a script (Playwright with Chromium, Firefox and WebKit), with a made-up microphone that gives a tone. The pretend radio writes down when it was on the air, and with what. **No test ever needs a real transmitter.**

**Getting in**

1. The code: right; wrong three times; too late by a second; a second one while the first is there; while the radio sends. The waits 30, 60, 120 s and up to 3,600 with a pretend clock, after wrong tries, after one that ran out and after Cancel; afresh after a right one and after Show the code, which works in any wait and in place of a page's code, but not when it's pressed on the page or the Screen tab. A code asked for in one browser typed in another, and at another address: refused, and no try lost.
2. 16 devices, the 17th refused. Names with every sign that's allowed and some that aren't. Two "Phone" at home.
3. The key from plain http opens neither the encrypted address nor away, and the other way round. The file on the radio has no key in it.
4. Removed while it listens, watches and sends: sockets closed within a second, sending over before that, the next request 401.
5. From away: no code can be asked for, the same answer with a code on the screen and with none, `/screen` is 404, "Transmit is only on at home." with At home.
6. The certificate: not made with the clock at 1970; made after the page brought the date; made again when the address, the name or the clock changes, 30 days before the end, with the same key and with a window open. The names in it.
7. The card before the encrypted address, on each of the buttons that lead there. Nothing goes there by itself.

**The gate**

8. Every request and every socket of section 6, from a list the test reads out of the program: with a wrong Host, another site's Origin, the plain address's Origin at the encrypted door with the right cookie, `Origin: null`, no Origin, `Sec-Fetch-Site: cross-site`, no key, a removed key, as GET instead of POST, as a form. All refused, none reaches D-Bus.
9. A service or action that isn't in the lists, `../`, `%2e%2e`, `%00`, a file of another kind, a name that was deleted: 404.
10. Bodies one byte over each limit; headers and a body that come at one byte a second (closed at 10 and 30 s); 50 connections at once, with a window sending meanwhile: it stays on, and ends when let go; 40 asks a second and more.
11. All headers on all answers, errors too. The page works in all three browsers under that Content-Security-Policy with no complaint in the console.
12. `<img onerror>` as a station's name, a decoded message, a contact's note, a device's name, a network's name: shown as those letters.
13. The gate's table, the asks, and what `look` and `do` may ask are the same in the program and in this paper (the test reads both), and each has its action in the service's own list.

**Control**

14. Two windows of one device, and two devices: taking, giving, closing, losing the connection. Only ever one.
15. Each of the pretend radio's knobs, buttons, keys and microphones takes it back, and stops what's being sent. A page that asks for control 40 times a second gets it 5 s after the touch, not before. A `hold_control` that arrives after the touch gives nothing back.
16. Taking it while the other sends, while the radio sends, during the ATU: refused, and nothing stops.
17. Each ask marked **c** from a window that only watches: refused, and the service was never called.

**Sending.** After each of these the pretend radio is off the air, and its times are looked at:

18. Voice: on at the press, off at letting go, the tone in between. The first press, with the browser's question, sends nothing, answered yes or no.
19. Off within 1 s with the button still held: the page closed; the browser killed; the network cut without a goodbye; the packets held back; a line that brings everything 2 s late, also after the page is gone; a slow one with a second of voice still in it; the page's own program stopped in a loop; `ox62-web` killed; `ox62-web` stopped (`SIGSTOP`); the D-Bus connection cut.
20. Off at once: page out of view, window without focus, microphone gone, second finger, a touch at the radio, Let go, Transmit to Off, RX only on, device removed, the web server turned off.
21. Off after 3 minutes, and nothing more until a new press.
22. An old packet, an old press, a `hold` after the end, a `press` with a used number, a press whose beat is 1 s old, a whole second of packets that arrive at once after a hole, a release before `start` has answered, a Send ask whose service answers only after 4 s and then carries it out: nothing goes on the air, and nothing of an earlier press goes out with the next one.
23. Space and Enter on Hold to talk, on every other button that sends, on a row and on the question "Answer DL1ABC?": nothing goes on the air. Enter in Chat's box sends that line, once. Send in the first second after Chat opens: nothing.
24. Each refusal in "Before anything is sent", with its exact words, one after the other, for voice, message, Morse, Call CQ, Start and Tune. On plain http all of them refused by the server too, not only by the page.
25. 19 and 20 again with a repeated message, a long Morse text, Call CQ, Auto, the beacon, a picture, Antenna check and the ATU; and with the page gone while nothing is on the air: between two turns of Call CQ, in a message's wait, between the beacon's turns. For 5 minutes nothing begins, also when another window of the same name takes control.
26. The Screen tab: MSG, then CQ, with Transmit off, without control, on plain http: no sending. With all of it right: it sends, and 19 holds.
27. After the connection is back: no control, nothing sends, "The connection dropped, so the radio stopped."
28. Every action on every Send door asked with the web server's user but no `name`: refused.

**What's on the page**

29. Every control of the Radio tab: what arrives at the radio, and that the page shows what the radio says when that's something else. Wheel turned quickly: at most 10 tunes a second, the last one right. The faint frequency goes back after 2 s.
30. All widths from 320 to 1,920, on their side too, with letters at 200 %: nothing overlaps, is cut off or scrolls sideways. A picture of every page in all three themes.
31. Contrast in each theme, every button with a name, everything reachable with Tab, the order right, the cursor's frame seen.
32. The words: every sentence of the radio's that shows on the page is the same as on the radio. "MCP", never a product's name.
33. Each app on the page with the service stopped, starting, empty and full.
34. A contact saved with the answer lost: one contact, and "Saved.".
35. Paper log with 500 lines, page closed and opened: all there. ADIF out, in again: none twice. A recording of 10 minutes, a photo of 40 million dots, a wrong file of each kind, the card nearly full, the upload broken off: nothing left lying about.
36. A setting of each kind. Everything marked `at_radio`, from the page, by a request of our own and by presses on the Screen tab: refused.
37. Downloads on the encrypted address in all three browsers: the file's sum is right.
38. An update with a window open: the new page comes; with something unsaved it waits.

**Sound and picture**

39. A tone through the pretend radio at Normal and Low: pitch, level, no gap in 10 minutes. Halved without a mirror image of what's above 12 kHz.
40. A line of 100 kB/s, 20 kB/s, 5 kB/s, with 2 % lost and 300 ms on the way, at home and through the tunnel's units with a program in between that stores 1 MB: how far behind (never over 1 s for sound), what's left out, that the window in control keeps it at 20 kB/s with the spectrum on, and that three other windows notice nothing.
41. The same FT8 recording at 48 and 24 kbit/s through the packets: the count of messages read.
42. Playback: two windows at different places, a hole from sending, a tune, the oldest falling off.
43. The video decoded and compared with the picture at the radio; a second window joining; one that stops reading; a code on the screen, and a password while MCP records: not one picture with a digit or a letter of it, looked for in every picture sent.
44. The Screen tab for an hour, and all four windows with everything open: the page's memory grows by less than 10 MB, the server stays under 100 MB and 88 threads.

**Together with the system**

45. Socket activation as in the units, sockets in either order, the service started again with windows open.
46. The service has no way out: every connection it tries fails.
47. The tunnel's units with a small program in cloudflared's place: it reaches the two doors and nothing else.
48. Each kind of upload is read by the service that takes it, and by no other user; none of them can open `/data/ox62/web`.

### To prove on a real radio

- **Silence within a second** when the phone's Wi-Fi is switched off while you talk, when the phone goes to sleep, and when any knob, button, key or microphone is touched. With a dummy load, at the lowest power, and a second receiver to listen
- whether 0.9 s holds over ordinary Wi-Fi, a phone that saves power and a mobile line from away, or cuts people off who are still there
- how long from the press to the air, how a voice sounds, and whether three packets of store are enough over Wi-Fi
- whether talking makes the Wi-Fi drop out near the antenna, or the other way round (RF into the USB cable or the adapter)
- iPhone: microphone, WebSockets and sound with the certificate accepted by hand; the silent switch; Listen with the phone locked; the video's decoder; `x6200.local`
- Android and Windows: `x6200.local`; Chrome's exception for the certificate, and how long it lasts
- an hour of Listen to a phone, at both qualities; Opus at 48 kbit/s by ear with weak signals and Morse
- the processor and the heat with one to four windows: spectrum, sound, video at each quality, and all of it with a full FT8 band
- how long Display takes to get its own picture back from the graphics chip
- the ports handed over by systemd, a service without a network and the address filter, on the radio's own kernel
- the hotspot with a phone on it, `10.42.0.1`
- a real tunnel at Cloudflare: the order of the two rows, `^/mcp`, WebSockets, 125 s, both sockets of sound and spectrum at once, their terms
- the clock from the phone, on a radio that has never had one, and the certificate straight after it
- Wi-Fi turned off or changed from the page
