# How the services fit together

For anyone working on the code. [DESIGN.md](../DESIGN.md) says what OX62 does and why; this says which program does it and how to ask.

## The four doors

Every service has a name on D-Bus, `org.ox62.NAME`, one object, `/org/ox62/NAME`, and up to four interfaces. Which one an action is on decides who can use it, and D-Bus itself enforces that.

| Door | Interface | What belongs there |
|---|---|---|
| Look | `org.ox62.Look1`: `Get(what, arguments)`, signal `Changed(what, value)` | Reading, and being told when something changes. Never a password or a key |
| Listen | `org.ox62.Listen1`: `Do(action, arguments)` | Anything about receiving, and adding a Memory |
| Change | `org.ox62.Change1`: `Do(action, arguments)` | Settings, deleting, approving, updating, reading a password |
| Send | `org.ox62.Send1`: `Do(action, arguments)` | Anything that can end in a transmission |

### Who may ask whom

Each service runs as a Linux user of its own, and may ask only what its job needs. Everyone means every service, and `ox62`: the person in the Terminal and over SSH.

| Service | Look and Listen | Change | Send |
|---|---|---|---|
| Radio | everyone | System, Display | Display, Web, Sound, Digital, Morse, Antenna, Usb |
| Settings | everyone | Display, Web, System, Radio, Digital, Morse, Scanner, Antenna, Online, Usb | nobody |
| Logbook | everyone | Display, Web, System, Digital, Morse, Online | nobody |
| Sound | everyone | Display, Web | Display, Web |
| Stations | everyone | Display, Web, Scanner | nobody |
| Digital | everyone | Display, Web | Display, Web |
| Morse | everyone | Display, Web | Display, Web |
| Scanner | everyone | Display, Web | nobody |
| Antenna | everyone | Display, Web | Display, Web |
| Activity | everyone | Display, Web | nobody |
| Online | everyone | Display, Web | nobody |
| Flights | everyone | Display, Web | nobody |
| Weather | everyone | Display, Web | nobody |
| Bands | everyone | Display, Web | nobody |
| Explore | everyone | nobody | nobody |
| Reporter | everyone | nobody | nobody |
| Display | everyone | Display, Web, System, Settings, Sound, Digital | Web |
| Web | everyone but Mcp, Stations, Online | Display | nobody |
| Mcp | everyone | Display, Web | nobody |
| Usb | everyone | nobody | nobody |
| System | everyone but Stations, Online | Display, Web, Radio | nobody |

`system/org.ox62.conf` makes D-Bus keep to this table, and `policy_test` reads it, so the two can't differ and a new service without a row here fails. `ox62-online` has the names Online, Activity, Flights, Weather, Bands, Explore and Reporter; System is root.

- **Display and Web act for the person**, so they are the only ones that may change whatever a person can. Another service only changes what is its own.
- **MCP and the person's `ox62` have no Change and no Send.** So they can't transmit or change a setting, whatever is wrong in their code or in ours. For MCP the services see to it as well: `bus.hpp` refuses it every action at those two doors. **An action on Look or Listen must never lead to a transmission, not even through another service.**
- **Stations and Online have nothing to do with System and Web.** Those know your addresses, where the GPS says you are and which devices you let in, and these two read what strangers wrote.
- **MCP hands on what it knows**, so it doesn't get to Web, and System only tells it what helps to find a fault, like `faults` and `versions`, and only when it asks. Where you are, your networks and your devices are none of its business.
- **Settings and Stations have no Listen**, because they never ask for anything about receiving.
- **A service with news puts it on Look**, and Display says it. `tell` is for the few that have something to say when nobody looks: System, Settings, Sound and Digital.

D-Bus sees who asks and which door, but not which action or which setting. Where that matters the service looks itself, with `src/common/who.hpp`:

| Service | What | Only from |
|---|---|---|
| Radio | `take_control`, `hold_control` | Web |
| | `touched` | Display |
| | `speaker` | Sound |
| | `wr12` | Display |
| | `firmware_mode` | System |
| Settings | `set` | Display and Web anything, but for Web what is marked `at_radio`; another service only what names it as `by` in `data/settings.json` |
| | `secret` | whoever `by` names, and Display when it's for somebody at the radio |
| | `set_secret` | whoever `by` names, Display, Web |
| | `keep` | each only under its own name, or one that begins with it: `digital` for `ox62-digital`, `display.logbook` for `ox62-display` |
| | `place` | Radio |
| | `memory_change`, `memory_delete`, `memory_move` | Display, Web |
| | `reset`, `export`, `import` | System |
| Logbook | `contact_add` | Display, Web, Digital, Morse |
| | `contact_change` | Display, Web; another service only for a contact it has added itself since the Logbook started |
| | `heard_add` | Digital, Morse |
| | `heard_clear` | Web |
| | `upload_done`, `confirmed` | Online |
| | `export`, `import` | System |
| | everything else on Change | Display, Web |
| Stations | `spots` | Online |
| Sound | `watch_record`, `watch_record_stop`, `watch_keep` | Scanner |
| | `recording_change`, `recording_delete`, `recording_add` | Display, Web |
| Display | `press`, `turn`, `type` | Web |
| | `picture_delete`, `picture_change` | Display (its own Logbook asks here, as it does at the other services with pictures), Web |
| | `code` | Web, System |
| System | on Look `network`, `wifi_networks`, `bluetooth`, `clock`, `gps`, `backups`, and on Listen `wifi_scan` | everyone but MCP |
| | everything on Change but `switch_off` | Display, Web |
| | `ssh`, `ssh_root`, `ssh_show`, `firmware_install`, `factory_reset`, `hotspot_show`, and `bluetooth_pair` with a keyboard | Display |

What a page does through Display counts as the page's. While Display works on a press or a turn that Web asked for, it adds `user: "ox62-web"` to what it asks on Change, and Settings and System then refuse the same as when Web asks (`from_web`). So nobody can press their way to what is only for whoever is at the radio.

System itself is root, which can read and write every file. A check on it in our own code would protect nothing, so `only_from` lets it pass; D-Bus does keep it from Send.

- Arguments and answers are JSON, at most 50 levels deep. Fields are lower case with underscores and end in their unit: `hz`, `dbm`, `db`, `watts`, `percent`, `ms`, `s`. Times are seconds since 1970 in UTC, named `time`. Modes are `lsb usb lsb-d usb-d cw cw-r am sam fm wfm`.
- A refusal is a `Refused` with one plain sentence, because it may be shown to a person as it is.
- For something big, like a list, `Changed` leaves the value out and whoever follows it asks again.
- `src/common/bus.hpp` does all of this. Nothing else in OX62 talks to D-Bus directly, apart from the System service, which also talks to NetworkManager, BlueZ, RAUC and systemd.

## What doesn't go over D-Bus

- **The spectrum**: Radio writes each line to `/run/ox62/spectrum` (`src/common/ring.hpp`), in dBm, already corrected for PRE, ATT, RF gain and zoom.
- **Sound**: PipeWire. `ox62.radio` is what the receiver hears after the filter and before the volume, 48 kHz mono. `ox62.speaker` plays to the person. `ox62.send` goes on the air, and is only heard there while Radio is sending for someone. Whoever may open PipeWire hears all of it, so only those that send or play sound are let in.
- **The Screen tab's video**: Display gives it to the Web server through the socket `/run/ox62/video`, and to nobody else, because passwords are on the screen at times. systemd opens that socket and hands it over (`LISTEN_FDS`, name `video`).
- **The command line**: Display makes both ends of a terminal and sends one over `/run/ox62/terminal`, which only Display can open. systemd starts `terminal@.service` for it, a shell as the user `ox62` (`src/terminal`).
- **Visitors**: systemd opens the ports of Web and MCP and the tunnel's two sockets in the same way, with the names `home` and `away`. So these two have no network, and what comes in at `away` is from away.
- **Files one service writes and another reads.** Who writes in which folder is in `system/ox62.tmpfiles`, and who reads it in `system/limits_test.sh`. Two services write in one folder only for Watch: Scanner makes `/data/ox62/watch/ID` and throws it away, and Sound records in it.

## Settings

Everything a person can set lives in the Settings service, under a name like `radio.agc`. `data/settings.json` lists every one with its kind, range, start value, words and place in the menus. Display and the web page draw their Settings pages from that file.

- To change one, ask Settings. The service whose job it is follows it. Nothing else keeps its own copy on the card.
- Settings tells everyone at once and writes to the card a second later, so a knob turned quickly is one write. RX only, TX allowed and the web page's Transmit are written before it answers, so that a crash can't undo them.
- Where you're tuned isn't a setting. Radio owns it and has Settings keep it.
- Passwords and keys are never on Look. They are read through the Change door.

`src/common/settings.hpp` is the shared way to follow them.

### What an entry in settings.json says

| Field | Meaning |
|---|---|
| `page`, `group`, `tab` | Where it is. One without a page belongs to a button or knob |
| `name`, `label`, `help` | What it's called here, on the screen, and its line of help |
| `same` | Shows another setting's row again, like "On" inside a submenu. It has no value of its own |
| `kind` | `switch`, `slider`, `list`, `text`, `action`, `info` or `submenu` |
| `start` | Its value to begin with, and after a reset |
| `min`, `max`, `step`, `unit`, `middle` | For a slider. For a text the shortest and longest. `middle`: drawn from the middle |
| `entry` | "frequency" for a text that is a number of Hz, typed on the number pad. "number" for one that is typed there as well |
| `points`, `form` | On the number pad: the signs that Point types, one after the other ("..." for an address), or a form whose signs come by themselves ("0000-00-00" for a date) |
| `letters` | How the keyboard begins: "callsign", "capitals" or "name". Without it, with small letters |
| `show_as` | "s" for milliseconds shown as seconds, "MHz" for Hz shown as MHz |
| `words` | Words for some values, like 0 for "Off" |
| `swatch` | The colour of the theme that this one takes the place of. Its row shows it |
| `choices`, `more` | What a list has, and which service has more of them, which have to be like `pattern`. `short`: what a choice is called in the words of another row |
| `pattern`, `case` | What a text may look like (a POSIX extended regular expression), after it is put in capitals or small letters |
| `below` | Has to stay a step below that other setting |
| `modes`, `needs` | When it is shown, or can be used, and the sentence when it can't |
| `hidden_until` | What isn't built yet: its row isn't on the screen, nor what is inside it. Its value is kept all the same. When it's built, take this out |
| `inside` | What a press opens |
| `shows` | What the row itself says, with the words of other settings in it: "{me.call}". "{radio.speed_up?}" is "on" or "off" |
| `soonest` | It says the one of these that comes first: `after` is a setting in minutes, 0 for never, `when` a switch it needs, and `shows` its words |
| `changed`, `changed_by` | What it says while everything inside is as it started, and otherwise. `changed_by`: only these count |
| `counts` | What it says when every switch inside is on, and when none is. Otherwise "4 of 6" |
| `look` | What to ask a service for its words. With `needs` it is what shows while it can't be changed. A switch whose service has its value names the `field` it is in, and `words` when that service also says what matters about it now |
| `do`, `opens` | What an action or switch asks of which service, or the screen it opens. A switch or text with `do` isn't kept here: that service has its value |
| `button` | The word for an action on a button: "Start" |
| `ask` | The question first: its title ends at the "?", and the rest are its words. `deletes`: what follows can't be undone. `hold`: the word on a button that has to be held for 3 seconds |
| `secret` | Kept apart, and never shown unasked |
| `kept` | false: back to its start after switching off, but not when only Settings has to start again |
| `at_radio` | true: can't be changed from the web page. "off": only not switched off. false: may be, and somebody has thought about it. A test wants one of them for whatever has to do with sending or with who gets in |
| `no_default` | Its submenu has no Default button |
| `receive` | MCP may change it while it borrows the radio |
| `owner` | The service that acts on it |
| `by` | The Linux users that may change it besides Display and the web page, like `ox62-usb`. For a `secret`: the ones that may read it |

## Who is in charge of the radio

Radio decides this in one place, so every other service only has to ask.

- **The person** is whoever is in control: at the radio, or one web page. `take_control` moves it. Any real button, knob, key or microphone press brings it back to the radio at once.
- **Borrowing.** An app or MCP that needs its own frequency, mode or filter calls `borrow`. While it lasts, what it changes is laid over the person's own settings. When it ends, however it ends, the radio is back as the person had it, with anything they changed meanwhile. It ends when the borrower says so, when its program ends, or, for MCP, as soon as a person touches anything.
- **Sending** is a lease too. It ends when the sender says so, when its program ends, when its `hold_ms` (a second at most) passes without a `hold`, when `at_most_s` is up, when RX only comes on, and when the radio chip stops answering.

- **MCP and a person's work.** An action on Listen that would move something armed (Call CQ, the beacon), or change what a person hears or has open, is refused when MCP asks. `not_from_mcp` in `src/common/who.hpp` says so for every service. When the person changes mode, band or frequency, what was armed ends.

## The services

| Program | Names on D-Bus | Linux user | What it does | Gives way |
|---|---|---|---|---|
| `ox62-radio` | Radio | `ox62-radio` | The only one that talks to the radio chip | -900 |
| `ox62-settings` | Settings, Logbook | `ox62-settings` | Settings, Memories, Contacts, Heard | -800 |
| `ox62-sound` | Sound | `ox62-sound` | Recordings, messages, beeps, what plays where | -800 |
| `ox62-stations` | Stations | `ox62-stations` | Every list of names, and the best match for a frequency | 300 |
| `ox62-digital` | Digital | `ox62-digital` | Every decoder but Morse, and sending in those modes | 500 |
| `ox62-morse` | Morse | `ox62-morse` | Reading, sending and practising Morse | 500 |
| `ox62-scanner` | Scanner | `ox62-scanner` | Scanning | 300 |
| `ox62-antenna` | Antenna | `ox62-antenna` | Antenna check | 300 |
| `ox62-online` | Online, Activity, Flights, Weather, Bands, Explore, Reporter | `ox62-online` | What comes from the internet, and the beacons | 500 |
| `ox62-display` | Display | `ox62-display` | The screen, buttons and knobs | -700 |
| `ox62-web` | Web | `ox62-web` | The web page | 700 |
| `ox62-mcp` | Mcp | `ox62-mcp` | MCP | 800 |
| `ox62-usb` | Usb | `ox62-usb` | Programs on a computer, over the USB cable | 300 |
| `ox62-system` | System | `root` | Updates, network, Bluetooth, clock, backup, switching off | -600 |

When memory runs out, Linux stops the one with the highest number in the last column first (`OOMScoreAdjust` in its unit), and systemd starts it again. Before all of them go what you run in the Terminal or over SSH (1000) and the tunnel (900). `units_test` compares the units with this table.

Each is one single-threaded loop (`src/common/loop.hpp`). Work that takes long, like decoding, runs in a thread of its own and hands its result back with `post()`.

### Radio

**Look**

| What | Value |
|---|---|
| `state` | `vfo` ("A"), `vfos` {"A": {`hz`, `mode`}, "B": …}, `hz`, `mode`, `band` ("20m", "airband", "fm" or empty), `bands_part` ("cw", "dig", "phone", "beacon", "broadcast", "fm", "airband" or empty), `step_hz`, `low_hz`, `high_hz` (the filter), `preset` (1 to 3, 0 when changed by hand), `rit_hz`, `xit_hz`, `split`, `locked`, `muted`, `span_hz`, `can_send` (null, or the sentence that says why not), `sending` (null, or {`id`, `why`, `by`, `name`, `since`}; `id` is null when somebody uses the hand microphone or the key, which the chip does by itself), `borrowed` (null, or {`by`, `why`}), `control` {`who`: "radio" or "web", `name`}, `send_hz` (where it sends, with split, XIT and `shift_hz`), `mic_on_dial` (the hand microphone, VOX and the key send on the dial and not on `send_hz`, as the chip reaches only 1,500 Hz), `on_air`, `tone_only` (the key makes its tone and sends nothing), `lowered` (a bad antenna, so there is less power), `speaker`, `warning` (null, or a sentence about what a person has to do or know now: "The Morse key is held down. Check its plug."), `hears_mic` (the hand microphone arrives at `ox62.radio` now, as the chip has done what `speaker` "mic" asked), `wr12` (the dial is where only a WR12 hears, for the tag) |
| `power_button` | `presses`: how often the power button was pressed shortly since Radio began. Display makes the screen dark with it, and bright again |
| `meter` | `n` (counts), `hz`, `dbm`, `peak_dbm`, `squelched`; while sending `watts`, `swr`. What isn't known is null. About 10 a second |
| `power` | `percent`, `volts`, `plugged_in`, `charging`, `too_warm` (over 45 °C, so it isn't charged until it's 42 °C), `minutes_left` (null when not known), `steady` (false until it can be trusted), `weak_charger`, `switching_off_in_s` (null, or how long the empty battery still lasts) |
| `chip` | `firmware`, `expected` (true or false), `answering`, `gone` (it hasn't answered for a minute, and never while `unfinished`), `updating`, `unfinished` (its firmware isn't all there, so nobody may be told to switch off) |
| `atu` | `tuning`, `swr`, `result` (null, "matched", "no_match", "did_not_start") |
| `bands` | Every stop on the BAND buttons and the ham bands' edges and parts: `bands` [{`name`, `key`, `from_hz`, `to_hz`, `kind`, `ham_button`, `all_button`}, …], `parts` [{`from_hz`, `to_hz`, `use`}, …], `may_send` [{`from_hz`, `to_hz`}, …], `tunes` [{`from_hz`, `to_hz`}, …], where the dial goes, a transverter's range too. With a WR12 there is more in `bands` and `tunes`, and never in `may_send` |
| `wr12` | `shown` (one is plugged in, or was pulled out while it listened), `on`, `question` (null, "is_it_one" or "is_it_out": what Display has to ask), `words` for its row in Settings, `news` (null, or {`number`, `text`, `good`}: Display says each new one), `others` (ports with a WR12's USB id that a person said are something else, which a GPS may have) |
| `stopped` | The last transmission that had to end early: `id`, `name`, `why` (a sentence) |
| `morse` | null, or `text` and `sent`, the part of it that is out |
| `mic_key` | `key` ("f1", "volume_up", …, or empty), `band` (the one printed on it, "40m", or empty), `down`: the hand microphone's keys. Display acts on them |

**Listen**

| Action | Arguments | |
|---|---|---|
| `tune` | `hz`, and if wanted `mode`, `vfo` | Without a mode, the usual one when crossing into a different part. With the other `vfo`, that one changes and you go on listening here |
| `nudge` | `clicks`, `fast` | The big knob: whole steps, landing on a multiple of the step |
| `rit` | `hz` | Forgotten when you tune somewhere else |
| `step` | `by` (1 or -1) | The FST button |
| `lock` | `on` | Not for MCP. It locks the knobs and buttons, not the web page |
| `mute` | `on` | Not for MCP |
| `mode` | `mode` | |
| `band` | `by` (1 or -1) or `name` | Where you last were on it |
| `vfo` | `use` ("A", "B", "other") or `copy` true | |
| `filter` | `preset`, or `low_hz` and `high_hz` | |
| `receive` | any of the receiving settings, by name: `radio.agc`, `radio.nr`, … | Only while borrowing. Everyone else changes the setting. `morse.wpm` too with `no_sending`, for the key's tone in a lesson |
| `borrow` | `why`, `vfo` ("B" to work there), `speaker` (false for quiet), `touch` ("end" or "share"), `no_sending` | One at a time: an app goes before MCP, and nobody before an app. MCP's is always `touch` "end" and `no_sending`. Not while somebody else sends |
| `give_back` | `stay` true to leave the frequency and mode where they are, `alone` true when nobody closed the app | |
| `take_control` | `name`, empty to give it back, and `hold_ms` | From the Web server only. It lasts 0.9 s, or `hold_ms` up to 3,000 |
| `hold_control` | `hold_ms`, and if wanted `name` | From the Web server only: the page is still there. Refused when it has lost control meanwhile, and it never takes it back |
| `touched` | | From Display: a person is at the radio |
| `speaker` | `plays` ("receiver", "linux", "mic" or "nothing") | From Sound only, and why is under [Sound](#sound). `state` has it as `speaker` |

**Change**: `firmware_mode {on}` lets go of the chip so System can update its firmware. When System is gone, Radio takes it back. `wr12 {on}`, from Display only: true is "it's a WR12, in the antenna line", false is "it's something else", or "it's out of the line" when that was the question. Switching it off takes effect when the WR12 has said that it let go of the antenna.

**Send**

| Action | Arguments | |
|---|---|---|
| `start` | `why` ("talk", "message", "digital", "antenna", "usb"), `sound` ("mic", "linux" or "usb"), and if wanted `name`, `hold_ms`, `at_most_s`, `watts`, `shift_hz` | Answers {`id`} |
| `hold`, `stop` | `id`, and for `hold` if wanted `shift_hz` | Only for whoever began it |
| `morse` | `text`, and if wanted `wpm`, `name`, `hold_ms` | Keys the text itself, as the timing can't go over D-Bus. It needs `hold` like any other. `morse` on Look says how far it is. Answers {`id`} |
| `morse_stop` | | |
| `tune_atu` | | Refused with a transverter: the tuner sends with the chip's own power. 20 seconds at most, and it needs no `hold`. A tuner that doesn't stop then is ended by starting the radio chip again. Answers {`id`} |

`shift_hz` moves what is sent away from the dial, and can change with `hold`: Digital keeps its sound near 1,325 Hz with it. Band edges and TX allowed are checked where the signal really is. `sound` "usb" is the cable's sound, and is refused outside the -D modes, where the chip would open the room's microphone instead.

- **`start` answers before it's on the air.** What goes wrong later is in `stopped`, and is what `hold` is refused with. While Radio waits for the speaker's wire or the chip, `on_air` is still false.
- **`sound` "mic"** is only for Display, as it opens the microphone in the room. Linux's sound can't be sent in the Morse modes.
- **`user` and `name`** go with every action on Send that a service does for somebody else: `user` is the Linux user that asked, `name` the device on the web page. Whoever has a `name` has to follow the web page's rules: `web.transmit` is on, that device is in control, 3 minutes at most, and it ends when a person touches the radio. When the page isn't in control any more, what it had sent ends too.
- **Every transmission needs `hold`**, or it ends after `hold_ms`: 1,000 when nobody says, 100 to 1,000 when somebody does, and 900 at most for what the Web server starts. So call it about every 300 ms, from the same loop that does the work: a program that hangs is then off the air within a second.
- **A carrier**, for Antenna check, is `start {why: "antenna", sound: "linux"}` in FM with nothing played. It is 1 watt unless `watts` says otherwise.
- **After an app with `no_sending` crashes**, like Practice, or ends with `alone`, Radio refuses to send until somebody presses a button. The key was only a tone a moment ago, and the hand on it doesn't know that this has changed. `/run/ox62/practice` is there meanwhile, so that it's the same when Radio itself crashes.
- **`can_send` and `start` say no for a few seconds** after RX only or TX allowed changed, while the chip's own list of bands follows. The chip takes that only 3 seconds after a transmission, or after a moment in which nothing came from it. Until then the hand microphone and the Morse key still put the radio on the air, with its power at 0, which isn't quite nothing.
- **What is on the air stays on its band.** `tune`, `band` and `vfo` to another one are refused meanwhile. When split comes on, or an app ends, and that would take it more than 10 kHz away, Radio ends it. The hand microphone can't be ended, so it has no power until it's let go. It hasn't either while an app with `touch` "end" has the radio, as its button only ends that one, and when it or the key was held down before an app with `no_sending` or the trainer ended.

- **Relays move with nothing on the air**: a change of `radio.pre`, `radio.att` or `radio.atu` meanwhile waits until 0.3 s after it.

In a radio whose chip isn't an X6200's nothing is sent: an X6100 looks much the same. Radio itself checks RX only, TX allowed, the power limits, the WR12 and the antenna protection: with SWR over 2 it halves the power again and again, down to 0.5 watts, and when it's still 3 or more after 2 seconds of that, it ends the transmission. When the transmitter is too hot, whatever sends by itself ends and can't begin again, and so does whatever comes from the web page. Whoever talks or keys at the radio is told, and goes on with 2.5 watts. That lasts until the chip has said nothing of it for 30 seconds, so nothing goes on and off. The log has one line for each transmission: when, how long, where, in which mode, how much power, SWR and who asked, never what was sent.

**The WR12** sits in the antenna line and must never be sent into (`src/radio/wr12.hpp`, [wr12.md](apps/wr12.md)). It is only told what may take it out of its bypass once the chip has read back that all its bands are shut, and the chip only gets them back after the WR12 said OK to going into its bypass, plus 50 ms for its relay. Until then the chip also stays on 5.06 MHz, which is outside its factory's bands: when Radio stands still for more than a second the chip opens those again. As long as nobody knows, nothing is sent. `/run/ox62/wr12-out` is there for as long as it may be out, for `ox62-radio --key-up` and the next start after a crash.

### Settings

| Door | What |
|---|---|
| Look | `settings` (all of them; `Changed` carries only the ones that changed), `secrets` {name: whether it is set}, `memories` [{`id`, `hz`, `mode`, `name`}, …] in the person's order, `place` (what Radio last handed over with `place`, as it was; {} the first time), `kept {name}` (what a service handed over with `keep`, or null) |
| Listen | `memory_add {hz, mode, name}` answers {`id`, `name`}. Without a name it is called "14.285 USB". There can be 100 |
| Change | `set {name: value, …}` (all or none), `reset {prefix}` ("" for everything, passwords too), `secret {name}`, `set_secret {name, value}` ("" takes it away), `keep {name, value}`, `place {…}` (from Radio only), `memory_change {id, …}`, `memory_delete {id}`, `memory_move {id, to}` (1 is the top) |
| | `export {memories, passwords}` and `import {at_radio}`: see Backup below |

- `keep` is for what an app remembers for good and nobody finds in the menus, like the Logbook's chosen list. One name for each Linux user, so Online, Activity, Flights, Weather, Bands, Explore and Reporter share `online`, and as many more as it likes that begin with it and a dot. At most 256 KB each, and only that user's programs know what's in it.
- `reset` takes every name that begins like that, so a Default button doesn't use it: it sends the start values of what it shows with one `set`.
- Settings marked `at_radio` are refused when the Web server asks: "Change this at the radio."
- RX only that is on stays on, whatever brings older settings back: a backup, yesterday's copy after some damage, or going back a version. Only somebody at the radio switches it off.
- Another service than Display and Web may only `set` the settings that name it in `by`, and `keep` only under its own name.
- A password is given only to the service it is for (`by`), and to Display for whoever is at the radio, with `secret`. It's never in Look, `Changed` or the log. Follow `secrets` to hear that one may have changed.

### Logbook

| Door | What |
|---|---|
| Look | `contacts` answers {`total`, `offset`, `contacts`}, `contact {id}` (null once it's gone), `summary {by}` [{`name`, `contacts`, `calls`, `last`}, …] with `by` band, mode, country, my_reference, day, month or year, `bands {list}` ("contacts" or "heard"), `worked {calls: [{call, country}], band, mode}` answers {CALL: {`times`, `last`, `here` (on that band and mode), `last_here` (when that was last, UTC seconds, or null: "contacted today on this band and mode"), `new_country`}} |
| | `heard` answers {`total`, `offset`, `heard`}, `heard_map` (only the ones with a place) |
| | `contacts_map`: one row for each station with a place, about its newest contact, like a row of `heard_map` but with `id`, `rst_sent`, `rst_rcvd`, `sites`, `times` and `confirmed` (any contact with it, by any site) in place of `strength` and `first` |
| | `sites` [{`site`, `sent`, `waiting`, `confirmed`, `older` (never on their way to it)}, …], and `uploads {site, limit, after, now}`: the contacts that Online sends to that site next, whole. None while the site is off or before a contact's `send_after`. With `logbook.auto_sync` off only with `now`, which also gives the refused ones. Each also says `state`, `told` (when that was) and `reason`. With `state: "unknown"` it's those that were on their way and never answered |
| Listen | `heard_add [{call, grid, hz, mode, dbm or snr, time}, …]`, at most 1,000 at once, from Digital and Morse only. Answers how many of them could be used |
| Change | `contact_add` answers {`id`}, `contact_change {id, …}`, `contact_delete {id}`, `contacts_add {contacts, only_check}` |
| | `heard_write {entries, only_check}`, `heard_change {id, …}`, `heard_delete {id}`, `heard_clear {only_count}` answers {`deleted`, `stay`} |
| | `send_older {site}` answers {`contacts`}, `upload_done {site, contacts: [{id, state, reason, date}]}` answers those that are "sending" now, whole. `confirmed {site, contacts: [{call, band, mode, submode, qso_date, time_on, date}]}` answers how many of them are in the log |
| | `export_adif {from}` answers {`name`, `text`, `contacts` (all of them), `next`}, `import_adif {text or base64, from, more, only_count}` answers {`added`, `already`, `heard`, `unreadable`, `next`} and with `only_count` adds nothing yet, `export`, `import` answers {`added`} |

- `contacts`, `contacts_map`, `summary`, `export_adif`, `heard` and `heard_map` all take any of `search`, `band`, `mode`, `country`, `since` and `until`, and the first four `my_reference`, for one activation. The two of Heard take `source` too. The two lists also take `limit` (100, at most 1,000) and `offset`, or `around {id}` for the part that has this one.
- **A contact has ADIF's own fields** (3.1.8), in small letters and all of them text: `call`, `qso_date`, `time_on`, `qso_date_off`, `time_off`, `band`, `freq` (MHz), `mode`, `submode`, `rst_sent`, `rst_rcvd`, `tx_pwr`, `name`, `qth`, `gridsquare`, `comment`, `notes`, `country`, `dxcc`, `stx`, `stx_string`, `srx`, `srx_string`, `sota_ref`, `pota_ref`, `wwff_ref`, `iota`, `sig`, `sig_info`, the last six again with `my_` before them, `station_callsign`, `my_gridsquare`, the paper card: `qsl_sent`, `qslsdate`, `qsl_rcvd`, `qslrdate`, and how it stands online: `lotw_qsl_sent`, `lotw_qslsdate`, `lotw_qsl_rcvd`, `lotw_qslrdate`, the same four with `eqsl_`, `qrzcom_qso_upload_status`, `qrzcom_qso_upload_date`, `qrzcom_qso_download_status`, `qrzcom_qso_download_date`, `clublog_qso_upload_status`, `clublog_qso_upload_date` and `app_ox62_clublog_match_date`.
- **For the screens** an answer also has `id`, `at` (when it began, UTC seconds), `hz` (0 when only the band is known), `mode_name` ("USB", "FT4", "Olivia 8/250"), `reference` and `my_reference` with `kind` and `my_kind` ("hill", "park" and so on), `flag` and `km`. `country` is by Stations' name for it when there is one. The reports have the contest's number behind them: "59 001".
- `sites` says how it stands with each site it has anything to do with: [{`site` ("lotw", "qrz", "eqsl" or "clublog"), `state` ("waiting", "sending", "sent", "refused", "unknown" or "confirmed"), `at`, `reason`}, …]. `send_after` is when it may go: 0 for one from a file, null while it's `open`.
- **To save one,** `call`, a time, a frequency or band and a mode have to be there. Say it the way you know it: `at`, `at_off` and `hz` for the fields in UTC and MHz, `freq` as a person writes it ("14.285", "7074", "20m"), any name of a mode, and `reference` or `my_reference` for the six fields of a place. `tx_pwr` may be a number. `station_callsign` and `my_gridsquare` come from the settings, and `my_reference` from the last 6 hours, unless you say them: "" for none. `filled` names those of `name`, `qth` and `gridsquare` that nobody typed: they go again when the callsign is changed. Digital and Morse can save one with `open: true` while they still talk. It goes to no site until a `contact_change` with `open: false`.
- **Saved already:** the same callsign, band and mode in the same minute is refused, as somebody pressed or typed it twice. Digital and Morse know when a new contact begins, also ten seconds after the goodbye, so for them only the same second is.
- **A new contact waits an hour** before it goes to the sites that are on, and again after each change. One from a file or from before a site was on only goes with `send_older`. Once it's on a site, or on its way, `contact_change` refuses everything but the four of the paper card, and `contact_delete` only deletes it here. How it stands online can't be set with these doors, only read from a log that is brought in.
- **Sending:** Online says `upload_done` with `state` "sending" before it asks the site, and sends the contact as it's answered then. After that "sent", "refused" with the site's `reason`, "unknown" when no answer came, "waiting" to try it again later, or "confirmed", with ADIF's `date`.
- **Several at once:** `contacts_add` and `heard_write` take 500 at most, and answer for each of them {`id`, `country` (where it's known at once)}, or {`why`, `already`} when it isn't saved: `why` is the sentence for a person and `already` the `id` of the one that is there. `only_check` saves nothing, and leaves out `id`.
- **Confirmed** is the contact with the same callsign and band within 15 minutes. Where there are two, the mode decides. A site's own general words for a mode, like "DATA", fit any that it could be.
- Whatever else was in a log that was brought in is kept, and goes out again with `export_adif`.
- **A log of any size goes in parts.** `export_adif` gives 1,000 contacts at once, and fewer when their notes are long: put the texts behind each other, and ask again with `from` as `next` was, until that is null. `import_adif` takes up to 4 MB at once. For more, cut the file anywhere, into parts of 64 KB to 4 MB (the last may be shorter), and say with each `from`, where it begins in the file, and `more`, how many bytes come after it. The answer counts everything so far, and `next` is where the next part has to begin, which can be a little before the end of this one. It's null at the end. With `base64` in place of `text` a part may end in the middle of a letter. What is in a part is saved when its answer comes, and a second try of the same file finds those saved already.
- A row of Heard is `id`, `source` ("you", "digital" or "morse"), `call`, `band`, `mode`, `hz` (0 when only the band is known), `grid`, `strength` ("-14 dB", "S7"), `signal` (as it was written down), `name`, `note`, `first`, `last`, `times`, `country`, `flag`, `km`, `lat`, `lon`, `placed` ("grid", "country" or empty) and `contacted` (on that band and in that mode).
- What the radio read is one row for each station, band and mode. The newest 10,000 stay, and `heard_clear` deletes them. Only their `call`, `name` and `note` can be changed. What a person wrote down is a row for each time, and stays, like any row with a name, a note or a corrected callsign. It's written like a contact, with `call` (a station's name does too), `signal`, `grid`, `name` and `note`.
- Countries come from Stations' `country_of` a moment later, for a station's name from its `station {name}`, and the lists change again.

**Backup.** System asks each of the two for its part. `export` leaves `settings.db` or `logbook.db` in `/data/ox62/backup` and answers {`file`}; System packs it and deletes it. For `import`, System puts the same file there, belonging to `ox62-settings`, and Settings deletes it afterwards, also when it was refused. Settings and Memories become those in the file, contacts and Heard are added. Memories and passwords that aren't in the file stay as they are. `at_radio` is true when the person did this at the radio; otherwise what may only be changed there stays too. A bad file is refused before anything changes.

**Damaged files.** Settings copies both files once a day, to `settings.db.yesterday` and `logbook.db.yesterday`, and falls back on them. What was damaged stays as `.broken`. A factory reset has to delete all of `settings.db*` and `logbook.db*`.

### Stations

It only knows lists: nothing here receives or sends, and there is no Send door.

| Door | What |
|---|---|
| Look | `here` (the name of what the radio is tuned to, null until Radio has said where that is), `name {hz, kinds}` (or up to 200 `hz` at once: the answers in the same order), `names {from, to, kinds, max}` for the waterfall [{`hz`, `name`, `kind`}, …], at most 100, the more important ones when there are more |
| | `find {…}`, `station {id}` (or `name`): see below |
| | One for each screen of Broadcasts: `local {part, on_air}`, `global {part, on_air, country, search, from, max}`, `countries {part, on_air}`, `special {view, kind}`, `aircraft {area}` |
| | `volmet` (weather for aircraft, nearest first), `activity {band, kind, max}`, `birdies` {`searched` (UTC seconds, null when nobody ever did), `list` [{`hz`, `band`, `dbm` (null for one that wasn't measured)}, …]} |
| | `cb {plan}` {`plan`, `name`, `own` (it's this country's), `channels` [{`n`, `hz`, `mode`, `modes` (those allowed there), `used_for`}, …]}, without `plan` this country's, and `cb_plans` [{`plan`, `name`, `own`}, …] |
| | `place` {`grid`, `lat`, `lon`, `cc`, `country`, `zone`, `region` (ITU, 1 to 3), `town` and `area` (the nearest), `sure`} |
| | `find_town {text, max}` [{`name`, `area`, `cc`, `country`, `grid`, `zone`}, …], at most 20, from two letters on. `country_of {calls}`, up to 100, [{`call`, `prefix`, `name`, `iso`, `continent`, `cq`, `itu`, `lat`, `lon`}, …], and only {`call`, `name`: ""} for one it doesn't know |
| | `lists` {`made_time`, `season` ("b26"), `season_over`, `from` ("system", "download" or "none"), `local_here` (local stations are known for this country), `updating`, `percent`, `message`, `failed`} |
| Listen | `spots [{…}]` (from Activity) |
| Change | `update_lists`, `add_birdies {birdies: [{hz, dbm}, …], instead}` (`instead`: these are all of them now), `remove_birdie {hz}`, `clear_birdies` |

- **A name** (`here`, `name`) is {`name`, `kind`, `detail`, `mode`, `hz` (where the list has it, which can be a little beside the dial)}. `kind` is `memory local volmet broadcast special utility aircraft activity birdie cb digital calling`, in about that order of who wins, or `band` when nobody is known there: then `name` is "20m", "Medium wave" or "FM", or empty outside every band, and `hz` is null.
- **A frequency** (in `freqs`) is {`hz`, `mode`, `on`, `next` (UTC seconds, null when it's on or never comes back)}, and for broadcasts, special and utility stations also `start` and `stop` (minutes of the day in UTC, 1440 = midnight), `days` ("Mo-Fr", "1st Sa", empty = every day), `lang`, `target` (both as words), `site` and `site_iso` (the sender, when it isn't in the station's own country), `digital` (DRM: it can't be heard as AM), `sure` (false: it has no fixed times) and `slots` ("05 35", minutes past the hour). `best` is an index into `freqs`: the one to show and to try first.
- `global` answers {`total`, `from`, `stations`} with rows like those of `find`. `part` is "all", "mw" or "sw", in `local` "all", "fm" or "am". `countries` answers {`stations`, `countries` [{`itu`, `iso`, `name`, `stations`, `on`}, …]}: `itu` is what `country` takes. Some have no `iso`: at sea, or clandestine.
- `local` answers {`grid`, `has_list`, `part_time` (some of these are off part of the day), `stations` [{`hz`, `name`, `mode`, `bars` (1 to 4), `on`, `hours` ("", "day" or "night")}, …]}, strongest first, FM before AM.
- `special` answers {`stations` [{`id`, `when` ("on", "next", "all_day" or "no_times"), `start`, `stop` (UTC seconds), `kind`, `name`, `iso`, `country`, `text`, `best`, `freqs`}, …]} in the order of the guide. With `view` "kinds" it answers, for each kind that has any stations, {`kinds` [{`kind` ("numbers", "military", "marker", "jammer", "time" or "other"), `stations`, `on`}, …]}, and with `view` "kinds" and a `kind` that kind's stations.
- `aircraft` answers {`area`, `families` [{`code`, `name`, `short`, `kind`, `here` (it belongs to your part of the world), `freqs` [{`hz`, `on` (who is on air there now, or empty)}, …]}, …]}. `area` is "europe", "africa", "americas", "asia", "airlines" or "all"; without it, your own.
- `volmet` answers [{`id`, `name` ("Shannon"), `iso`, `country`, `best`, `freqs`}, …]. Here `next` is 0 while its turn is now.
- `spots` takes [{`call`, `hz`, `mode` ("cw", "lsb", "usb", "am", "fm" or "digital"), `kind`, `reference`, `place`, `note`, `by`, `time`, `over` (true: it has stopped)}, …]. They are kept for an hour. Anyone can write such a report, so what makes no sense is left out.
- **Changed:** `here`, `place` and `lists` with their value. `local`, `countries`, `global`, `special`, `aircraft` and `volmet` without one, on every minute, when the place changes and after an update; `activity` and `birdies` without one when they change.
- `update_lists` answers at once, with `lists`, which then says how it goes: `percent`, then `message`, a sentence for the screen, with `failed`. The list comes from the GitHub release `stations` of OX62's own repository and is only used when it is signed (`tools/stations/README.md`).

**Questions about stations in general** (the owner asked for this on 31 December; it is required, not an extra). The service is the one place to ask anything about stations, not only what the radio is tuned to:

| Look | Asks | Answers |
|---|---|---|
| `find` | everything optional: `text` (words from the name or from what you hear, or a frequency such as "5505" or "5.505"), `kinds` (any of `memory local broadcast special volmet utility aircraft digital calling activity`), `country`, `language`, `from` and `to` (Hz), `on` (`"any"`, `"now"`, or a time in UTC seconds: on then), `for_here` (true: only what is aimed at your part of the world or strong enough where you are), `order` (`"best"`, `"name"`, `"frequency"`, `"next"`), `skip`, `max` (50, at most 200) | `{total, rows: [{id, kind, name, itu, iso, country, on, times, next, best, freqs}]}`, from all lists at once, one row per station. `on` = on how many frequencies it is on air, `times` = how many it has in all, `freqs` = those that are on, or else the one that starts next. `best` = the frequency to try first (an index into `freqs`): on air, aimed nearest to you. `next` = when it starts again, UTC seconds, or null |
| `station` | `id` or `name` | all there is to know: name, kind, country, what you hear (`text`), every frequency with mode, hours, days, language, target, sender's site, `on` and `next`, and `best` |

So it can answer "what can I hear in English now?", "when is The Buzzer on?", "which stations are in Romania?" and "what starts in the next hour?". Broadcasts, the web page's search box and MCP all use these two. Words match without accents and in any order; a language or country is found by its name or its code. An unclear question gives an empty list, never an error.

### Sound

| Door | What |
|---|---|
| Look | `state`: `recording` (null, or {`file`, `since`}), `playing` (null, {`file`, `message` or `example`, `at_s`, `of_s`}, with `watch` for one of Watch's, or {`past`: true, `behind_s`, `time`} while the last minute is heard again), `message` (null, or {`n`, `state`: "starting" (the microphone isn't there yet, so nobody should speak), "recording", "sending" or "waiting", `left_s`, and `level_db` while recording}), `output` ("speaker" or "headset"), `headset_mic` (true when talking should use it: Radio's `start` with `sound` "linux"), `back` {`has_s`, `holes` [[from, to], …]}, how far back one can go and where nothing was heard, in seconds ago, the oldest first. Told again 4 times a second while something runs |
| | `recordings` [{`file`, `time`, `hz`, `mode`, `was` (the station or band while it was made), `name` (what a person called it, otherwise `was`), `note`, `seconds`, `bytes`}, …], newest first. They are WAV files in `/data/ox62/recordings`, called by the radio's own time: "2026-12-31 0014 14285 USB.wav". Name and note are inside the file |
| | `messages` [{`n`, `name`, `text`, `seconds`, `recorded`, `repeat`, `wait_s`}, …], the five of them. `seconds` is 0 with no voice recorded |
| Listen | `record` (from 5 seconds ago, or from the moment that is heard again, until it's stopped), `record {seconds}` (from now on, exactly so long) and `record {last_s}` (what was heard, at most the last minute, done at once; "Nothing to save yet." before there are 3 seconds) answer {`file`}. `record_stop {file}` (without `file` whichever runs) answers {`file`} too |
| | `play {file, from_s}`, `play {message}`, `play {example}` (one of the Field guide's, such as "rtty", from `guide/examples` in the system's data, WAV), `play {watch, file, from_s}` (one that Watch made), `play {back_s}` (what was heard so long ago, and on from there; again to move), `play_stop` (also back to live), `beep {kind}` ("press") |
| | `watch_record {watch, file, seconds, before_s}` records into that watch's folder, beside a recording of your own, until the time is over, `watch_record_stop`, or Scanner has gone. `watch_keep {watch, file, time, hz, mode, was}` copies one to the recordings. All three from Scanner only |
| Change | `recording_change {file, name, note}` (31 and 63 letters at most, both "" for none), `recording_delete {file}`, `recording_add {file, name, note, time, hz, mode}`, all three from Display and Web only |
| | `message_change {n, …}` with any of `name`, `text`, `repeat`, `wait_s`, `message_record {n}`, `message_record_stop {keep}`, `message_clear {n}` (throws the voice away) |
| Send | `message_send {n, his, user, name}` (again to stop it; `his` is the other station's callsign; `user` and `name` are for whom, as in Radio's `start`), `message_stop` |

- In the Morse modes a message is its text, otherwise its recording. `{MY}` in a text becomes the callsign with its ending, `{TO}` the other station's, `{RST}` 599 and `{NAME}` your name. If one of them is missing, nothing is sent.
- A message ends when whoever asked for it stops running, and when Radio ends it. It isn't repeated any more once the frequency, mode or VFO changes, an app borrows the radio, anyone else sends, or `can_send` says no. From the web page also when that page isn't in control any more, and after 3 minutes.
- What went wrong after the answer, like Radio saying no, is told with Display's `tell`.
- `recording_add` takes a WAV file, 10 minutes at most, that Web put in `/data/ox62/web`. `file` is its name there. It answers at once and is in `recordings` when all of it is on the card. Web deletes its own afterwards.
- MCP may record, but `play`, `play_stop` and `beep` are refused to it. So is stopping a recording that somebody else began, and `record` while a person plays something, as that would stop it.
- While the speaker plays something and while the radio sends, there is no receiver. A recording that runs has silence then. In the last minute it's a hole, which becomes half a second of silence in a file.
- Beeps are left out while anything is sent, recorded or played, and while another program listens to `ox62.radio`, as the receiver is gone during a beep.
- Only the services that send or play sound are in the Linux group `pipewire`, which owns PipeWire's socket. MCP's user isn't, so it can't reach `ox62.send`: it uses `record`. `system/pipewire` has the whole set-up.

**The speaker.** The chip has one wire for everything Linux plays, and it leads to the speaker or to the air. So `ox62.speaker` is only connected to it while Radio lends it, and Sound does that by itself as soon as anything plays there. The first tenth of a second can be lost, so begin with a little silence. This is what Sound asks of Radio, on Listen:

- `speaker {plays}`: "receiver", "linux", "mic" (the hand microphone arrives at `ox62.radio`, to record a message) or "nothing" (a headset is in use). It is "receiver" again when Sound stops running. Refused while sending. `speaker` in Radio's `state` says what it is.
- Before Radio sends Linux's sound while the speaker plays "linux" or "mic", it sets `speaker` in `state` to "receiver" and waits until Sound has let go of the wire, which it says with `speaker {plays: "receiver"}`. After 300 ms without that, it refuses to send.
- Sound's `start` and `morse` carry `user`, the Linux user that asked Sound, so that Radio's check for the web page covers messages too.
- `sending` in `state` has the `id` that `start` answered, and `on_air` beside it says whether the transmitter is really on. A recorded message says its first word 100 ms after that.
- `stopped` on Look, {`id`, `name`, `why`}, says that the last one had to end early. A Morse message that isn't in it went out whole, and may repeat.

### Digital

What it offers is at the top of `src/digital/digital.hpp`. One mode is open at a time. What the others have to know:

- **A person's screen** (Display, the web page) opens a mode with `open`. Digital borrows the radio, tunes it and sets the filter, and gives all of it back with `close`, or when everybody who opened it is gone. Then there is nothing for the screen to borrow.
- **MCP, Bands and Weather** borrow and tune the radio themselves. `places {mode, kind}` on Look says where, in which of the radio's modes and with which filter. Then `open {mode}`, read the lists, and `close`. A person comes first: when `by` in `state` isn't yours any more, somebody else has it. While a person has a mode open, everybody else is refused whatever would change it.
- **System's clock** asks `time_station_start` and follows `time_station`. That always ends with `step` "done" or "failed", so System can wait for it. When the start is refused, or Digital goes away, it has failed as well.
- **Whoever sends** gives `user` and `name`, as in Radio's `start`. All that they began, Auto and the beacon too, ends when they are gone, and for a web page when it isn't in control any more. Why something stopped is told with Display's `tell`.
- **Pictures and charts** are files in `/data/ox62/pictures`, called as `file` says. One that is still coming in grows.
- The modes with turns need the time. Without it `notice` says so, and they don't send.

### Morse

Reading what is sent where the radio is tuned, Chat and the lessons. It only reads while somebody wants that and the radio is in Morse, as reading takes its share of the processor. Chat and a lesson are never open at once: opening one closes the other. Each closes by itself when everybody who opened it is gone.

| Door | What |
|---|---|
| Look | `reading`: `on`, `live` (somebody keys: show the box), `lines` (the end of `text`, more than three rows of it), `wpm`, `hz` (their tone), `off_hz` (their tone less yours, null while nobody keys), `quality` ("none", "weak", "fair" or "clear"), `from` (null, or {`call`, `certain`, `how`: "cq", "de" or "alone", `time`}: who sends). At least 5 times a second while it changes |
| | `text`: `lines` [{`time`, `yours`, `text`, `sure` (so many characters won't change any more), `calls` [[start, length], …]}, …], of both sides since the service began |
| | `chat`: `open`, `doing` ("listening" or "sending", by hand too), `their_wpm`, `snr_db` (in 2,500 Hz), `quality`, `off_hz`, `from`, `says` (their last message in plain English, or null), `heard_calls` [{`call`, `time`, `times`}, …], `sending` (null, or {`text`, `done`: so many letters are out, `name`}), `can_send` and `can_save` (null, or the sentence that says why not), `notice` (null, or a sentence to show) |
| | `contact`: null while Chat is closed, otherwise as in Digital modes |
| | `practice`: `open`, `lesson` ("letters", "copying", "callsigns" or "free"), `doing` ("stopped", "playing", "your_turn", "right", "wrong", "waiting" or "finished"), `wpm`, `next_wpm`, `your_wpm`, `played` and `code` (null while they are to be guessed), `places` (how many characters are played), `answer`, `answer_ok`, `played_ok`, `level`, `at_a_time`, `next_character`, `right`, `tried`, `last_ten`, `your_key` ("same" or "key"), `text`, `notice` |
| | `scores`: `letters` and `copying` {`characters` [{`character`, `tries`, `percent`}, …]}, `today` {`tries`, `right`, `minutes`}, `run` {`number`, `right`, `score`, `best_score`, `best_wpm`, `last_right`, `last_score`} |
| | `news`: null, or {`n` (counts), `text`, `kind` ("ok", "info", "warn" or "err"), `time`}: what a screen says for a moment, as with Display's `tell` |
| Listen | `read {on}`: as long as whoever asked is there. `chat_open`, `chat_close` |
| Change | `practice_open`, `practice_close`, `lesson {name}`, `start`, `stop`, `again`, `level {n}`, `at_a_time {n}`, `wpm {wpm}`, `your_key {which}`, `type {character}`, `rub_out`, `done` (also for the next one), `text_clear`, `scores_clear {lesson}` |
| | `talk_to {call}`, `contact {call, sent, received, name, grid}`, `contact_save`, as in Digital modes |
| Send | `say {text}` (64 letters), `message {n}` (one of the five in MSG, with every callsign in it), `send_stop`, all with `user` and `name` as in Radio's `start` |

- **Before the first message to a station** it goes onto their frequency, once: when their tone is 10 to 250 Hz off, and not for a CQ, by hand, or with the dial locked, RIT, XIT or split on. Nothing is sent before Radio's `meter` comes from the new frequency. Otherwise it says "The radio didn't move. Nothing was sent.".
- **A second message waits** for the first one, a third is refused. `send_stop` ends both, and so does the end of whoever pressed, or a hand that holds the key a bit longer than a dash. The one that waits is dropped when the radio is turned to another station. In the first second after `chat_open` nothing is sent, as the button that opens Chat is where the one that sends will be. Nor is a message with their callsign in the first second after it turned to somebody else by itself: "The callsign has just changed. Press again.".
- **What Sound sends from MSG,** and your own key, are in `text` too.
- **MCP** can only read: `chat_open` and everything behind the other two doors are refused to it.
- `your_wpm` is null until enough was keyed to tell. A straight key is first read as fast as what was played, a paddle as fast as the radio keys.
- **The lessons can't send.** They borrow the radio with `no_sending`, and no note is played before Radio says `tone_only`. They go into a ham band when the radio isn't in one, as the chip gives the key no tone elsewhere. Should the service or the screen fall over in a lesson, the radio stays unable to send until somebody touches it, which is intended.
- **Everybody who was read for certain** goes to the Logbook with `heard_add`, in Chat and outside of it. A contact that is saved before it's over has `open`.
- While it reads, the buttons don't beep: Sound leaves beeps out while another program listens to `ox62.radio`.

### Scanner

Everything that listens by going from one frequency to the next: Scanner, CB's channels, the search for birdies, the Noise finder and Watch. The radio can only do one of them at a time. There is no Send door, and while any of them goes through its list the radio is borrowed with sending blocked.

| Door | What |
|---|---|
| Look | `state`: of the scan. `list` ("memories", "this_band", "airband", "hf_aircraft" or "cb"), `list_name`, `from_hz`, `to_hz`, `step_hz` (0 for a list without an even step), `total`, `position` (from 1), `round`, `round_s` (how long the last whole one took, 0 when there was none), `state` ("stopped", "looking", "on_air" or "listening": a person has the radio there), `cannot_start` ("", "no_memories", "no_band", "no_list", "all_ignored", "transmitting" or "no_readings"), `why` (the same as a sentence), `hz`, `mode`, `name`, `stop_level` ("auto", "s1" to "s9", "s9+10" or "s9+20"), `stop_dbm` (null when it isn't known yet), `wait_s`, `heard` [{`hz`, `mode`, `name`, `last` (UTC seconds), `peak_dbm`, `times`, `ignored`, `live`}, …], the latest first |
| | `cb`: {`plan`, `quiet_dbm`, `last_channel`, `channels` [{`n`, `hz`, `mode`, `dbm`, `seen` (UTC seconds, when it was measured), `heard` (when somebody was last there), `peak_dbm`, `ignored`}, …]} while `list` is "cb" |
| | `birdie_search`: null, or {`hz`, `band`, `found`, `percent`, `left_s`} while it runs. `birdie_result`: null, or {`ok`, `found`, `words`, `at`}, how the last one ended |
| | `noise`: {`bands` [{`band`, `hz`, `dbm`, `before_dbm`}, …], `measured` and `kept` (UTC seconds or null), `worst` (a band, or ""), `kind`, `name`, `why`, `sure` (what it sounds like), `state` ("idle" or "measuring"), `percent`, `stopped` (why it ended early, or "")} |
| | `hunt`: {`state` ("idle", "looking" for a quiet place, or "hunting"), `band`, `higher` (the next band up, or null), `hz`, `dbm`, `trend` ("louder", "quieter", "same" or ""), `loudest`, `loudest_mark`, `words`, `att`, `marks` [{`n`, `dbm`, `ago_s`}, …], `line` (the last minute, in dBm), `stopped`} |
| | `watches` [{`id`, `from`, `to` (0 when it has no end), `state` ("running", "finished" or "stopped"), `why`, `by_mcp`, `frequencies`, `marks`}, …], the newest first. `watch {id}`: the same, and `at` (the row it's on now), `on_air`, `recording`, `waiting` (for the radio), `rows` [{`hz`, `mode`, `name`, `times`, `longest_s`, `marks` [{`n`, `from`, `seconds`, `peak_dbm`, `file` (or "" without a recording), `saved`}, …]}, …] |
| Listen | `open`, `close`, `list {name, plan, area}`, `start`, `carry_on` (from the next one), `stop` (stays where it is), `skip`, `listen_to {hz}`, `ignore {hz, on}`, `stop_level {level}`, `wait {s}` (2, 5 or 10) |
| | `noise_measure`, `noise_keep` (this is how it was before), `noise_stop` (the hunt too), `hunt {band}` (without one the worst, "higher" the next one up), `hunt_mark`, `hunt_clear` |
| | `watch_start {rows: [{hz, mode, name}, …], until}` answers {`id`}: up to 20 rows, `until` in UTC seconds, a day ahead at most, or 0 for until it's stopped. `watch_stop {id}`, `watch_save {id, n}` (a copy to Recordings) |
| Change | `birdie_search {on}`, `watch_delete {id, n}` (one recording, or without `n` all of it) |

- **Who has it.** Any action of the scan also opens it. It ends with `close`, or when everybody who opened it is gone. The Noise finder ends with whoever started it. Watch and the search for birdies go on without anybody.
- **Afterwards the radio is where it was**, with its volume, preamp, attenuator and zoom, whatever ended it: `close`, a crash of the scanner, or one of Radio. Only after `listen_to` and after the person's own hand on the big knob it stays where it is, as then it's theirs.
- **The big knob, a mode button or the band keys** while it scans: Display calls `stop` first. Radio then lets the press through at once.
- **A person comes first.** What MCP does ends when a person opens the app, and MCP is refused while one has it. For MCP the radio is never handed over: `listen_to` keeps it borrowed, with sending blocked, until `close`. It can stop only the watches that it started itself.
- **Nothing else can begin while Watch or the search for birdies runs**: it's refused with a sentence that says which one. What is less than that, a scan or a measurement, makes way by itself.
- **Watch** keeps its folders in `/data/ox62/watch`, and Sound writes the recordings in them. It doesn't begin a recording with less than 1 GB free, keeps the newest ten watches, at most 2 GB of each and 4 GB together, writes down 3,000 times at most that somebody was heard in one watch, and goes on writing down who it heard when it can't record. Each line is on the card before the next begins, so a power cut costs at most the recording under way.
- **Changed:** all of Look, always without a value and at most 5 times a second. Ask again for what is on the screen.

### Activity

Who has been reported on air, also from hills and parks.

| Door | What |
|---|---|
| Look | `state` {`state` ("getting", "ok", "no_internet" or "no_answer"), `updated` (0 for never), `continent` ("EU") and `continent_name` ("Europe"): yours, for "Heard nearby", both empty without a grid square} |
| | `reports {show, mode, order, band, from, max}` answers {`total`, `from`, `reports` [{`call`, `hz`, `mode` ("cw", "lsb", "usb", "am", "fm" or "digital"), `band`, `country`, `flag` ("DE"), `continent`, `kind` ("hill", "park", "nature", "bunker", "lake", "history", "tower", "castle", "mill", "lighthouse" or empty), `reference`, `place` (its name), `note`, `by`, `by_continent`, `when`, `lat`, `lon`, `km`}, …]}. `show` is "nearby" (the start), "everyone" or "places" (hills and parks), `mode` "all", "voice", "morse" or "digital", `order` "newest" or "frequency", `band` "20m" or empty for all. 100 at once, or `max`, at most 1,000 |
| | `counts {nearby}`, for Bands: {`counts` [{`band`, `stations`, `span_min` (how much of the last half hour is known)}, …], `places` [{`band`, `lat`, `lon`, `stations`}, …]} |
| Listen | `open {show}` while somebody looks at the list, and again when `show` changes. `open {for: "bands", nearby}` while somebody looks at the counts. `close {for}`, without `for` both. It also ends when the program that asked ends |

- `Changed` for `reports` and `counts` comes without a value: read again what you show.
- It asks HamQTH and Spothole only while somebody looks, once a minute and every two. With `display.mark_activity` on it also asks when nobody does, every three. Otherwise it asks nobody.
- What it finds goes to Stations as well, which puts the names on the screen.
- The screen and the page have to say "Data provided by HamQTH.com" and "Reverse Beacon Network" wherever reports or counts are shown, and "Spothole" where hills and parks are.

### Online

Where the Logbook's contacts go on the internet: LoTW, QRZ, eQSL and Club Log. And who has a callsign, from HamQTH. **Nothing goes anywhere until the person has turned a site on and given it a login.**

| Door | What |
|---|---|
| Look | `sites` {`synced` (when something was last sent or fetched, 0 for never), `syncing` (what Sync now began isn't done yet), `callbook` (what is wrong with the login at HamQTH: a sentence, or empty), `sites` [{`site` ("lotw", "qrz", "eqsl" or "clublog"), `state` ("off", "missing": something has to be added first, "refused": the login isn't right, "no_answer" or "working"), `message` (a sentence about that, or empty), `fetched` (when its confirmations were last read), `testing`, `tested` (null, or {`time`, `works`, `message`})}, …]}. How many are waiting is in the Logbook's `sites` |
| | `callbook {call}` answers {`name`, `qth`, `grid`}, or {} while it isn't known. Then it's asked for, and `Changed` comes |
| Change | `sync`: everything that waits, now. `site_test {site}` answers {`message`}, "Asking QRZ.", and the result comes in `tested`. It changes nothing at the site |
| | `certificate {file, password}`: LoTW's .p12 file as base64. Answers {`call`, `from`, `until` (the days a contact may be from, "20351231"), `ends` (UTC)} |

- `Changed` for `sites` and `callbook` comes without a value.
- **Once and never twice.** The Logbook writes down that a contact is on its way before the site is asked. When no answer comes, or the radio is switched off in between, it's "unknown": then the site is asked whether it has it, and it only goes again when it certainly hasn't. eQSL can't be asked, so there the person has to look.
- **A refused login is tried once.** After that nothing is asked until the login is another one, or the person presses Sync now or Test. A site that doesn't answer is tried again after 5 minutes, and then less and less often, up to once an hour.
- A contact under another callsign than the site's login is for stays here and says why. The note and the comment are never sent.
- Confirmations are fetched once a day, and with Sync now. LoTW's need its username and password besides the certificate.
- **The certificate** is opened here, and only what signing needs is kept, by Settings, as `logbook.lotw.certificate`. Neither the file nor its password is.
- `callbook` is refused to MCP. Each callsign is asked for once in 30 days, one that HamQTH doesn't know once a day. For one with something added, like F/K1ABC, there's only the name. Where it's shown, or in Licences, the screen and the page have to say "Data provided by HamQTH.com".

### Flights

The aircraft around you, from adsb.lol.

| Door | What |
|---|---|
| Look | `aircraft` {`range_km`, `updated` (0 for never), `state` ("asking", "ok", "no_place", "no_internet", "no_answer", "busy": it wants to be left alone for a while, "refused", or "used_up": that's all it gives in a day), `again` (when it's asked next), `credit`, `list` [{`id`, `call`, `reg`, `type` ("A320"), `name` (of the type), `lat`, `lon`, `km`, `bearing`, `feet` (or null), `on_ground`, `knots`, `track`, `feet_a_minute` (or null), `squawk`, `emergency`, `low_and_near`}, …], nearest first} |
| Listen | `open`, `close` while somebody looks. `range {km}`, 10 to 403, which stays so. It's refused to MCP |

- `Changed` comes without a value.
- It's asked once a minute, and every three minutes after three hours or 300 questions in a day. At 480 it stops until 00:00 UTC, as adsb.lol gives 500. Only your place goes out, to a tenth of a degree.
- What was found stays for 5 minutes when nothing newer comes.
- The screen and the page have to say `credit` where the aircraft are shown.

### Weather

The forecast for where you are, from Open-Meteo, and weather charts and ship warnings from the radio.

| Door | What |
|---|---|
| Look | `forecast` {`state` ("asking", "ok", "no_place", "no_internet" or "no_answer"), `updated`, `again`, `place` (your town, or empty), `credit`, `offset_s` (of the clock there), `now` (null, or {`code` (the WMO's number of the weather), `day`, `temp_c`, `feels_c`, `humidity`, `cloud`, `rain_mm`, `pressure_hpa`, `wind_kmh`, `gust_kmh`, `wind_from`, `uv`, `visibility_km`}), `days` [{`date`, `code`, `sunrise`, `sunset` ("08:05", on the clock there), `high_c`, `low_c`, `rain_mm`, `rain_percent`, `wind_kmh`, `gust_kmh`, `wind_from`, `uv`}, …] from today on, `take_care` (null, or {`what` ("gusts", "rain", "thunder", "heat", "cold" or "uv"), `day` (0 is today), `value`, `serious`})}. What Open-Meteo left out is null |
| | `charts` {`areas`, `area`, `frequencies`, `frequency` (0 for Auto), `rows` [{`name`, `charts` [{`id`, `file`, `time`, `hz`, `title`, `station`, `lines`, `mark`}, …], `best` (which of them to show), `next` (when one is due, or null)}, …], `coming_in` (null, or {`row`, `title`, `station`, `hz`, `time`, `percent`, `lines`, `file`}), `next` (null, or {`title`, `station`, `hz`, `time`}), `straight` {STATION: {`slide`, `lean`}}} |
| | `ships` {`channel_hz`, `messages` [{`id`, `time`, `station`, `kind`, `text`, `channel_hz`, `missing`, `opened`, …}, …]}, newest first |
| | `receiving` {`what` ("charts", "ships", or empty), `hz` (the station's), `station`, `why` (the last one ended by itself: a sentence, or empty)} |
| | `pictures` [{`file`, `path`, `time`, `hz`, `kind`, `name`, `note`, …}, …]: the charts for the Logbook, like Display's own. The files are Digital's. `bytes` is null |
| Listen | `open {view}`, `close` while somebody has the app open. `view` is "forecast", "charts", "ships" or "volmet". `update` asks for the forecast now |
| | `listen {what}`: "charts", "ships", or empty to end it. `area {name}`, `frequency {hz}` (0 for Auto), `channel {hz}` (518000, 490000 or 4209500) and `straighten {station, slide, lean}` stay as chosen. `slide` is in dots of a line, `lean` in dots for each 1,000 lines. `opened {id}`: this warning was read |
| Change | `picture_change {file, name, note}`, `picture_delete {file}` |

- `Changed` for all but `receiving` comes without a value.
- **The forecast** is asked for every 15 minutes while somebody looks at it, and otherwise not at all. Only your place goes out, to a tenth of a degree.
- **`listen` borrows the radio,** so nothing can be sent meanwhile, and a touch ends it. It also ends when nobody has the app open any more. The speaker stays on. It's refused to MCP, and so is all that is chosen here: MCP borrows the radio itself.
- With Auto in Europe it follows the timetable of Northwood and the DWD from one frequency to the next, and never leaves a chart that is coming in. Elsewhere it takes the area's frequency for the day or the night.
- **Digital reads them, whoever tuned there,** and the files of the charts are its own. A chart that comes again takes the place of the first one when it's clearer. Charts and warnings stay for 3 days.
- Airport weather (volmet) is for Stations and for listening. It only has its `view` here.
- The screen and the page have to say `credit` where the forecast is shown.

### Bands

The forecast, what your own radio hears, and the beacons. What others hear is Activity's `counts`.

| Door | What |
|---|---|
| Look | `state`: `day_here` (true, false, or null without a grid square), `forecast` [{`band`, `day`, `night`, `near_day`, `near_night`}, …], each "good", "fair", "poor" or "none", `k`, `sunspots`, `flux` (numbers, or null), `k_time`, `flux_time`, `flare` ("M2.1", empty under M1), `forecast_from` (when the sun's figures were fetched, 0 for never), `forecast_state` ("ok", "getting", "no_internet" or "no_answer"), `checking` (null, or {`band`, `number`, `of`, `ends_time` (null until it's known)}), `checked` (when the last check ended, 0 for never), `stopped` (why the last check, or Hear beacons, ended by itself: a sentence, or empty), `cannot_check` and `cannot_listen` (empty, "clock", "transmitting", "busy" or "no_radio") |
| | `you` [{`band`, `stations`, `farthest_km` (or null), `listened` (0 for not in the last hour: show "-", not 0), `places` [{`lat`, `lon`}, …]}, …], of the last hour. Only while somebody has the app open |
| | `beacons` {`listening`, `band_choice` ("all", or "20m" and so on), `following` (a callsign, or empty), `now` (null, or {`band`, `hz`, `beacon`, `ends_time`}: which one is on air where the radio is), `beacons` [{`call`, `place`, `lat`, `lon`, `km` (or null), `bands` [{`band`, `hz`, `when` (0: not listened for), `heard`, `snr_db` (over the noise), `power_w` (the weakest that came through, or null)}, …]}, …]}, nearest first |
| Listen | `open`, `close` while somebody looks. Closing also ends what the same one started, and so does its end |
| | `check {on}`: Check bands. `listen {on}`: Hear beacons. Either ends the other. `band {name}`: "all", or one of the beacons' five. The screen remembers it, and says it again. `follow {call}`: listen for this beacon, or empty for none. It turns Hear beacons on |

- `Changed` for `you` and `beacons` comes without a value.
- **Sending is blocked** while Check bands or Hear beacons has the radio, and a touch only ends it. The radio is as it was after any end, also when `ox62-online` falls over.
- `check`, `listen`, `band` and `follow` are refused to MCP, as they move the radio. It borrows the radio itself: a beacon is scored whenever the radio stands on its frequency in Morse mode, whoever tuned it there.
- **The forecast** works without the internet. VOACAP works out how strongly each of the 18 places with a beacon would be heard, for every hour of a day in this month, with your `transmit.watts` and Morse or a digital mode in mind. "Good" is 14 % of all those places and hours, "fair" 6 %. For what is up to 4,000 km away it's 50 % and 20 %. 160m and 6m have none, as VOACAP knows nothing about them.
- The sun's figures come from NOAA once a day, and every hour while somebody looks. The forecast for the number of sunspots comes once a month, and until then it goes by a table that is built in.

### Explore

What is worth hearing now, from where you are.

| Door | What |
|---|---|
| Look | `explore {show, skip}` answers {`state` ("ok", "getting": ask again after `Changed`, or "clock": it isn't set, so nobody knows what is on), `time` (when this was put together), `place_known` (false without a grid square, and then there are no bars), `ideas` [{`id`, `kind` ("station", "local", "mystery", "air_sea", "time", "digital", "morse" or "voice"), `name`, `hears`, `text`, `hz`, `mode`, `iso`, `country`, `bars` (1 to 4, or 0: not known), `long_shot`, `until` (0: not known), `app` (which one reads it: "digital", "morse", "weather", or empty), `page` (of the Field guide, or empty)}, …], `more` (there are others after these)}. `show` is "everything" (the start), "stations", "ham", "air_sea" or "mysteries". `skip` is 0 for a new list, and 12, 24 and so on for the next twelve of the same one |
| Listen | `explored {id}`: the person went there. For a week it then comes after what is new to them. Refused to MCP |

- `Changed` for `explore` comes without a value, and only when a list that was "getting" is ready, or the grid square is another one. So nothing moves while you look at it.
- Nothing is fetched for this. It asks Stations what there is, and Activity only for what it already has.

### Reporter

PSK Reporter, a public map of who hears whom. Both ways tell that site the person's callsign, so **nothing happens until the person turns on `report.on`**.

| Door | What |
|---|---|
| Look | `state` {`state` ("off", "no_call": the callsign or the grid square is missing, "no_internet" or "on"), `told` (when the last packet went, 0 for never), `stations` (how many in the last hour), `waiting`} |
| | `hears_me` {`state` ("off", "no_call", "no_internet", "no_answer", "getting" or "ok"), `updated` (0 for never), `call` (who was asked for), `reports` [{`call`, `grid`, `mode`, `hz`, `band`, `snr_db` (or null), `time`, `lat`, `lon`, `km` (null without grid squares)}, …]}, of the last hour, newest first, each once on each band |
| Listen | `open`, `close` while somebody looks at `hears_me` |

- `Changed` for `hears_me` comes without a value.
- It tells the callsigns that were read out of FT8, FT4, JS8 and WSPR, never one that a person typed or corrected. With them go your callsign, the first four characters of your grid square and "OX62" with its version, in one packet in five minutes at most.
- It asks who hears you only while somebody looks, at most once in five minutes, which is what the site allows.

### Display

| Door | What |
|---|---|
| Look | `state` {`screen`, `app`, `typing`}. `typing` is the title of the text that is being typed on the screen, and only there then: the page shows a box for it |
| Change | `press {key, how}` and `turn {knob, clicks}` from the Screen tab, `code {kind, code, name, seconds, root}` to show a code (`seconds` 0 takes it away; `root`, for SSH: it may log in as well; another kind waits until it has gone, and only "ssh" shows while the radio sends), `type {text}` for letters from that box, passwords too, `tell {text, kind}` for a small message (`kind` "ok", "info", "warn" or "err"), `picture_change {file, name, note}` (31 and 63 letters), `picture_delete {file}` |
| Send | `press {key, how, name}`: the same press, but it may end in sending. `name` is the device |

Look also has `pictures` [{`file`, `path`, `time`, `hz`, `kind`, `bytes`, `name`, `note`}, …], the screenshots.

**Which door a press came through says whether it may send.** Nothing that begins with a press or turn through Change can reach the Send door, however many menus later. The Web server uses Send only while its Transmit setting allows it and the page is in control. None of this is on Listen, because MCP is let in there: it could press MSG, or show a false code.

### System

| Door | What |
|---|---|
| Look | `network` {`state` ("off", "missing", "not_joined", "joining", "joined" or "hotspot"), `name`, `bars` (0 to 4), `address`, `cable` (is there one with an address), `cable_address`, `cable_state` ("none", "unplugged", "connecting", "no_internet" or "connected"), `internet` ("cable", "wifi" or "": which one it comes through), `hotspot`, `ssh`, `ssh_root`, `radio_name`, `adapters`, `job`, `result`}, `wifi_networks` [{`name`, `bars`, `locked`, `can_join`, `saved`, `joined`}, …], joined and strongest first |
| | `bluetooth` {`state` ("off", "missing", "on" or "connected"), `name`, `devices` and `found` [{`id`, `name`, `kind` ("headphones" or "keyboard"), `connected`, `battery_percent`}, …], `adapters`, `job`, `result`} |
| | `clock` {`time`, `zone`, `offset_s`, `date`, `clock`, `set_by` (null, "chip", "internet", "gps", "phone", "radio" or "hand"), `set_at`, `job`, `result`}, `gps` {`state` ("off", "none", "looking" or "found"), `satellites`, `grid`, `lat`, `lon`}, `countries` and `time_zones` [{`value`, `label`}, …], the choices of two lists in settings.json |
| | `updates` {`ox62`, `ready` (null, or {`version`, `what`, `bytes`}), `restart` (null, or the version that was just installed), `next_start` (the version that starts next by itself, null while nobody knows: another one than `ox62` after VOL was held), `spare` (null, or {`version`, `settings_from`}), `checked`, `job`, `result`}, `versions` {`ox62`, `built`, `linux`, `spare`, `radio_firmware` {`version`, `right`, `ready` (its file is here), `unfinished`, `job`, `result`}} |
| | `backups` {`files` [{`id`, `where` ("card" or "usb"), `name`, `time`, `version`, `contents`, `bytes`}, …], `job`, `result`}, `faults` [{`id`, `time`, `part`, `why`, `version`, `bytes`}, …], `fault {id}` answers {`text`}, `card` {`free_bytes`, `total_bytes`, `recordings_bytes`, `pictures_bytes`, `lists_bytes`, `backups_bytes`, `faults_bytes`, `low`}, `temperature` {`celsius`}, `sleep` {`off_at`, `last_minute`} |
| Listen | `wifi_scan`, `save_report {note}` answers {`id`}: a report as `faults` has them, with the latest log of every service, also of the four starts before. Its `part` is "Saved by hand" and its `why` is the note. The newest three are kept |
| Change | `wifi_join {name, password, hidden}`, `wifi_button`, `wifi_stop`, `wifi_forget {name}`, `hotspot {on}`, `hotspot_show` answers {`name`, `password`, `address`, `square_code`}, `ssh {on}`, `ssh_root {on}` lets root log in too, `ssh_show` has Display show the password again |
| | `bluetooth_find`, `bluetooth_stop`, `bluetooth_pair {id}`, `bluetooth_connect {id, on}`, `bluetooth_remove {id}` |
| | `clock_set` with `date` ("2026-12-31"), `time` ("14:05"), or from the web page `unix_ms` and `round_trip_ms`, `clock_from_radio {on}` |
| | `update_check`, `update_install`, `update_stop` (the firmware's download too), `update_go_back`, `update_stay` (this version starts from now on, also after the older one was started by holding VOL), `firmware_install {write}` |
| | `backup_save`, `backup_restore {id}`, `backup_delete {id}`, `backup_add {name}`, `factory_reset {everything}`, `stay_on`, `switch_off`, `restart` |

- **What takes a while** answers at once. `job` is {`what`, `step`, `percent`, `left_s`} or part of that while it lasts, with `name` when it's about a network or a device, `try` and `tries` while joining, and `until` (UTC seconds) when it ends by itself, then `result` is {`what`, `ok`, `words`}. System has Display show the words, once, so nobody else has to.
- `firmware_install` gets Xiegu's file first. When its `result` is there and `ready` is true, `firmware_install {write: true}` writes it, for which Radio lets go of the chip. When `step` is "done" only Display and System are left running, and the chip cuts the power by itself.
- `ssh`, `ssh_root`, `ssh_show`, `firmware_install`, `factory_reset`, `hotspot_show` and pairing a keyboard are refused when the Web server asks. Whoever has paired a keyboard can press everything as if at the radio. Turning SSH off also ends Root access. The SSH password only goes to Display's `code`, never through a door of System's.
- Backups are files in `/data/ox62/backups` that the Web server may read. For one from a computer, the Web server puts it in its own folder, `/run/ox62/web`, and gives its name to `backup_add`.
- A factory reset deletes the folders `web`, `mcp` and `messages` in `/data/ox62`, and with `everything` also what is in `/data/home/ox62`. A service that keeps something about a person anywhere else has to say so here.
- **The clock** goes by the internet first, then a GPS, then the phone that has the web page open. For a time station System asks Digital, which has to have Listen `time_station_start` and `time_station_stop`, and Look `time_station`: null, or {`step` ("listening", "heard", "done" or "failed"), `hz`, `name`, `ahead_s` (how far the station is ahead of our clock), `words` when it failed}.
- **The sleep timer** says `last_minute` a minute before the end. Any button then has Display call `stay_on`.
- **Fault reports.** systemd starts `ox62-system --fault-report UNIT` when a service stops. Callsign, name, grid square, passwords, keys and network names are taken out before it's written down.
- System is the only one that may talk to NetworkManager, BlueZ, RAUC and systemd (`system/org.ox62.conf`). So it also starts and stops the tunnel when `tunnel.on` changes.

### Antenna

Antenna check: sends about one watt across a band and says in words where the antenna works best. A reading is what the radio's meter shows, which at one watt is lower than the real SWR: see `src/antenna/verdict.hpp`.

| Door | What |
|---|---|
| Look | `state`: `show` ("one_band" or "all_bands"), `band` (what One band covers now: "20m", "elsewhere" outside the ham bands, or empty where nobody may send), `from_hz`, `to_hz`, `width_hz` (how much of it, 0 for all), `widths_hz` (what there is to choose from here), `repeat`, `compare` ("last", "kept" or "off"), `words` {`good`, `fair`}: up to which reading the line is Good, and up to which Fair |
| | `state` while it sends: `sending` (true from Start until the radio is as it was before), `sending_hz`, `sending_band`, `sending_number` and `sending_of` (6 of 11 bands), `left_s`, and `now` {"20m": {`readings`}, …}, as in `sweeps`. Otherwise these are null, and `now` is empty |
| | `state` when it can't or didn't: `cannot_start` ("", "rx_only", "not_allowed", "receive_only", "transmitting", "transverter" or "no_readings", when the chip isn't answering) and `why` (the same as a sentence). How the last one ended: `stopped_by` ("" when it was whole, "you", "no_power", "no_readings" or "other"), `stopped_why` (a sentence to show as it is, and empty with "you") and `stopped_hz` (where, with "no_power") |
| | `sweeps` {"20m": {`last`, `before`, `kept`}, …}: of each band the last whole sweep, the one before it and the one that was kept, or null. Each is {`swept` (UTC seconds), `watts`, `whole` (all of a ham band), `readings` [{`hz`, `reading`, `line`}, …], `best_hz`, `best_word` ("good", "fair", "poor" or "none"), `good_from_hz`, `good_to_hz` (null when nothing is Good), `advice` ("none", "no_match", "too_long", "too_short", "poor", "usable", "good_all" or "good_part")}. `line` is what to draw, and null makes a gap in it. Changed without a value |
| Change | `show {what}`, `width {hz}` and `keep`, not while it sends. `repeat {on}`, `compare {with}`. `keep` keeps the last sweep, or with All bands that of every band, and answers {`bands`} |
| Send | `start`, with `user` and `name` as in Radio's `start`, and `stop`, which everybody who gets in here may use |

- **What is drawn:** while it sends `now` over `last`, otherwise `last` over `before`, or over `kept`.
- **Only `start` leads to a signal,** and it's only for a person's press. It answers at once, and what goes wrong later is in `stopped_by`. Somebody on the web page has to be in control. It never begins again by itself, and a sweep that was cut short isn't kept.
- **Meanwhile the radio is borrowed,** with the ATU off, in FM and without a sound. Radio's `hz`, `mode` and `sending` are the sweep's; `band`, `from_hz` and `to_hz` stay those of the person's frequency.
- **It ends by itself** when whoever pressed is gone or not in control any more, with RX only, when the settings for where it may send change, when somebody tunes or uses the hand microphone between two bands, when no signal goes out, when the chip sends more than it was told into an antenna that doesn't match, and with Repeat after three sweeps without a match. Frozen or killed it's off the air within a second. Any touch of the radio ends one from the web page.
- **Display calls `stop`** for one that was started at the radio: when the app closes, with GEN, the talk button or the Morse key. Until then the big knob and BAND do nothing.
- To go to the best place, or to open a band, ask Radio: `tune {hz}` and `band {name}`.

The apps' own services (Digital, Web, Mcp) are described at the top of their own source files.

## Trying it on a computer

`tests/run-here.sh BUILD-FOLDER` starts everything on a pretend radio, with the screen in a window or, with `--pictures FOLDER`, saved as files. It has a D-Bus of its own and a PipeWire of its own, with the radio's settings and the pretend radio as its sound card, and touches nothing else on the computer. It needs Python 3 with numpy, PipeWire, WirePlumber and dbus-daemon.

- It stays until Ctrl-C, or runs a command: `tests/run-here.sh build -- tests/whole/radio_test.py`. A program that crashes is started again, as systemd does, but in the end it counts as a failure.
- `tests/whole/ox62.py` asks a service or the pretend radio something: `ox62.py Radio look state`, `ox62.py Radio listen tune hz=7074000`, `ox62.py pretend press what=hand_mic seconds=2`.
- The programs find it through `OX62_BUS`, `OX62_ROOT` (`src/common/paths.hpp`), `OX62_CHIP` and `OX62_STREAM` (`src/radio/chip/link.hpp`), and `OX62_PICTURES` for the folder of `--pictures`.
- The pretend radio (`tests/pretend/radio.py`) is strict on purpose. Anything that would harm a real radio or send when it mustn't is a breach, and makes the run fail. What was sent is in `on-air.wav` and `on-air.jsonl` in the folder of `--logs`. `ctest` runs all of it too, and keeps these in `tests/logs` in the build folder.
