# OX62 design

OX62 is a robust, safe and cohesive open source operating system made for one radio, the Xiegu X6200. It makes complete use of what the radio can do, and treats everything it can do equally.

| | |
|---|---|
| **Status** | The code is being written on its own branch. Nothing has run on a real radio yet. |
| **Last changed** | 31 December 2026 |
| **Licence** | GPL 3 |

Everything here has been agreed one piece at a time, except what is listed under [Still to decide](#15-still-to-decide). Some choices also need proving on a real radio, and those are listed under [To prove on a real radio](#14-to-prove-on-a-real-radio).

The callsign, grid square and signals in the pictures are made up.

## Contents

1. [The rules we design by](#1-the-rules-we-design-by)
2. [What we are building on](#2-what-we-are-building-on)
3. [The foundation](#3-the-foundation)
4. [How the radio behaves](#4-how-the-radio-behaves)
5. [Transmitting](#5-transmitting)
6. [Knobs and buttons](#6-knobs-and-buttons)
7. [The main screen](#7-the-main-screen)
8. [The apps](#8-the-apps)
9. [The web server and other ways in](#9-the-web-server-and-other-ways-in)
10. [Claude and MCP](#10-claude-and-mcp)
11. [The first time you switch on](#11-the-first-time-you-switch-on)
12. [Everyday care](#12-everyday-care)
13. [Testing and releases](#13-testing-and-releases)
14. [To prove on a real radio](#14-to-prove-on-a-real-radio)
15. [Still to decide](#15-still-to-decide)
16. [Considered and left out](#16-considered-and-left-out)

## 1. The rules we design by

- **Everything needs a reason to be there.** If we can't give a good one, it doesn't go in. That includes every app and every setting. We give plenty of choice, but nothing that repeats something else.
- **Use what the industry has proven.** The test is what the Steam Deck and Android do, as both are built on Linux.
- **The X6200 comes first.** It isn't ham radio first. Shortwave, FM radio and airband matter as much as the ham bands.
- **Copy what stock does, where possible.** We start from how Xiegu's own system behaves, and only change something for a reason.
- **Keep it simple and light.** No hidden pages, no surprises, and nothing changes by itself unless this document says so.
- **One of everything.** Every list, button and knob works the same way on every screen.
- **It is for many users.** Nothing about one person's radio is built in.

## 2. What we are building on

| Part of the X6200 | What it is |
|---|---|
| Processor | Allwinner A33/R16, four Cortex-A7 cores |
| Memory | 1 GB |
| Graphics chip | Mali-400 |
| Screen | 800 × 480, mounted on its side |
| Wi-Fi and Bluetooth | Realtek RTL8723DU |
| Radio chip | STM32H725, running Xiegu's own firmware |

**The radio chip keeps Xiegu's official firmware**, 1.0.8 at the time of writing. It does the receiving, filtering and transmitting. OX62 replaces everything above it.

That firmware sets some limits:

- Linux gets the sound from one receiver, plus a picture of the spectrum about 28 times a second. It doesn't get the raw signal, so OX62 can't decode a whole band of stations at once.
- The microphone's talk button may reach the radio chip directly, without asking Linux. See [To prove on a real radio](#14-to-prove-on-a-real-radio).

OX62 also learns from [OpenX6X00](https://github.com/Guru-RF/OpenX6X00), the open source system for the X6100 and X6200. Good parts can move across, as both are written in C and C++.

## 3. The foundation

| Part | Choice | Why |
|---|---|---|
| Linux | 6.18 | A long-term version, supported until December 2028 |
| Startup code | U-Boot, latest release | The standard for devices like this |
| Updates | RAUC, from GitHub releases | Used by the Steam Deck |
| Starting and watching services | systemd | Used by the Steam Deck and most Linux computers |
| Messages between services | D-Bus | Already there, as systemd, Wi-Fi and Bluetooth use it |
| Our own code | C++ | The proven decoders are already C and C++ |
| Screen toolkit | LVGL 9.6.1, unmodified | Light, and knobs are a standard part of it |
| Drawing | The graphics chip draws everything | Leaves the processor free for decoding |
| Settings and logbook | SQLite | Survives power cuts, and used throughout Android |
| Sound | PipeWire | Used by the Steam Deck |
| Wi-Fi | NetworkManager | Proven on this exact Wi-Fi chip |
| Bluetooth | BlueZ | The standard for Linux |
| Build system | Buildroot, on GitHub | Only puts in what we list |

### How it fits together

```
 At the radio     In a web browser      Claude        Program on a computer
      |                   |                |                    |
   Display           Web server       MCP server           USB cable
      |                   |                |                    |
      +-------------------+---- D-Bus -----+--------------------+
                                  |
    Radio    Sound    Settings    Station names    FT8    Morse    Scanner   ...
      |
 Xiegu's radio chip
```

- **A service** is a program that runs in the background and does the work. **An app** is what you open and see.
- **Every service runs separately.** If one crashes, only that one restarts. If FT8 stops, you keep listening.
- **Every service has its own Linux user**, and can reach only what its job needs: which files, which other services, which settings it may change, and whether it gets the internet. The screen and the web page may change settings for you. The others may only change their own. So a fault or a break-in stays where it happened.
- **Only the Radio service talks to the radio chip.** Everything else asks it.
- **Display does all the drawing.** Apps don't draw their own screens. FT8 hands over what it decoded, and Display shows it.
- **Work is done once.** FT8 decodes once, and the radio's screen, the web page and Claude all see the same list.
- **Live sound and the waterfall take a direct route**, because they are a constant stream and not messages.

### The card

OX62 runs from its own SD card, 8 GB or bigger. Taking the card out gives you Xiegu's original system back.

| Part | Size | What it holds |
|---|---|---|
| Startup code | 4 MB | The first thing the processor runs |
| System A | 1 GB | A complete OX62 with its own Linux, read-only |
| System B | 1 GB | The spare copy, where updates go |
| Data | The rest | Settings, memories and the logbook, on a format that survives power cuts |

- **Two system copies** mean a bad update can always be undone, Linux included.
- **There is no separate boot partition**, because U-Boot can read Linux from inside each copy. A shared one would be a weak spot, since one bad update there would break both.
- **The data area can't be opened by a Windows PC or Mac.** You get files off through the web page.

### Starting up

1. The processor runs the startup code.
2. The startup code picks System A or System B and starts its Linux.
3. Radio, sound and screen start first. Wi-Fi, Bluetooth and the rest follow, so you aren't kept waiting for them.

The very first stage stays on the 2017 version Xiegu uses, which wakes up the memory. A newer one left some X6200s with a dark screen. It is the one place we don't use the latest.

The splash screen spells out OX62 in falling code, in white and grey on black, so it suits any theme. Along the bottom are the OX62 version, "for Xiegu X6200" and the radio firmware version. Xiegu's own logo isn't used, because it belongs to them.

![The splash screen](docs/images/splash.png)

### Updates

1. The radio looks for a new version on GitHub and shows a small sign. You can also press **Check**.
2. It never installs until you press **Install**.
3. It installs to the spare copy while you carry on using the radio.
4. It saves a copy of your settings, then switches over when you restart.
5. The new version gets three tries to show that it works. If it doesn't, the old one comes back by itself.

- **You can also go back by hand**, from Settings. Your settings go back with it, but your logbook is never touched.
- **Every update is signed**, and the radio refuses any that aren't.

### systemd

- Starts services in the right order, and restarts any that crash or freeze.
- Puts radio and sound first, so a busy app can't make the tuning knob lag.
- Restarts the whole radio, using a timer in the processor, if everything stops.
- Closes everything properly when you switch off.

### Drawing the screen

- **The graphics chip draws one complete picture each time**, already turned the right way round. If nothing has changed, nothing is drawn.
- **There is no display server and there are no layers.** Those are for systems where many programs draw at once, and here only Display does. It also means there is no list of "what changed where" to go wrong.
- **We draw the waterfall and spectrum ourselves**, inside the same picture, as no toolkit comes with one.
- **If the speed test on the radio fails**, the next step is to look at the results together. Qt is the next toolkit to try if LVGL is the cause.

### Settings, memories and the logbook

- One service looks after the settings, and everything else asks it.
- There are two files: one for settings and memories, and one for the logbook.
- SQLite's power-cut protection stays on.
- The logbook follows **ADIF**, the standard that logging programs and websites use to pass contacts to each other. ADIF is a file format, not a database, so the contacts are kept in SQLite under ADIF's own names and values, as QLog and Wavelog do. Nothing has to be translated on the way in or out.

### Sound, Wi-Fi and Bluetooth

- **PipeWire** shares the sound out to the speaker, decoders, Bluetooth and web page. Its video part stays in, for the [Screen tab](#the-web-server). PulseAudio is the fallback if PipeWire is too much for the processor.
- **Wi-Fi** brings across OpenX6X00's fix for channel 11, where the X6200's own clocks cause interference. You can join by pressing the WPS button on your router, or with a password. The kind of WPS where you type a number is left out, as it is easy to break into.
- **Wired internet** works through a USB network adapter in the HOST socket. Plug it in, and the radio uses it instead of Wi-Fi.
- **Bluetooth** is off until you turn it on, then remembers your choice.

### Building it

- Buildroot 2026.11 to begin with, then the next long-term release, 2027.02.
- Builds run on GitHub, and only when someone asks for one.
- C++ is kept simple, and every build is checked automatically for memory mistakes. A build that fails can't be released.

## 4. How the radio behaves

### Tuning and mode

1. As you tune, the radio picks the usual mode for where you are: CW in the Morse part, LSB or USB in the voice and digital parts, and AM or FM for broadcast stations.
2. It only picks when you cross into a different part, never while you move around inside one.
3. You can change the mode yourself at any time, and it stays until you cross into a different part.
4. VFO A and VFO B each store their frequency and mode, so swapping takes you back to exactly how you left it.
5. Nothing else changes when you tune. There is no setting for any of this.

### One setting for the whole radio

PRE, ATT, AGC and the antenna tuner (ATU) don't belong to a band or a VFO. They only change when you change them.

Each mode remembers its own filter, so changing it on voice doesn't touch Morse.

### Changing band

- The BAND buttons step through 1.8, 3.5, 7, 10, 14, 18, 21, 24, 28 and 50 MHz, then FM radio, then airband. This is the same as stock.
- Stock's HAM BAND / ALL BAND setting stays, and starts on HAM BAND.
- You land where you last were on that band, in the mode you were using.

### Switching on

You land on the main screen exactly where you left it: same VFO, frequency, mode and volume. The radio saves your place shortly after you stop tuning, so this works even if the battery died. It always starts up receiving.

### Apps borrow the radio

- An app can tune the radio for its own needs. When you close it, the radio goes back to exactly how it was, even if the app crashed.
- If you picked somewhere to go, like a station in Broadcasts, you stay there.
- The same goes for Claude.

### With a WR12 plugged in

The WR12 is Xiegu's add-on receiver, for 54 MHz to 1 GHz. It plugs into the HOST socket and sits between the antenna and the radio.

- OX62 supports it, so you can tune up there like anywhere else. It's only for listening.
- **While the WR12 is receiving, nothing can transmit**, whatever is pressed, because that could damage it.
- The radio asks once whether it really is a WR12, as some GPS receivers look the same to it. And it asks when one is pulled out while it was receiving. Until you've answered, nothing can transmit.

## 5. Transmitting

| Who | Can transmit? |
|---|---|
| **You, at the radio** | Yes |
| **A program on a computer, over the USB cable** | Yes, as on stock |
| **You, from the web page** | Yes, once you turn it on |
| **Claude** | Never |

- **TX allowed** is a list with two choices. **Ham bands** is where it starts, and **Anywhere** is 0.1 to 55 MHz. It stays where you set it. FM radio and airband are always receive only.
- **RX only** is the master switch. When it's on, nothing transmits, whatever else is set.
- **The radio only transmits by itself in two apps**, and only after you've switched it on there: WSPR, and FT8, FT4 or FT2 with Auto on.
- **A bad antenna match lowers the power** by itself, to protect the radio.
- **On battery the most is 5 watts**, and 8 with a power supply. The screen always shows what you really get.
- **If a Bluetooth headset disconnects while you're talking through it**, the radio stops sending.
- **OX62 doesn't ask about licences.** The ham band list is a worldwide one and is wider than some countries allow. Following your own licence is up to you.

### From the web page

You can talk using your phone's or computer's microphone, send MSG messages and Morse, make contacts in Digital modes, run Antenna check and tune the ATU.

- **Transmit** is a setting for the web server: **Off**, **At home**, or **Home and away**. It starts off, so you choose whether the radio can be keyed when nobody is next to it.
- RX only, TX allowed, your power limits and the antenna protection all apply, just as they do at the radio.
- **You hold a button to talk.** If the connection drops, the radio stops sending within a second. It also stops after three minutes, in case a button gets stuck.
- Only the person in control can send. Touching the radio stops it and takes control back.
- The radio's screen shows that it's sending, and which device is doing it.
- Browsers only allow the microphone on a secure page. Your own web address already is one. At home, your browser shows a warning the first time, because the radio makes its own certificate.

## 6. Knobs and buttons

### On top, all as stock

| Button | Press | Hold |
|---|---|---|
| AM/FM | Steps through AM, FM and SAM. In the FM radio band also WFM, the wide FM that music stations use | |
| CW | Morse. Again: CW-R, the other side | |
| SSB | LSB or USB | Digital on or off: LSB-D or USB-D |
| A/B | Swaps between VFO A and B | Makes both the same |
| ATU | Turns the antenna tuner on | Tunes the antenna |
| FST | Changes the tuning step | Locks the buttons and knobs |

### Knobs

- **The big knob** tunes.
- **The volume knob** steps through volume, squelch and RF gain when you press it. **Holding it turns MCP on or off.**
- **The double knob** has one rule everywhere: the outer ring chooses, and the inner ring changes. On the main screen, pressing it opens and closes [Playback](#playback).

On the main screen, the outer ring steps through six settings, shown at the bottom left. They are the same in every mode:

![The six settings on the double knob](docs/images/double-knob.png)

**What you choose has its own button.** Where an app or a list has a button free, the middle one is for what you've chosen, such as Open, Listen to or Send. If it's the only button on the screen, it's the first one, on the left. Pressing the double knob does the same.

The icons match the knobs: a dial for the volume knob, and a ring with a dot inside for the double knob's outer and inner rings. They are the same in all three themes.

- **RIT** moves what you hear slightly, without moving where you transmit. It goes back to zero when you tune somewhere else.
- **Memories** steps through your saved frequencies, and the radio jumps to each one.
- When you pick something on a button that has a number, like NR strength, the inner ring changes that until you press GEN.

### Playback

The radio always keeps the last minute in memory: the sound, the spectrum, the waterfall and the signal meter. So you can hear and see something again straight away, or save it.

![The Playback menu just opened, and 12 seconds back](docs/images/playback.png)

**Pressing the double knob opens the Playback menu**, and pressing it again closes it. Opening it changes nothing: you go on hearing live until you choose something. Closing it stops and saves any recording, and takes you back to live.

| Button | What it does |
|---|---|
| Last minute | Saves the last minute as a recording, in one press |
| Record | Records what you're hearing, starting 5 seconds before you pressed it. If you've gone back, it starts from there and takes you back to live. Another press stops it |
| Recordings | Opens your recordings in Logbook |
| Skip back | Jumps back 10 seconds. Press it again to go further |
| Back to live | Takes you back to live, with the menu still open |

- **The inner ring** moves back or forward too, a second at a time, or five when you turn it quickly.
- **The spectrum, waterfall and signal meter all move with the sound**, in 2D and in 3D. The clock and the frequency bar stay live.
- **Tuning, transmitting or reaching the end** takes you back to live as well.
- **A recording carries on while you tune, press a front button or open an app.** A red dot shows in the frequency bar. Pressing the double knob on the main screen always stops and saves it.
- **On the radio's speaker or wired headphones, you miss what's said while you listen back.** Xiegu's firmware either plays the receiver or plays a recording, and it sends Linux no live sound while it plays one. The spectrum and waterfall come in separately and are still saved, so you can go back and see what you missed, but not hear it.
- **On Bluetooth and the web page nothing is missed.** You stay behind live for as long as you like.

### The six front buttons

Each front button shows its own five actions along the bottom of the screen. There are only ever five, with no second page. Anything else goes in Settings.

![The five actions for each front button](docs/images/front-buttons.png)

**GEN** is what you see when you switch on. **Holding it takes a screenshot**, on any screen. Print Screen does the same on a USB keyboard.

| Action | What it does |
|---|---|
| AGC | Evens out loud and quiet signals |
| PRE | Boosts weak signals |
| ATT | Turns down very strong ones |
| Waterfall | Switches between 2D and 3D |
| Memory | Saves the VFO to Memories |

**APP** opens the apps. **Holding it opens the app that suits where you're tuned:**

| Where you are | What opens |
|---|---|
| The Morse part of a band | Morse, in its Chat |
| A spot for FT8 or another digital mode | Digital modes, already in that mode |
| A broadcast station, or an aircraft frequency on HF | Broadcasts, on that station |
| Weather charts, NavTex or Volmet | Weather |
| Airband | Flights |
| A CB channel | CB channels, on that channel |
| Talking on a ham band | A new contact in Logbook, filled in, ready for the callsign |

Anywhere else nothing opens, and a short message says so.

The menu has up to 12 apps on a page. The row underneath is **Apps**, then four quick switches: Wi-Fi, Bluetooth, MCP and RX only.

**Apps** steps through the pages of apps and says which one you're on. Turning the outer ring past the last app on a page does the same. The menu opens on the page with the app you used last.

**Plug in a keyboard, or pair one, and the keys on the screen disappear**, everywhere in the system. You see just the box you're typing in. Turn the double knob and they're back.

**Go to**, in the Memories app, opens a number pad for typing a frequency. F-INP on the hand microphone opens it from anywhere.

![The number pad for typing a frequency](docs/images/number-pad.png)

- You choose numbers with the double knob, or type them on a USB keyboard. You type in MHz, so 14.074 is FT8 on 20 metres.
- Point, Delete, Cancel and Go are always in the same place along the bottom, so the knob only has to choose numbers.
- **Go** tunes there, picks the usual mode and takes you to the main screen.
- The frequency button on the hand microphone opens the same pad.

**KEY** is for sending Morse: Speed, Tone, Chat, Tone volume and Break-in. **Chat** opens the Morse app where you read and answer, and Send is on the same button there. **Holding KEY opens the rest of the Morse key's settings**, such as the type of key and the dash length.

![Pressing KEY, and holding it](docs/images/key-menu.png)

**MSG** sends short messages. It has the same five on voice and on Morse.

- **CQ, Answer, Report and 73** cover a contact from start to finish. **My own** is for anything else, and starts empty.
- **On voice** they are recordings of you, so they start empty. **On Morse** they are text, ready to use with your callsign filled in.
- A press sends, and another press stops it. Holding lets you record, type or rename. An empty one never transmits.
- **On Morse, the other station's callsign fills itself in** from what they send. The button shows it, so you see who you're answering before you press. The radio only takes a callsign it's sure of. If it read it only once, it has a question mark, and a press lets you check it first. If nobody has been read yet, you type it.
- **Holding MSG shows all five in one list**, for voice and for Morse, without sending anything.
- A message can repeat by itself, but only if you turn that on for it. You set the wait between repeats there too.
- Recording what you hear isn't here, because MSG is for sending. It's in [Playback](#playback).

**DFN** cleans up the sound: Noise reduction, NR strength, Noise blanker, NB strength and Notch. The strengths have their own buttons so you can change them without switching anything off. The notch finds the whistle by itself. Choosing it by hand, and the blanker width, are in Settings. **Holding DFN opens them.**

**DFL** sets the filter. Every mode has three presets, with Default always first, then Filter width and Filter shift.

| Mode | Default | Preset 2 | Preset 3 |
|---|---|---|---|
| LSB and USB | 2.5 kHz | DX, 2.2 kHz | Crowded, 1.8 kHz |
| Morse | 500 Hz | Crowded, 250 Hz | Weak, 150 Hz |
| Digital | 3.1 kHz | PSK, 500 Hz | WSPR, 200 Hz |
| AM | 8 kHz | Crowded, 5 kHz | Weak, 4 kHz |
| FM | 8 kHz | Narrow, 6 kHz | Weak, 5 kHz |
| FM radio | 16 kHz | Crowded, 8 kHz | DX, 6 kHz |

**Holding DFL opens every preset** for the mode you're in, so you can change their edges.

Filter shift is dimmed in Morse, AM and FM, because the filter has to stay centred on the signal. The numbers come from OpenX6X00 and will be fine-tuned by ear.

## 7. The main screen

![The main screen with the 2D waterfall](docs/images/main-screen.png)

- **The look** comes from a theme, and there are three. **Matrix** is the one it starts with: green on black, in the style of the Matrix theme in OpenX6X00. **Xiegu** looks as close to the stock radio as we can make it, in its colours and, where possible, in the style of its panels, buttons and text. **1-bit** is black on off-white with nothing in between, like an old LCD, in the style of the 1bit theme in OpenX6X00. Every button and knob does the same job in all of them, as set out under [The look](#the-look).
- **Top left** has the VFO you're on, mode, AGC, PRE, ATT and ATU. The small icons underneath are Wi-Fi, Bluetooth, music, keyboard, a satellite dish for GPS and a robot head for MCP. Each is dim when it's off. The robot lights up while something is connected to MCP. The other VFO isn't shown.
- **The signal meter** comes in two styles, **Bars** and **Needle**, and you choose in Settings. Bars is where it starts. Both mark the strongest recent signal for a second and a half, and show your power and antenna match while you transmit.
- **Top right** has the battery, the time left and the clock.
- **The bar below** has the name of what you're tuned to, the frequency, the mode, then **your callsign to the left of your grid square**. Above those are NR, NB and DNF for noise reduction, noise blanker and notch, dim when off and lit when on. The red RX tag for RX only appears next to them while it's on, and so do split, RIT and XIT. A red dot means it's recording. It's the same row as in OpenX6X00, with every tag the same distance from the next.
- **The middle** is one third spectrum and two thirds waterfall. A red line 3 pixels wide shows where you're tuned, with a red shade for the filter. Nothing is ever drawn over that line. The waterfall background is dark teal. **In Matrix the spectrum is coloured by strength too**, close to the waterfall's colours: dark green at the bottom, then bright green, yellow, and orange for the strongest.
- **The coloured strip** shows the parts of the band: CW, digital and voice. The red line goes underneath it. Its width is in Settings, under Freq. line. The small grey part is for beacons, which are test transmitters. It isn't red, because red is kept for where you're tuned, very strong signals and warnings. The thin lines of station names start right at the strip. A name that doesn't fit isn't shown, and neither is its line.

### The signal meter

![Both signal meters in all three themes](docs/images/signal-meters.png)

The needle uses the same scale, so it always agrees with the bars. The small triangle marks the strongest recent signal.

### The look

- **There is one design, not three.** Every screen has the same layout, sizes, wording and parts in all three themes. A theme only changes the colours, the lettering, the style of the edges and how signals are drawn.
- **Matrix uses OpenX6X00's own colours and font** (Share Tech Mono), exactly, on every screen and on the web page. **The falling code** behind the signals, and over the whole screen when the radio is left alone, is OpenX6X00's own too, taken over as it is.
- **Lists glide, as in OpenX6X00.** A new row slides smoothly into place, in every app. If you've scrolled back to read something, the list stays where it is.
- **Inside the apps, OpenX6X00's layouts are the pattern**, refined where we can make them clearer. The main screen, the apps menu and Settings have OX62's own layouts.
- **Nothing is said twice on one screen.** The frequency bar stays the same in every app, with the band or the station's name at its left. The app's own name is only in the line below.
- **Things on one line share one centre.** In the frequency bar that's the frequency, its mode and a name that stands alone. Where a side has two lines, like NR, NB and DNF above your callsign, the pair sits around that same centre.
- **Neat to the pixel.** The same space on both sides, the same gaps between the same things, and what stands in the middle is exactly in the middle. A test measures it in all three themes.
- **Every screen is checked in all three themes** before a release.

![The main screen, Broadcasts and Settings in all three themes](docs/images/three-themes.png)

### The 3D waterfall

It fills the middle of the screen, in the OpenX6X00 style. The pale line at the front is what's there right now. The radio starts on 2D and remembers your choice.

![The main screen with the 3D waterfall](docs/images/main-screen-3d.png)

### Names for what you hear

One service holds all the station lists, and shows the best match at the top left:

- your own Memories, which always win
- local FM and AM stations
- the shortwave timetable
- special stations, such as number stations and time signals
- aircraft frequencies on HF
- stations from the Activity app
- birdies, which are false signals made by the radio itself
- the band plan

If nothing matches, you see the band, like "20m".

![Station names on the main screen](docs/images/station-names.png)

The same service answers questions about stations in general, not only the one you're on:

| You can ask by | Like |
|---|---|
| Name | When is The Buzzer on? |
| Country or language | What can I hear in English now? |
| Kind | Which time signals are there? |
| Part of the spectrum | What's between 6 and 7 MHz? |
| Time | What starts in the next hour? |
| Where you are | What is aimed at my part of the world? |

The answer comes from all the lists at once, and says which frequency to try first. For one station you get everything there is: every frequency, its hours and days, the language, where it's sent from and what you'll hear.

The main screen, Broadcasts, Memories, Activity, the web page and Claude all ask this one service, so they always agree. The lists are kept on the radio in SQLite files that are only ever read, and they work with no internet, apart from Activity. One **Update** button refreshes them all.

### When you leave the radio alone

After 5 minutes the screen shows falling green code, and you still hear everything. You can change the time or turn it off in Settings. The first touch only brings the screen back, so nothing changes by accident. Transmitting or a low battery warning stops it at once. The screen doesn't go dark by itself unless you set a time for it. A short press of the power button makes it dark straight away, while the radio carries on.

## 8. The apps

There are 19 apps on two pages, in this order. The first page has the ones you'd use most.

![The first page of apps](docs/images/apps-menu.png)

| App | What it does | Its reason to be there |
|---|---|---|
| **Digital modes** | FT8, FT4 and FT2, JS8, WSPR, RTTY, PSK31 and PSK63, Olivia, SSTV pictures, and HFDL from aircraft | Only the radio can turn these signals into text and pictures |
| **Morse** | Reads, answers and teaches Morse, described below | One place for one skill |
| **Scanner** | Steps through frequencies and stops when something is on air | Listens while you do something else |
| **Antenna check** | Sends a weak signal across the band and shows where your antenna works best | Helps you set up an antenna and find faults |
| **Bands** | Which bands are working: what others hear, what you hear, a forecast, a world map, and 18 beacons | Tells you which band to use now |
| **Activity** | Who has been reported on air, including from hills and parks | Pick someone and the radio tunes to them |
| **Broadcasts** | Local, worldwide and special stations, plus aircraft frequencies on HF | Finds stations by name |
| **Flights** | The aircraft around you, over the internet | See the planes while you listen to airband |
| **Weather** | A forecast from the internet, plus weather charts (WeFax), ship warnings (NavTex) and Volmet off the air | Works with no internet when you're out |
| **Memories** | Your saved frequencies, and **Go to**, for typing one in | Gets you to a frequency quickly |
| **Logbook** | **Contacts**, with an optional hill or park reference, and **Heard**, each as a list or a map, and what you've saved: **Recordings** and **Pictures**. It sends your contacts to online logbooks too | Keeps a record on the radio, even with no signal |
| **Settings** | Everything else, including GPS and the clock | One place for all of it |

![The second page of apps](docs/images/apps-menu-2.png)

| App | What it does | Its reason to be there |
|---|---|---|
| **Field guide** | An introduction to radio: a guide, the words people use, and cheat sheets | Someone new can learn from the radio itself, with no internet |
| **Explore** | Suggests about ten things worth hearing right now, from where you are | You don't need to know any frequencies |
| **CB channels** | The CB radio channels of your country by number, with a bar for each that shows who's talking | CB goes by channel number, not by frequency |
| **Watch** | Listens to a few frequencies for hours, then shows what came on, with recordings | Scanner needs you there, and this doesn't |
| **Noise finder** | Shows how noisy each band is and what the noise might be, and helps you walk to where it comes from | Noise from things at home spoils more listening than anything else |
| **Birdies** | Finds the false signals the radio makes itself | You, Scanner and Claude don't mistake them for stations |
| **Terminal** | A Linux command line on the radio's own screen | You can look inside the radio without a laptop |

**Morse** opens on a list in plain words:

- **Chat** shows the words as they're sent. Underneath are three things you can say back: "Answer them", "Give a report" and "Say goodbye", with your callsign already filled in. As soon as they've sent back your callsign with a report, **Save QSO** puts the contact in your Logbook, and anything that comes later is added to the same entry. The first time you answer somebody, the radio first moves exactly onto their frequency, so that they hear you. The line at the bottom says in words what's going on. When somebody has finished a message, it says that in plain English too: "GE TNX FER CALL UR RST 579" becomes "Good evening, thanks for the call, your report is 579".
- **Learn the letters, Write what you hear, Callsign game** and **Send freely** are for practice, and never transmit. They keep your scores, so you get more of what you find hard.

**Morse on the main screen.** When you tune into the Morse part of a band, the radio goes to CW by itself. Stop on somebody who's sending, and a box of three lines shows their words, scrolling as more comes in. How fast they send is in the bar at the top, between the band and the frequency. The little bars beside it show whether you're lined up with them: the lit one is in the middle when you are, and otherwise on the side to turn to. With only noise there's no box at all. It goes when you tune on.

**With a keyboard plugged in, just start typing.** In the Morse part of a band, Chat opens with your words in its box. Nothing goes out until you press Send or Enter.

![Chat, opened by typing on a keyboard](docs/images/morse-type.png)

![Morse on the main screen, in Scanner and in its app](docs/images/morse.png)

Every screen of the app, first Chat, then practice:

![Chat](docs/images/morse-read.png)

![The four for practice](docs/images/morse-learn.png)

**Antenna check** transmits at about 1 watt, and only when you press Start. It is good at finding the best spot, but isn't an exact measurement.

**Bands** works out its forecast on the radio, from where you are, so it also works with no internet. The tables it needs, of how the upper atmosphere behaves each month, are part of OX62: they're about half a megabyte and don't change. The sun's activity is fetched once a day when you're online and kept on the card, together with what's expected of it for the next few years. A radio that has never been online starts with the figures that came with OX62.

**Weather** shows how old the forecast is, only updates while it's open, and sends the weather service a rounded position.

**Heard and Contacts are separate lists**, so a station you only heard never ends up in your contacts or your exported logbook.

**Everything you save is in Logbook.** Its List button steps through Contacts, Heard, Recordings and Pictures. Pictures holds your screenshots, and the SSTV pictures and weather charts you've received, which also stay in the apps that made them. There is one copy of each, so deleting it in one place deletes it in both. Passwords, keys and the six-digit code are blanked out in a screenshot.

### Inside FT8

![FT8: listening, choosing where to transmit, and Auto](docs/images/ft8.png)

- **The list scrolls down by itself,** gliding as each new station comes in. In each turn, the stations most worth answering are at the bottom, so they're always in view.
- **The big knob sets where you transmit.** While you turn it, the list fades away and the waterfall fills the space, so you can see the gaps. The list comes back 3 seconds after you stop. To begin with, the radio finds a quiet gap by itself.
- **Nobody is chosen until you turn the double knob.** Then the middle button says **Answer**, with their callsign.
- **A contact needs one press.** The radio sends each message in turn, and saves the contact in your Logbook at the end.
- **If several people reply to your CQ**, a country you haven't contacted yet goes first, then the strongest signal. The others stay in the list, marked "For you".
- **Auto** makes contacts by itself. It answers people who call you, and CQs from anyone you haven't contacted yet on that band, new countries first. It has its own button, and starts off each time you open the app. **Stop** ends the contact and turns Auto off, and so does leaving the radio untouched for 30 minutes.
- **Contacts made by Auto may not count for awards.** The ARRL's DXCC award and contests don't accept automated contacts.

**View: Map** has a live map in place of the list:

![FT8 on the map: choosing somebody, the next person, a contact, and zoomed in](docs/images/ft8-map.png)

- **It changes by itself after each turn.** A ring is somebody the radio has heard, and a filled dot is somebody you've contacted on this band and mode. Save a contact, and their ring fills in. Those heard in the last minute have their callsign beside them. After 15 minutes without being heard, they leave the map.
- **The outer ring goes from person to person,** from west to east. The side shows their callsign, country, distance and signal, and the line below says what they're doing.
- **Answer, Auto and Call CQ work as in the list.** During a contact, the line to them is gold while you send and green while you listen.
- **It zooms by itself,** as near as it can with everybody on the map.
- **It shows where it's day and where it's night,** with a sharp edge between them.
- **The big knob still sets where you transmit.** The map fades away for the waterfall, and then comes back.

FT4 and FT2 work the same way, two and four times as fast. JS8, WSPR and HFDL have the map too. RTTY, PSK, Olivia and SSTV don't, because their signals don't say where they come from.

### Inside Field guide

![Field guide: the guide, a chapter, a page, the words and two cheat sheets](docs/images/field-guide.png)

- **Guide** has seven chapters: Start here, Things to hear, The bands, Signals, Antennas, Ham radio and Problems. **Carry on** goes back to where you stopped reading.
- **A page can do things.** Example plays a short recording, so you know what to listen for. Hear it tunes to the real thing, and Open goes to the app that reads it.
- **Words** explains about 150 terms, from A to Z.
- **Cheat sheets** are one screen each, to glance at while you're on the air: the alphabet with its Morse, what to say in a first contact, Q codes, signal reports, short forms, numbers in Morse, this radio's buttons, and wire lengths.
- It's all built in, so it needs no internet. It's written for listeners first, and for any country. Where rules differ, it says so.

### Inside the rest of the second page

![Explore, CB channels, Watch, Noise finder and Birdies](docs/images/page-two.png)

- **Explore** puts together what's on air now, the band forecast for where you are, and what your radio has really heard. The bars show your chance of hearing each one. It mixes different kinds, and **More ideas** gives you the next twelve. It works with no internet.
- **CB channels** works like a CB set: each click of the big knob is the next channel. The bars show which channels are busy. The radio can see about 33 of the 40 at once, and **Scan** looks at them all. It knows the channels of Europe, the UK, Germany, the USA, Australia and Poland, and starts with your own country's. It's for listening. TX allowed decides about sending, as it does everywhere, and CB isn't a ham band.
- **Watch** takes turns between your frequencies, as there's only one receiver. It can miss a short call if you choose more than one. The next morning, each frequency has a line showing when something was on, and you can play each recording. **Save** keeps one in Logbook. The battery won't last a whole night, so it tells you when to plug in.
- **Noise finder** measures every band, then again after you've switched something off, so you can see what made the difference. **Hunt** is for walking around with the radio: the line rises as you get closer, and you can mark places. What it says about the cause is a guess, and it tells you how sure it is.
- **Birdies** needs the antenna unplugged, while Antenna check needs it plugged in, so they're separate apps. The birdies it finds are marked on the waterfall, and Scanner and Claude skip them.

### Inside Terminal

![Terminal, typing with the knobs, and any screen with a keyboard plugged in](docs/images/terminal.png)

- **You're an ordinary user, `ox62`, not root.** You can look around, read the logs, run scripts and use the network, and your files survive updates. You can't change the system, read saved passwords, or transmit. A wrong command can't harm the radio.
- **Type** opens the same on-screen keyboard as everywhere else, with your earlier commands on a button.
- **The `ox62` command** asks and tunes the radio from here: `ox62 tune 14.074 usb-d`, `ox62 find-stations habana`, `ox62 listen ft8`. It can do what Claude can do through MCP, but it needs no key and no network. It never transmits or changes a setting. It's handy in small scripts, and over SSH too.
- What's running carries on when you leave the app.
- It's only on the radio itself. The web page and MCP have no terminal.

### Inside Broadcasts

It follows the Broadcasts app in OpenX6X00 closely:

![Broadcasts: its lists and what's inside them](docs/images/broadcasts.png)

- **List** changes what you see. **Local** has FM and AM stations near your grid square, **Global** has shortwave from around the world, **Countries** has the same stations country by country, **Special** has number stations, time signals and the like, and **Aircraft** has the frequencies aircraft use on HF.
- A green dot means it's on air now, and a grey one means it isn't. Local stations have bars for how strong they should be with you.
- The outer ring chooses, and the middle button plays it. It says **Listen to** with the frequency, or **Open** for a country or a station on several frequencies at once. Pressing the knob does the same.
- **Show** has just what's on air, or everything. Special shows what's on now and next, or can be grouped by kind.
- **Search** is the last choice on the List button. Type a name, country, language or frequency, and it looks through all the lists at once, best first. The first row is the search box.
- **Memory** saves the station to your Memories.
- The app keeps no lists of its own. Every list you see is a question to the Stations service.

![Search in Broadcasts](docs/images/broadcasts-search.png)

### Inside Bands

![Bands and Beacons, each as a list and as a map](docs/images/bands.png)

- **It answers one question: which band should I use now?** Each band shows how many stations people in Europe (or wherever you are) can hear, how many **you** can hear, and the forecast by day and by night.
- **Check bands** finds out what you can hear. The radio listens for FT8 on each band for half a minute, 6 minutes in all, and then goes back to where it was. It only receives.
- **The You column also fills in by itself** as you use the radio, from everything it has read in the last hour.
- **If others hear a band and you don't,** it says so, because the reason may be your antenna.
- **View: Map** shows how far the chosen band reaches. A filled dot is a station you hear, and a ring is one that others hear. The part of the world in daylight is a little lighter.
- **With no internet,** you still have what you hear and the forecast.
- **List: Beacons** has 18 transmitters around the world that send at fixed times. **Hear beacons** listens for each of them in turn, on five bands, and shows how strong each one is. It takes 15 minutes to try them all. **Listen to** goes with the one you've chosen from band to band.

### Inside Activity

![Activity: who's been heard nearby, and the hills and parks](docs/images/activity.png)

- **Show** starts on **Heard nearby**: only people heard by somebody on your continent, as you're more likely to hear them too. The other two are **Everyone**, and **Hills and parks**, for people out and about with a radio.
- **Listen to** tunes to the person you've chosen. The app stays open, so you can go on down the list.
- **Order** puts the newest first, or goes by frequency and follows the big knob.
- **Log** starts a contact with them in your Logbook, with everything it knows filled in.
- A green dot means they were reported in the last two minutes.
- It needs the internet, and it never tells anyone about you.

### Inside Memories

![Memories, and changing one](docs/images/memories.png)

- **Listen to** plays the memory you've chosen, and the app stays open.
- **Go to** opens the number pad, for typing in a frequency.
- **Edit** lets you rename a memory, or move it up and down the list.
- **Memory Save** keeps the frequency you're on. There's room for 100.

### Inside Logbook

![Logbook: contacts, a new contact, the sites, what you've heard, recordings and pictures](docs/images/logbook.png)

- **Contacts and Heard can each be a list or a map**, with you in the middle of the map. The second button, **View**, switches between them on both pages. Recordings and Pictures have no places to show, so they're only lists.
- **Contacts** has the newest first. The last column says how each one stands online: Waiting, Sent, Confirmed or Refused. On its map, a filled dot is confirmed and a ring isn't yet.
- **New contact** needs only a callsign. Holding APP opens it while you talk on a ham band. The time, frequency, mode and power come from the radio, and the name and place are filled in from HamQTH when you're online. HamQTH is a free callsign list, and it needs an account.
- **Heard** has every station the decoders have read, and what you added yourself. On its map, a filled dot was heard in the last hour and a ring was earlier.
- **On the web page** you can search your contacts, bring in an old log from an ADIF file, leaving out contacts you already have, and save all or part of your log to one. Anything in it that OX62 doesn't use is kept, and goes out again with the rest. So do the marks for what's been sent and confirmed.

**Logbook works with four online logbooks:**

| Site | Sends by itself | Confirmations come back | What you need |
|---|---|---|---|
| **LoTW**, the American radio society's | Yes, signed on the radio | Yes | Your LoTW certificate and password. It's free |
| **QRZ** | Yes | Yes | A key from QRZ, which needs a paid subscription |
| **eQSL** | Yes | Yes | Your eQSL login |
| **Club Log** | Yes | Yes, when the other station uses Club Log too | A token from your Club Log settings |

Every other site, including the ones for parks (POTA) and hills (SOTA), takes an ADIF file. You can save one for a single activation, or for the whole log.

- **Every site is off until you turn it on.** They're all set up in one place, behind the **Sites** button in Logbook, or on the web page.
- **All sites work the same way.** With no Wi-Fi a contact waits on the card, and goes when there is some.
- **Contacts already in your Logbook when you turn a site on** only go if you ask for them.
- **A contact is never sent twice on purpose.** If the answer gets lost, OX62 asks the site before trying again, and where a site can't be asked, it tells you.
- **A refused contact** says why, and goes again once you've corrected it. Sync now tries it again too.
- **A contact waits an hour before it's sent,** so there's time to put a mistake right. **Sync now**, behind the Sites button, doesn't wait.
- **You can turn Auto sync off** in Settings, under Connect. Then nothing is sent or fetched until you press Sync now.
- **You can edit a contact until it's been sent.** Once it's on any site it's locked on the radio, so the two can't say different things. If you find a mistake later, delete the contact and add it again with New. The sites may keep what they had: LoTW, for one, never deletes anything.
- **The radio's copy is always the main one.** Nothing a site sends back changes a contact, apart from marking it confirmed.

#### Adding by hand

Everything in the Logbook can be added by hand where that makes sense, on the radio and on the web page.

![Adding by hand on the radio](docs/images/logbook-by-hand.png)

| Page | On the radio | Also on the web page |
|---|---|---|
| **Contacts** | **New**, for now or for any earlier day | **Type in a paper log**, many contacts in one table, and **Bring in a file** |
| **Heard** | **New**, for a voice or a broadcast station you heard yourself | The same table |
| **Recordings** | **Record**, and a name and a note | Add a recording from your phone or another radio |
| **Pictures** | Hold GEN for a screenshot, and a name and a note | Add a picture, such as a photo of a paper card |

- **An older contact** uses the same form. Once you set an earlier date, the radio's own frequency, mode and power are emptied, because they say nothing about back then. If you only know the band, that's enough.
- **Paper cards.** People still post each other cards to confirm a contact. You can mark one as sent or received at any time, even once the contact is on a site.
- **What you added yourself stays.** Heard drops its oldest stations by itself when it's full, but never yours.
- **Your note is only for you.** It never goes to any site.

![Adding by hand on the web page, on a computer and on a phone](docs/images/logbook-web.png)

### What's in Settings

![The five Settings pages, and the Waterfall submenu](docs/images/settings.png)

These are six more of the submenus:

![Six submenus: Tuning knob, Tone and levels, Microphone, Spectrum, Theme and When left alone](docs/images/settings-more.png)

There are five pages with up to ten settings on each: Radio, Transmit, Display, Connect and System. Together they cover everything in stock's settings, plus the best of OpenX6X00's. The one exception is stock's remote control over Wi-Fi, covered in [Considered and left out](#16-considered-and-left-out).

- The five buttons along the bottom choose the page. Ten fit comfortably on one screen, so there's nothing to scroll.
- Settings that belong together sit in a group with a heading. The outer ring goes down the left side, then down the right.
- The outer ring chooses a setting and the inner ring changes it straight away, the same as everywhere else. Turning it flips a switch, moves a slider or steps through a list, so there's nothing to open first.
- On or off is always drawn as a switch, and a level is always drawn as a slider.
- A setting with an arrow (›) also opens a submenu when you press the knob. That keeps the detail there for anyone who wants it, and out of the way for everyone else.
- In a submenu, the first button along the bottom is **Back**, and the last is **Default**, which puts that submenu back to how it started. Where a submenu has two parts, like 2D and 3D, the buttons between them switch over.
- Changes happen straight away, so there's no Save button. Factory reset asks you first.

Anything that already has its own button or knob isn't repeated here, apart from RX only, Wi-Fi, Bluetooth, MCP and brightness, because people look for them here too.

**Radio**

| Group | Setting | What it's for | Inside |
|---|---|---|---|
| Tuning | Band buttons | Stock's HAM BAND / ALL BAND |  |
|  | Tuning knob › | How far each click goes, and going further when you turn it faster | Voice step, Morse step, digital step, AM step, airband step, FM step, FM radio step, speed-up, speed-up starts, step follows zoom |
|  | Transverter › | For a box that moves the radio to another band. The screen then shows the real frequency | On, from, to, shift, highest power. There are two, each with its own |
| Plugged in | Side socket | Headphones or speaker, to protect your ears |  |
|  | Mic buttons › | The jobs of the buttons on the hand microphone | F1, F2, F3, F1 held, F2 held, F3 held, up and down |
| Receiving | Filters › | Both edges of every preset, for the mode you're in | Default from, default to, DX from, DX to, crowded from, crowded to |
|  | AGC fine-tune › | How quickly AGC reacts and how strongly, and which speed Auto picks for each mode | Hang time, knee, slope, auto for voice, auto for Morse, auto for digital, auto for AM and FM |
|  | Noise and notch › | The parts of DFN that have no button | Blanker width, notch, notch frequency, notch width |
|  | WR12 | Xiegu's receiver up to 1 GHz. The row is only there while one is plugged in |  |
| Sound | Tone and levels › | Stock's sliders for what you hear, and every level that has no knob | **Tone:** on, and a slider each for 300, 700, 1200, 1800 and 2300 Hz. **FM tone:** the same for FM radio, at 50, 300, 1500, 5000 and 12000 Hz. **Levels:** hear yourself, your recordings, USB cable in, USB cable out, button beeps, beep volume, start-up sound, speaker |

**Transmit**

| Group | Setting | What it's for | Inside |
|---|---|---|---|
| Limits | RX only | The master switch that stops all transmitting. It's also in the row under the apps |  |
|  | TX allowed | Ham bands, or Anywhere |  |
|  | Power limits › | The most power for each job. Long transmissions heat the radio | Everything, digital modes, tuner power, tuner time |
| Frequency | Split | Listens on VFO A and transmits on VFO B, to reach busy faraway stations. A tag shows on the main screen when it's on |  |
|  | XIT | Moves only where you transmit |  |
| Voice | Press to talk | Hold to talk, or press once to start and again to stop |  |
|  | VOX › | Transmits when you speak, with no button to press | On, sensitivity, ignore speaker, stop after |
|  | Microphone › | Which one to use, its gain, and stock's tone sliders for your voice | Use, built-in gain, hand gain, tone, and a slider each for 300, 700, 1200, 1800 and 2300 Hz |
|  | Speech compression | Off, low, medium or high. Makes your voice carry further on low power |  |
| Morse | Morse key › | Everything about the key that KEY has no button for. Holding KEY opens it. The trainer lets you send without transmitting | Key type, iambic mode, dash length, swap dot and dash, learn a USB key, trainer |

**Display**

| Group | Setting | What it's for | Inside |
|---|---|---|---|
| Lights | Brightness | How bright the screen is. It's also on the double knob |  |
|  | Button lights | On, off, or only when you touch something |  |
|  | When left alone › | The Matrix rain, dimming, and the screen going dark | Matrix rain, rain after, rain speed, dim timer (starts off), dim to, dark timer (starts off), only on battery |
| Look | Theme › | Matrix, Xiegu or 1-bit. You can also pick your own colours | Theme, waterfall colours, spectrum line, spectrum fill, filter shade, text |
|  | Status bar › | What the top of the screen shows | Meter style (bars or needle), signal meter, signal peak, battery, battery time left, clock seconds |
| Signals | Waterfall › | Contrast and level adjust themselves unless you change them | **2D:** contrast, level, speed, view, moves as you tune, smooth scrolling, zoom in on Morse. **3D:** depth, tilt, height, noise floor, peaks, smooth movement, colours |
|  | Spectrum › | The graph above the waterfall | Size, smoothing, level, line width, fill, peak hold, peak hold time, grid lines |
|  | Freq. line › | Where you're tuned, and the shade for the filter | On, width, filter shade, shade |
|  | Marks › | Which names and marks show on the main screen | Station names, memories, activity, birdies, band strip, calling frequencies, Morse text |
|  | Sound view › | A picture of the sound beside the waterfall | On, shows, smoothing, level |

**Connect**

| Group | Setting | What it's for | Inside |
|---|---|---|---|
| Networks | Wi-Fi › | Joining a network, or using a plugged-in Wi-Fi adapter | On, networks, router button (WPS), hidden network, adapter, country |
|  | Hotspot › | The radio makes its own Wi-Fi. It goes off again when you restart | On, name, password, square code |
|  | Network › | The radio's name, for anyone with two, and its addresses | Radio name, whether a network cable works, Wi-Fi address, cable address, IP address, gateway, name server |
| Devices | Bluetooth › | Headphones and keyboards | On, devices, find new, headphone volume, mute the speaker, headset microphone, adapter |
|  | GPS › | Where the radio gets its position | On, position, set the clock, update grid square |
| Ways in | Web server › | Using the radio from a browser, and who you've let in | On, transmit, show the code, devices, remove all, video quality, sound quality |
|  | MCP server › | Lets Claude and others use the radio, and shows who you've approved. The volume knob switches it too | On, connections, what it did, remove all |
|  | Away from home › | Sets up the Cloudflare Tunnel, and chooses what it can reach | On, web address, tunnel key, status, web server, MCP server |
|  | SSH › | For developers | On, root access, show the password |
| Sharing | Logbook › | What goes online from your Logbook. Report stations heard sends the stations you decode to PSK Reporter, a public map of who can hear who. It includes your callsign and grid square, so it starts off | Auto sync, report stations heard |

**System**

| Group | Setting | What it's for | Inside |
|---|---|---|---|
| General | Units and keyboard › | Kilometres or miles, and how a plugged-in keyboard is laid out. The language joins them when there's a second one | Units, keyboard layout |
|  | Clock › | It sets itself, but you can also do it from a time station or by hand | Set itself, set from radio, date, time, time zone, hours, time server |
|  | Sleep timer | Switches the radio off by itself, after 15 minutes to 2 hours. Starts off, and goes back to off each time. It warns you a minute before, and any button keeps the radio on. It never switches off while you're sending |  |
| Power | Charging | On or off when it's plugged in |  |
| You | Callsign › | For your messages, your Logbook and the main screen | Callsign, ending, name |
|  | Grid square › | Sets your country, time zone and local stations | Grid square, find by town, country |
| System | Updates › | OX62, Xiegu's radio firmware and the station lists | Check for updates, OX62, go back a version, radio firmware, station lists |
|  | Backup › | Saves everything to a file, and brings it back | Save now, bring back, save to, memories, logbook, passwords |
|  | Factory reset › | Asks you first | First set-up again, settings only, everything |
|  | About › | What's inside, and how it's doing | Versions, fault reports, battery, temperature, card space, licences |

**Where stock's other settings are**

| Stock setting | Where it is in OX62 |
|---|---|
| PRE, ATT and AGC | GEN |
| TX power, RIT and spectrum span | The double knob, where span is called Zoom |
| Backlight | Brightness, on the Display page and on the double knob |
| Key type, speed, tone, tone level and QSK time | KEY, where QSK time is called Break-in. Key type is on the page that holding KEY opens |
| Noise reduction, noise blanker and notch | DFN |
| Filters 1 to 3 | DFL |
| Memory channels | The Memories app |
| Voice recordings and preset messages | MSG. Recordings of what you hear are in Playback |
| Modem, FT8 and SWR scan | The Digital modes, Morse and Antenna check apps |

## 9. The web server and other ways in

These are the only ways in from outside:

| Way in | Who for | Works away from home? |
|---|---|---|
| **Web server** | You, in the browser on any phone, tablet, laptop or desktop | Yes, if you set it up |
| **MCP** | Claude | Yes, if you set it up |
| **USB cable** | Programs on a computer | No |
| **SSH** | Developers | No |

There is no open door for other apps.

### The web server

The radio has its own web page, which opens in any browser on your network. There is nothing to install. It is one page for everything, and it lays itself out to fit whatever screen it's on.

![The web page on a laptop and on a phone](docs/images/web-page.png)

It has the same three tabs on every device. On a small screen they look like this:

![The web page's three tabs on a small screen](docs/images/web-page-phone.png)

| Tab | What it's for | Away from home? |
|---|---|---|
| **Radio** | Tune, change band, mode and filter, listen, and talk | Yes |
| **Apps** | The same apps, apart from Terminal, laid out to fit your screen | Yes |
| **Screen** | Live video of the radio's own screen, with its six front buttons | No, and it isn't shown |

- At home the address is `x6200.local`. The radio also shows its number address, as some older devices can't open names like that.
- Video only runs while the Screen tab is open, because making it is hard work for the radio.
- Sound is only sent while you've pressed Listen.
- **Hold to talk** only appears once you've turned on [transmitting from the web page](#from-the-web-page).

### Who gets in

- **Nobody, without the six-digit code shown on the radio.** You type it in once, and that device is remembered.
- Three wrong tries cancel the code, and the wait for a new one gets longer each time.
- Settings lists every device you've let in, and you can remove any of them.
- One person is in control at a time. Others can watch, and touching the radio always takes control back.

### Away from home

- This uses a Cloudflare Tunnel with your own account and your own web address. It is off until you set it up, and no address is built into OX62.
- Your address opens the same web page. You enter the code once for that address too, so do it while you're next to the radio.
- The Screen tab is home only, because Cloudflare's terms ask for a paid service to send video. The radio's own hotspot counts as home.

### With no Wi-Fi around

- The radio can make its own Wi-Fi. You turn it on in Settings, then join it with the password or by pointing a phone at a square code, and open `x6200.local`. It goes off again when you restart.
- The radio can also join your phone's hotspot, like any other Wi-Fi. That gives it internet too.

### A computer on the USB cable

It works as stock does: one cable carries the sound and the controls. Programs can transmit, because that's the main reason people plug one in. RX only and TX allowed still apply.

### SSH, for developers

It is off until you turn it on in Settings, and off again after a restart. The radio makes a new password each time and shows it on its screen. It only works on your home network.

You log in as the same ordinary user as in the Terminal app. Logging in as root needs a second switch, **Root access**, which is also off again after a restart. Root can change anything, even what protects the transmitter.

## 10. Claude and MCP

MCP is the standard way for an AI assistant like Claude to use other systems. The radio's own screens always say MCP.

| Claude can | Claude can't |
|---|---|
| Tune, and change the mode, filter and volume | Transmit, ever |
| Look at the bands and say what's active | Run Antenna check, because it transmits |
| Listen and decode everything OX62 can | Change your Logbook |
| Wait for something, like a callsign or a country, for hours | Change settings that aren't about receiving |
| Record sound and give you a link | Change or delete a Memory |
| Take a screenshot, or a recording of the screen of up to a minute | See a screen with a password or a code: it comes out blank |
| Read the fault reports, and have a new one made with the latest log | Repair anything, or change the system |
| Search all the station lists, and say what's on and when | |
| Read your Logbook, Heard list, Memories, Activity and Weather | |
| Save a new Memory, if you ask it to | |

- **You approve each connection at the radio.** On the web page, press **New connection** and name it. The radio shows a six-digit code, and typing it in gives you a key for that one connection. You can remove it in Settings.
- **MCP and the `ox62` command are built from the same code.** Each thing you can ask for, like tuning or finding a station, is written once, with its description and its limits. Neither uses the other, so the command works with MCP off.
- **Claude's key and the web page's code are separate.** Claude can only reach the MCP, and a browser can only reach the web page.
- **It uses VFO B**, puts the radio back when it's done, and stops as soon as you touch a control.
- **MCP is off on a new radio.** You turn it on and off by holding the volume knob, or from the row under the apps. The radio remembers your choice after a restart. Turning it off stops whatever Claude is doing.
- **The MCP icon** is a robot head at the top left, with Wi-Fi and the others. It has two states: lit while something is connected, and dim the rest of the time. Whether MCP itself is on or off shows in the row under the apps and in Settings, and the radio says so when you hold the volume knob.

## 11. The first time you switch on

One step at a time, and it only appears once:

![The first switch-on, step by step](docs/images/first-switch-on.png)

1. **Wi-Fi.** Press the WPS button on your router, or pick a network and type the password.
2. **Your callsign.** For your messages, your Logbook and the main screen.
3. **Your grid square.** Type it, or type your town to find it. This also sets your country, time zone and local stations.
4. **Ready.** Shows what you've set.

Every step can be skipped, and everything can be changed later in Settings. The list of towns is on the radio, so it works with no internet.

**Every word on the radio can be translated from day one.** Anything not translated yet shows in English. Version 1.0 comes in English only. Once there's a second language, choosing it becomes the first step.

## 12. Everyday care

### Battery

- It charges to full when it's plugged in, as stock does. You can turn charging off in Settings.
- At 5% it tells you to connect power.
- When it's nearly empty it gives a 30 second warning, saves everything and switches off properly.

### Clock

FT8 and some other digital modes need the clock to be right to about a second.

- **It sets itself** from the internet, then a GPS plugged into the radio, then your phone or computer when the web page is open.
- **Set from radio** is a button in Settings. The radio listens for a time station, such as RWM in Moscow or WWV in Colorado, then goes back to where you were. It is a button because it interrupts what you're hearing.
- You can also set it by hand.
- The main screen shows your local time, worked out from your grid square. The Logbook uses world time (UTC), which is the standard for contacts.

### Xiegu's radio firmware

It can be updated from Settings, next to the OX62 update. The two are always separate.

- It only happens when you press Install.
- OX62 only offers versions that have been tested with it.
- It fetches the file from Xiegu's website and checks that it's exactly the one we tested.
- The radio must be plugged in.
- If it goes wrong you can run it again, because the part of the chip that accepts updates is never wiped.
- If the radio has a version OX62 doesn't expect, it says so and offers the right one.

### When something goes wrong

- The part that crashed restarts by itself, and a small message tells you.
- A fault report is saved on the radio. You can download it from the web page, or let Claude read it through MCP.
- **For what isn't a crash,** like no sound, **Save a report** under Settings › About makes one with the latest log.
- Nothing is ever sent by itself.
- Passwords, keys, your callsign and your grid square are left out.
- Old reports are deleted, so they never fill the card.

## 13. Testing and releases

1. **A pretend radio comes first.** Someone asks for a build. GitHub builds OX62, starts it on the pretend radio and plays recorded signals into it.
2. **Pictures of the screens are saved**, so you can see how a version looks before installing it.
3. **If any check fails, it stops there** and there is nothing to release.
4. **Then a real radio.** Each version is tried on one before it's released, because a computer can't check the sound, Wi-Fi, knobs or transmitting.

## 14. To prove on a real radio

None of these has been tried on an X6200 yet. The first three matter most, because everything else sits on top of them.

| To prove | If it doesn't work |
|---|---|
| Linux 6.18 starts, with screen, sound and Wi-Fi | Go back to 6.1, which is known to run |
| U-Boot remembers and switches between the two copies, even if the power is cut during an update | Look at the startup code again |
| The graphics chip draws smoothly, about 30 times a second, with 3D on and FT8 running | Look at the results, then decide |
| PipeWire is light enough | Use PulseAudio |
| RX only really stops the microphone's talk button and the Morse key | Set the power to zero. OpenX6X00 still measured a tiny signal that way, so say so clearly |
| Live video is smooth enough | Send fewer pictures a second |
| Playback starts and stops quickly on the speaker, with no loud click, and the spectrum is still saved meanwhile | Offer it on Bluetooth and the web page only |
| Talking from a browser sounds clear, and stops at once when the connection drops | Only allow messages, Morse and digital modes from the web page |
| The WPS button works on this Wi-Fi chip | Password only |
| A Bluetooth headset's microphone works | Listening only |

## 15. Still to decide

1. **Inside each app.** The 19 apps are agreed, but the screens of some are still to be drawn.

## 16. Considered and left out

| Left out | Why |
|---|---|
| Bringing over memories or settings from OpenX6X00 or stock | OX62 starts fresh. Your contacts can still come in as an ADIF file, from any logging program |
| Rust | The decoders we want to keep are already C and C++ |
| A separate boot partition | Linux lives inside each system copy |
| A third rescue system | Taking the card out gives you Xiegu's original |
| A display server, or layers | Only one program draws the screen |
| A band-edge check, and a time limit on transmitting at the radio | Left to the operator |
| A 60 metre stop on the BAND buttons | Stock doesn't have one, and the big knob gets you there |
| An 80% charging limit | Not needed |
| JTTY, Feld Hell and ALE | Other modes do the same job, or are too specialised |
| RADE digital voice | Xiegu's firmware won't let the radio's own speaker play it |
| Internet voice apps, such as Zello, EchoLink and DMR | They don't use the radio |
| Internet radio | A phone or computer does it better |
| Winlink mail | No clear need |
| Sending contacts straight to Wavelog, World Radio League and others | The biggest sites come first. The others take the ADIF file |
| Telling you when a station comes on air | Not needed. Broadcasts already shows when it's next on |
| Speech that reads the screen out, and a large-text theme | Not in version 1.0 |
| A walkie-talkie screen, with the radio held upright | Not needed |
| Tailscale and WireGuard | A Cloudflare Tunnel does the same job, away from home |
| Listening to other people's receivers over the internet | A phone or computer does it better |
| Recording video of the screen from a button | Not in version 1.0. It keeps the processor busy and fills the card, and a screenshot is usually enough. Claude can make a short one, to help find a fault |
| Setting the clock from FT8 stations | The other ways cover it |
| Stock's remote control over Wi-Fi (WFSERVER), and others like it | The USB cable does this job, and only the web page and Claude can get in over a network |
| An open door (API) for other apps | The web page is the only one that needs it |
