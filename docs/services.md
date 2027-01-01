# How the services fit together

For anyone working on the code. [DESIGN.md](../DESIGN.md) says what OX62 does and why; this says which program does it and how to ask.

## The four doors

Every service has a name on D-Bus, `org.ox62.NAME`, one object, `/org/ox62/NAME`, and up to four interfaces. Which one an action is on decides who can use it, and D-Bus itself enforces that.

| Door | Interface | What belongs there | Who gets in |
|---|---|---|---|
| Look | `org.ox62.Look1`: `Get(what, arguments)`, signal `Changed(what, value)` | Reading, and being told when something changes | Everyone |
| Listen | `org.ox62.Listen1`: `Do(action, arguments)` | Anything about receiving, and adding a Memory | Everyone |
| Change | `org.ox62.Change1`: `Do(action, arguments)` | Settings, deleting, approving, updating, reading a password | Everyone but MCP |
| Send | `org.ox62.Send1`: `Do(action, arguments)` | Anything that can end in a transmission | Display, Web server, USB cable, Digital modes, Morse, Sound, Antenna check |

MCP runs as its own Linux user, which has no right to the last two. So it can't transmit or change a setting, whatever is wrong in its code or in ours. **An action on Look or Listen must never lead to a transmission, not even through another service.**

- Arguments and answers are JSON, at most 50 levels deep. Fields are lower case with underscores and end in their unit: `hz`, `dbm`, `db`, `watts`, `percent`, `ms`, `s`. Times are seconds since 1970 in UTC, named `time`. Modes are `lsb usb lsb-d usb-d cw cw-r am sam fm wfm`.
- A refusal is a `Refused` with one plain sentence, because it may be shown to a person as it is.
- For something big, like a list, `Changed` leaves the value out and whoever follows it asks again.
- `src/common/bus.hpp` does all of this. Nothing else in OX62 talks to D-Bus directly, apart from the System service, which also talks to NetworkManager, BlueZ, RAUC and systemd.

## Two things that don't go over D-Bus

- **The spectrum**: Radio writes each line to `/run/ox62/spectrum` (`src/common/ring.hpp`), in dBm, already corrected for PRE, ATT, RF gain and zoom.
- **Sound**: PipeWire. `ox62.radio` is what the receiver hears after the filter and before the volume, 48 kHz mono. `ox62.speaker` plays to the person. `ox62.send` goes on the air, and is only heard there while Radio is sending for someone. The Screen tab's video comes from Display as `ox62.screen`.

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
| `look` | What to ask a service for its words. With `needs` it is what shows while it can't be changed |
| `do`, `opens` | What an action or switch asks of which service, or the screen it opens. A switch or text with `do` isn't kept here: that service has its value |
| `button` | The word for an action on a button: "Start" |
| `ask` | The question first: its title ends at the "?", and the rest are its words. `deletes`: what follows can't be undone. `hold`: the word on a button that has to be held for 3 seconds |
| `secret` | Kept apart, and never shown unasked |
| `kept` | false: back to its start after switching off, but not when only Settings has to start again |
| `at_radio` | Can't be changed from the web page; "off": only not switched off |
| `no_default` | Its submenu has no Default button |
| `receive` | MCP may change it while it borrows the radio |
| `owner` | The service that acts on it |

## Who is in charge of the radio

Radio decides this in one place, so every other service only has to ask.

- **The person** is whoever is in control: at the radio, or one web page. `take_control` moves it. Any real button, knob, key or microphone press brings it back to the radio at once.
- **Borrowing.** An app or MCP that needs its own frequency, mode or filter calls `borrow`. While it lasts, what it changes is laid over the person's own settings. When it ends, however it ends, the radio is back as the person had it, with anything they changed meanwhile. It ends when the borrower says so, when its program ends, or, for MCP, as soon as a person touches anything.
- **Sending** is a lease too. It ends when the sender says so, when its program ends, when its `hold_ms` (a second at most) passes without a `hold`, when `at_most_s` is up, when RX only comes on, and when the radio chip stops answering.

- **MCP and a person's work.** An action on Listen that would move something armed (Call CQ, the beacon), or change what a person hears or has open, is refused when MCP asks. One function in `src/common` says so for every service. When the person changes mode, band or frequency, what was armed ends.

## The services

| Program | Names on D-Bus | Linux user | What it does |
|---|---|---|---|
| `ox62-radio` | Radio | `ox62-radio` | The only one that talks to the radio chip |
| `ox62-settings` | Settings, Logbook | `ox62-settings` | Settings, Memories, Contacts, Heard |
| `ox62-sound` | Sound | `ox62-sound` | Recordings, messages, beeps, what plays where |
| `ox62-stations` | Stations | `ox62-stations` | Every list of names, and the best match for a frequency |
| `ox62-digital` | Digital | `ox62-digital` | Every decoder but Morse, and sending in those modes |
| `ox62-morse` | Morse | `ox62-morse` | Reading, sending and practising Morse |
| `ox62-scanner` | Scanner | `ox62-scanner` | Scanning |
| `ox62-antenna` | Antenna | `ox62-antenna` | Antenna check |
| `ox62-online` | Activity, Flights, Weather, Bands | `ox62-online` | What comes from the internet, and the beacons |
| `ox62-display` | Display | `ox62-display` | The screen, buttons and knobs |
| `ox62-web` | Web | `ox62-web` | The web page |
| `ox62-mcp` | Mcp | `ox62-mcp` | MCP |
| `ox62-usb` | Usb | `ox62-usb` | Programs on a computer, over the USB cable |
| `ox62-system` | System | `root` | Updates, network, Bluetooth, clock, backup, switching off |

When memory runs out, Linux stops the one with the highest `OOMScoreAdjust` first, so each unit has one: Radio -900; Settings and Sound -800; Display -700; System -600; Stations 300; Digital 500; a Terminal 1000.

Each is one single-threaded loop (`src/common/loop.hpp`). Work that takes long, like decoding, runs in a thread of its own and hands its result back with `post()`.

### Radio

**Look**

| What | Value |
|---|---|
| `state` | `vfo` ("A"), `vfos` {"A": {`hz`, `mode`}, "B": …}, `hz`, `mode`, `band` ("20m", "airband", "fm" or empty), `bands_part` ("cw", "dig", "phone", "beacon", "broadcast", "fm", "airband" or empty), `step_hz`, `low_hz`, `high_hz` (the filter), `preset` (1 to 3, 0 when changed by hand), `rit_hz`, `xit_hz`, `split`, `locked`, `muted`, `span_hz`, `can_send` (null, or the sentence that says why not), `sending` (null, or {`id`, `why`, `by`, `name`, `since`}; `id` is null when somebody uses the hand microphone or the key, which the chip does by itself), `borrowed` (null, or {`by`, `why`}), `control` {`who`: "radio" or "web", `name`}, `send_hz` (where it sends, with split, XIT and `shift_hz`), `mic_on_dial` (the hand microphone, VOX and the key send on the dial and not on `send_hz`, as the chip reaches only 1,500 Hz), `on_air`, `tone_only` (the key makes its tone and sends nothing), `lowered` (a bad antenna, so there is less power), `speaker`, `warning` (null, or a sentence about what a person has to do or know now: "The Morse key is held down. Check its plug.") |
| `meter` | `n` (counts), `hz`, `dbm`, `peak_dbm`, `squelched`; while sending `watts`, `swr`. What isn't known is null. About 10 a second |
| `power` | `percent`, `volts`, `plugged_in`, `charging`, `too_warm` (over 45 °C, so it isn't charged until it's 42 °C), `minutes_left` (null when not known), `steady` (false until it can be trusted), `weak_charger`, `switching_off_in_s` (null, or how long the empty battery still lasts) |
| `chip` | `firmware`, `expected` (true or false), `answering`, `gone` (it hasn't answered for a minute, and never while `unfinished`), `updating`, `unfinished` (its firmware isn't all there, so nobody may be told to switch off) |
| `atu` | `tuning`, `swr`, `result` (null, "matched", "no_match", "did_not_start") |
| `bands` | Every stop on the BAND buttons and the ham bands' edges and parts: `bands` [{`name`, `key`, `from_hz`, `to_hz`, `kind`, `ham_button`, `all_button`}, …], `parts` [{`from_hz`, `to_hz`, `use`}, …], `may_send` [{`from_hz`, `to_hz`}, …] |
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
| `receive` | any of the receiving settings, by name: `radio.agc`, `radio.nr`, … | Only while borrowing. Everyone else changes the setting |
| `borrow` | `why`, `vfo` ("B" to work there), `speaker` (false for quiet), `touch` ("end" or "share"), `no_sending` | One at a time: an app goes before MCP, and nobody before an app. MCP's is always `touch` "end" and `no_sending`. Not while somebody else sends |
| `give_back` | `stay` true to leave the frequency and mode where they are | |
| `take_control` | `name`, empty to give it back, and `hold_ms` | From the Web server only. It lasts 0.9 s, or `hold_ms` up to 3,000 |
| `hold_control` | `hold_ms`, and if wanted `name` | From the Web server only: the page is still there. Refused when it has lost control meanwhile, and it never takes it back |
| `touched` | | From Display: a person is at the radio |
| `speaker` | `plays` ("receiver", "linux", "mic" or "nothing") | From Sound only, and why is under [Sound](#sound). `state` has it as `speaker` |

**Change**: `firmware_mode {on}` lets go of the chip so System can update its firmware. When System is gone, Radio takes it back.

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
- **A carrier**, for Antenna check or a tuner outside the radio, is `start {why: "antenna", sound: "linux"}` in USB-D and a steady tone. It is 1 watt unless `watts` says otherwise.
- **After an app with `no_sending` crashes**, like Practice, Radio refuses to send until somebody presses a button. The key was only a tone a moment ago, and the hand on it doesn't know that this has changed.
- **`can_send` and `start` say no for a few seconds** after RX only or TX allowed changed, while the chip's own list of bands follows. The chip takes that only 3 seconds after a transmission, or after a moment in which nothing came from it.
- **What is on the air stays on its band.** `tune`, `band` and `vfo` to another one are refused meanwhile. When split comes on, or an app ends, and that would take it more than 10 kHz away, Radio ends it. The hand microphone can't be ended, so it has no power until it's let go.

- **Relays move with nothing on the air**: a change of `radio.pre`, `radio.att` or `radio.atu` meanwhile waits until 0.3 s after it.

In a radio whose chip isn't an X6200's nothing is sent: an X6100 looks much the same. Radio itself checks RX only, TX allowed, the power limits and the antenna protection: with SWR over 2 it halves the power again and again, down to 0.5 watts, and when it's still 3 or more after 2 seconds of that, it ends the transmission. When the transmitter is too hot, whatever sends by itself ends, and whoever talks has 2.5 watts. The log has one line for each transmission: who, where, how much power, SWR and how long, never what was sent.

### Settings

| Door | What |
|---|---|
| Look | `settings` (all of them; `Changed` carries only the ones that changed), `secrets` {name: whether it is set}, `memories` [{`id`, `hz`, `mode`, `name`}, …] in the person's order, `place` (what Radio last handed over with `place`, as it was; {} the first time), `kept {name}` (what a service handed over with `keep`, or null) |
| Listen | `memory_add {hz, mode, name}` answers {`id`, `name`}. Without a name it is called "14.285 USB". There can be 100 |
| Change | `set {name: value, …}` (all or none), `reset {prefix}` ("" for everything, passwords too), `secret {name}`, `set_secret {name, value}` ("" takes it away), `keep {name, value}`, `place {…}` (from Radio only), `memory_change {id, …}`, `memory_delete {id}`, `memory_move {id, to}` (1 is the top) |
| | `export {memories, passwords}` and `import {at_radio}`: see Backup below |

- `keep` is for what an app remembers for good and nobody finds in the menus, like the Logbook's chosen list. One name for each service, at most 256 KB, and only that service knows what's in it.
- `reset` takes every name that begins like that, so a Default button doesn't use it: it sends the start values of what it shows with one `set`.
- Settings marked `at_radio` are refused when the Web server asks: "Change this at the radio."
- RX only that is on stays on, whatever brings older settings back: a backup, yesterday's copy after some damage, or going back a version. Only somebody at the radio switches it off.
- A password is given to who asks for it with `secret`, and is never in Look, `Changed` or the log. Follow `secrets` to hear that one may have changed.

### Logbook

| Door | What |
|---|---|
| Look | `contacts` answers {`total`, `offset`, `contacts`}, `contact {id}` (null once it's gone), `summary {by}` [{`name`, `contacts`, `calls`, `last`}, …] with `by` band, mode, country, my_reference, day, month or year, `bands {list}` ("contacts" or "heard"), `worked {calls: [{call, country}], band, mode}` answers {CALL: {`times`, `last`, `here` (on that band and mode), `new_country`}} |
| | `heard` answers {`total`, `offset`, `heard`}, `heard_map` (only the ones with a place) |
| | `contacts_map`: one row for each station with a place, about its newest contact, like a row of `heard_map` but with `id`, `rst_sent`, `rst_rcvd`, `sites`, `times` and `confirmed` (any contact with it, by any site) in place of `strength` and `first` |
| | `sites` [{`site`, `sent`, `waiting`, `confirmed`, `older` (never on their way to it)}, …], and `uploads {site, limit, after, now}`: the contacts that Online sends to that site next, whole. None while the site is off or before a contact's `send_after`. With `logbook.auto_sync` off only with `now` |
| Listen | `heard_add [{call, grid, hz, mode, dbm or snr, time}, …]`, at most 1,000 at once, from Digital and Morse only. Answers how many of them could be used |
| Change | `contact_add` answers {`id`}, `contact_change {id, …}`, `contact_delete {id}`, `contacts_add {contacts, only_check}` |
| | `heard_write {entries, only_check}`, `heard_change {id, …}`, `heard_delete {id}`, `heard_clear {only_count}` answers {`deleted`, `stay`} |
| | `send_older {site}` answers {`contacts`}, `upload_done {id, site, state, reason, date}` answers the contact |
| | `export_adif` answers {`name`, `text`, `contacts`}, `import_adif {text, only_count}` answers {`added`, `already`, `heard`, `unreadable`} and with `only_count` adds nothing yet, `export`, `import` answers {`added`} |

- **Who may change what:** Display and Web everything but these. `contact_add` and `contact_change` also Digital and Morse, `heard_clear` only Web, `upload_done` only Online, `export` and `import` only System.
- `contacts`, `contacts_map`, `summary`, `export_adif`, `heard` and `heard_map` all take any of `search`, `band`, `mode`, `country`, `since` and `until`, and the first four `my_reference`, for one activation. The two of Heard take `source` too. The two lists also take `limit` (100, at most 1,000) and `offset`, or `around {id}` for the part that has this one.
- **A contact has ADIF's own fields** (3.1.8), in small letters and all of them text: `call`, `qso_date`, `time_on`, `qso_date_off`, `time_off`, `band`, `freq` (MHz), `mode`, `submode`, `rst_sent`, `rst_rcvd`, `tx_pwr`, `name`, `qth`, `gridsquare`, `comment`, `notes`, `country`, `dxcc`, `stx`, `stx_string`, `srx`, `srx_string`, `sota_ref`, `pota_ref`, `wwff_ref`, `iota`, `sig`, `sig_info`, the last six again with `my_` before them, `station_callsign`, `my_gridsquare`, the paper card: `qsl_sent`, `qslsdate`, `qsl_rcvd`, `qslrdate`, and how it stands online: `lotw_qsl_sent`, `lotw_qslsdate`, `lotw_qsl_rcvd`, `lotw_qslrdate`, the same four with `eqsl_`, `qrzcom_qso_upload_status`, `qrzcom_qso_upload_date`, `qrzcom_qso_download_status`, `qrzcom_qso_download_date`, `clublog_qso_upload_status`, `clublog_qso_upload_date` and `app_ox62_clublog_match_date`.
- **For the screens** an answer also has `id`, `at` (when it began, UTC seconds), `hz` (0 when only the band is known), `mode_name` ("USB", "FT4", "Olivia 8/250"), `reference` and `my_reference` with `kind` and `my_kind` ("hill", "park" and so on), `flag` and `km`. `country` is by Stations' name for it when there is one. The reports have the contest's number behind them: "59 001".
- `sites` says how it stands with each site it has anything to do with: [{`site` ("lotw", "qrz", "eqsl" or "clublog"), `state` ("waiting", "sending", "sent", "refused", "unknown" or "confirmed"), `at`, `reason`}, …]. `send_after` is when it may go: 0 for one from a file, null while it's `open`.
- **To save one,** `call`, a time, a frequency or band and a mode have to be there. Say it the way you know it: `at`, `at_off` and `hz` for the fields in UTC and MHz, `freq` as a person writes it ("14.285", "7074", "20m"), any name of a mode, and `reference` or `my_reference` for the six fields of a place. `tx_pwr` may be a number. `station_callsign` and `my_gridsquare` come from the settings, and `my_reference` from the last 6 hours, unless you say them: "" for none. `filled` names those of `name`, `qth` and `gridsquare` that nobody typed: they go again when the callsign is changed. Digital and Morse can save one with `open: true` while they still talk. It goes to no site until a `contact_change` with `open: false`.
- **A new contact waits an hour** before it goes to the sites that are on, and again after each change. One from a file or from before a site was on only goes with `send_older`. Once it's on a site, or on its way, `contact_change` refuses everything but the four of the paper card, and `contact_delete` only deletes it here. How it stands online can't be set with these doors, only read from a log that is brought in.
- **Sending:** Online says `upload_done` with `state` "sending" before it asks the site, and sends the contact as it's answered then. After that "sent", "refused" with the site's `reason`, "unknown" when no answer came, "waiting" to try it again later, or "confirmed", with ADIF's `date`.
- **Several at once:** `contacts_add` and `heard_write` take 500 at most, and answer for each of them {`id`, `country` (where it's known at once)}, or {`why`, `already`} when it isn't saved: `why` is the sentence for a person and `already` the `id` of the one that is there. `only_check` saves nothing, and leaves out `id`.
- Whatever else was in a log that was brought in is kept, and goes out again with `export_adif`.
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
| | `volmet` (weather for aircraft, nearest first), `activity {band, kind, max}`, `birdies` [{`hz`, `band`}, …] |
| | `place` {`grid`, `lat`, `lon`, `cc`, `country`, `zone`, `region` (ITU, 1 to 3), `town` and `area` (the nearest), `sure`} |
| | `find_town {text, max}` [{`name`, `area`, `cc`, `country`, `grid`, `zone`}, …], at most 20, from two letters on. `country_of {calls}`, up to 100, [{`call`, `prefix`, `name`, `iso`, `continent`, `cq`, `itu`, `lat`, `lon`}, …], and only {`call`, `name`: ""} for one it doesn't know |
| | `lists` {`made_time`, `season` ("b26"), `season_over`, `from` ("system", "download" or "none"), `local_here` (local stations are known for this country), `updating`, `percent`, `message`, `failed`} |
| Listen | `spots [{…}]` (from Activity) |
| Change | `update_lists`, `add_birdies {hz: [...]}`, `clear_birdies` |

- **A name** (`here`, `name`) is {`name`, `kind`, `detail`, `mode`, `hz` (where the list has it, which can be a little beside the dial)}. `kind` is `memory local volmet broadcast special utility aircraft activity birdie digital calling`, in about that order of who wins, or `band` when nobody is known there: then `name` is "20m", "Medium wave" or "FM", or empty outside every band, and `hz` is null.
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
| Look | `state`: `recording` (null, or {`file`, `since`}), `playing` (null, {`file`, `message` or `example`, `at_s`, `of_s`}, or {`past`: true, `behind_s`, `time`} while the last minute is heard again), `message` (null, or {`n`, `state`: "recording", "sending" or "waiting", `left_s`, and `level_db` while recording}), `output` ("speaker" or "headset"), `headset_mic` (true when talking should use it: Radio's `start` with `sound` "linux"), `back` {`has_s`, `holes` [[from, to], …]}, how far back one can go and where nothing was heard, in seconds ago, the oldest first. Told again 4 times a second while something runs |
| | `recordings` [{`file`, `time`, `hz`, `mode`, `was` (the station or band while it was made), `name` (what a person called it, otherwise `was`), `note`, `seconds`, `bytes`}, …], newest first. They are WAV files in `/data/ox62/recordings`, called by the radio's own time: "2026-12-31 0014 14285 USB.wav". Name and note are inside the file |
| | `messages` [{`n`, `name`, `text`, `seconds`, `recorded`, `repeat`, `wait_s`}, …], the five of them. `seconds` is 0 with no voice recorded |
| Listen | `record` (from 5 seconds ago, or from the moment that is heard again, until it's stopped), `record {seconds}` (from now on, exactly so long) and `record {last_s}` (what was heard, at most the last minute, done at once; "Nothing to save yet." before there are 3 seconds) answer {`file`}. `record_stop {file}` (without `file` whichever runs) answers {`file`} too |
| | `play {file, from_s}`, `play {message}`, `play {example}` (one of the Field guide's, such as "rtty", from `guide/examples` in the system's data, WAV), `play {back_s}` (what was heard so long ago, and on from there; again to move), `play_stop` (also back to live), `beep {kind}` ("press") |
| Change | `recording_change {file, name, note}` (31 and 63 letters at most, both "" for none), `recording_delete {file}`, `recording_add {file, name, note, time, hz, mode}`, all three from Display and Web only |
| | `message_change {n, …}` with any of `name`, `text`, `repeat`, `wait_s`, `message_record {n}`, `message_record_stop {keep}`, `message_clear {n}` (throws the voice away) |
| Send | `message_send {n, his, user, name}` (again to stop it; `his` is the other station's callsign; `user` and `name` are for whom, as in Radio's `start`), `message_stop` |

- In the Morse modes a message is its text, otherwise its recording. `{MY}` in a text becomes the callsign with its ending, `{TO}` the other station's, `{RST}` 599 and `{NAME}` your name. If one of them is missing, nothing is sent.
- A message ends when whoever asked for it stops running, and when Radio ends it. It isn't repeated any more once the frequency, mode or VFO changes, an app borrows the radio, anyone else sends, or `can_send` says no. From the web page also when the page isn't in control any more, and after 3 minutes.
- What went wrong after the answer, like Radio saying no, is told with Display's `tell`.
- `recording_add` takes a WAV file, 10 minutes at most, that Web put in `/data/ox62/web`. `file` is its name there. It answers at once and is in `recordings` when all of it is on the card. Web deletes its own afterwards.
- MCP may record, but `play`, `play_stop` and `beep` are refused to it. So is stopping a recording that somebody else began, and `record` while a person plays something, as that would stop it.
- While the speaker plays something and while the radio sends, there is no receiver. A recording that runs has silence then. In the last minute it's a hole, which becomes half a second of silence in a file.
- Beeps are left out while anything is sent, recorded or played, and while another program listens to `ox62.radio`, as the receiver is gone during a beep.
- Only the services that may send are in the Linux group `pipewire`, which owns PipeWire's socket. MCP's user isn't, so it can't reach `ox62.send`: it uses `record`. `system/pipewire` has the whole set-up.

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

### Display

| Door | What |
|---|---|
| Look | `state` {`screen`, `app`, `typing`}. `typing` is the title of the text that is being typed on the screen, and only there then: the page shows a box for it |
| Change | `press {key, how}` and `turn {knob, clicks}` from the Screen tab, `code {kind, code, name, seconds}` to show a code (`seconds` 0 takes it away; another kind waits until it has gone, and only "ssh" shows while the radio sends), `type {text}` for letters from that box, passwords too, `tell {text, kind}` for a small message (`kind` "ok", "info", "warn" or "err"), `picture_change {file, name, note}` (31 and 63 letters), `picture_delete {file}` |
| Send | `press {key, how, name}`: the same press, but it may end in sending. `name` is the device |

Look also has `pictures` [{`file`, `path`, `time`, `hz`, `kind`, `bytes`, `name`, `note`}, …], the screenshots.

**Which door a press came through says whether it may send.** Nothing that begins with a press or turn through Change can reach the Send door, however many menus later. The Web server uses Send only while its Transmit setting allows it and the page is in control. None of this is on Listen, because MCP is let in there: it could press MSG, or show a false code.

### System

| Door | What |
|---|---|
| Look | `network` {`state` ("off", "missing", "not_joined", "joining", "joined" or "hotspot"), `name`, `bars` (0 to 4), `address`, `cable`, `cable_address`, `hotspot`, `ssh`, `radio_name`, `adapters`, `job`, `result`}, `wifi_networks` [{`name`, `bars`, `locked`, `can_join`, `saved`, `joined`}, …], joined and strongest first |
| | `bluetooth` {`state` ("off", "missing", "on" or "connected"), `name`, `devices` and `found` [{`id`, `name`, `kind` ("headphones" or "keyboard"), `connected`, `battery_percent`}, …], `adapters`, `job`, `result`} |
| | `clock` {`time`, `zone`, `offset_s`, `date`, `clock`, `set_by` (null, "chip", "internet", "gps", "phone", "radio" or "hand"), `set_at`, `job`, `result`}, `gps` {`state` ("off", "none", "looking" or "found"), `satellites`, `grid`, `lat`, `lon`}, `countries` and `time_zones` [{`value`, `label`}, …], the choices of two lists in settings.json |
| | `updates` {`ox62`, `ready` (null, or {`version`, `what`, `bytes`}), `restart` (null, or the version that starts next), `spare` (null, or {`version`, `settings_from`}), `checked`, `job`, `result`}, `versions` {`ox62`, `built`, `linux`, `spare`, `radio_firmware` {`version`, `right`, `ready` (its file is here), `unfinished`, `job`, `result`}} |
| | `backups` {`files` [{`id`, `where` ("card" or "usb"), `name`, `time`, `version`, `contents`, `bytes`}, …], `job`, `result`}, `faults` [{`id`, `time`, `part`, `why`, `version`, `bytes`}, …], `fault {id}` answers {`text`}, `card` {`free_bytes`, `total_bytes`, `recordings_bytes`, `pictures_bytes`, `lists_bytes`, `backups_bytes`, `faults_bytes`, `low`}, `temperature` {`celsius`}, `sleep` {`off_at`, `last_minute`} |
| Listen | `wifi_scan`, `save_report {note}` answers {`id`}: a report as `faults` has them, with the latest log of every service, also of the four starts before. Its `part` is "Saved by hand" and its `why` is the note. The newest three are kept |
| Change | `wifi_join {name, password, hidden}`, `wifi_button`, `wifi_stop`, `wifi_forget {name}`, `hotspot {on}`, `hotspot_show` answers {`name`, `password`, `address`, `square_code`}, `ssh {on}` |
| | `bluetooth_find`, `bluetooth_stop`, `bluetooth_pair {id}`, `bluetooth_connect {id, on}`, `bluetooth_remove {id}` |
| | `clock_set` with `date` ("2026-12-31"), `time` ("14:05"), or from the web page `unix_ms` and `round_trip_ms`, `clock_from_radio {on}` |
| | `update_check`, `update_install`, `update_stop` (the firmware's download too), `update_go_back`, `update_stay` (this version starts from now on, also after the older one was started by holding VOL), `firmware_install {write}` |
| | `backup_save`, `backup_restore {id}`, `backup_delete {id}`, `backup_add {name}`, `factory_reset {everything}`, `stay_on`, `switch_off`, `restart` |

- **What takes a while** answers at once. `job` is {`what`, `step`, `percent`, `left_s`} or part of that while it lasts, with `name` when it's about a network or a device, `try` and `tries` while joining, and `until` (UTC seconds) when it ends by itself, then `result` is {`what`, `ok`, `words`}. System has Display show the words, once, so nobody else has to.
- `firmware_install` gets Xiegu's file first. When its `result` is there and `ready` is true, `firmware_install {write: true}` writes it, for which Radio lets go of the chip. When `step` is "done" only Display and System are left running, and the chip cuts the power by itself.
- `ssh`, `firmware_install` and `factory_reset` are refused when the Web server asks. The SSH password only goes to Display's `code`, never through a door of System's.
- Backups are files in `/data/ox62/backups` that the Web server may read. For one from a computer, the Web server puts it in `/run/ox62` and gives its name to `backup_add`.
- A factory reset deletes the folders `web`, `mcp` and `messages` in `/data/ox62`. A service that keeps something about a person anywhere else has to say so here.
- **The clock** goes by the internet first, then a GPS, then the phone that has the web page open. For a time station System asks Digital, which has to have Listen `time_station_start` and `time_station_stop`, and Look `time_station`: null, or {`step` ("listening", "heard", "done" or "failed"), `hz`, `name`, `ahead_s` (how far the station is ahead of our clock), `words` when it failed}.
- **The sleep timer** says `last_minute` a minute before the end. Any button then has Display call `stay_on`.
- **Fault reports.** systemd starts `ox62-system --fault-report UNIT` when a service stops. Callsign, name, grid square, passwords, keys and network names are taken out before it's written down.
- System is the only one that may talk to NetworkManager, BlueZ, RAUC and systemd (`system/org.ox62.conf`). So it also starts and stops the tunnel when `tunnel.on` changes.

The apps' own services (Digital, Morse, Scanner, Antenna, Activity, Flights, Weather, Bands, Web, Mcp) are described at the top of their own source files.

## Trying it on a computer

`tests/run-here.sh BUILD-FOLDER` starts everything on a pretend radio, with the screen in a window or, with `--pictures FOLDER`, saved as files. It has a D-Bus of its own and a PipeWire of its own, with the radio's settings and the pretend radio as its sound card, and touches nothing else on the computer. It needs Python 3 with numpy, PipeWire, WirePlumber and dbus-daemon.

- It stays until Ctrl-C, or runs a command: `tests/run-here.sh build -- tests/whole/radio_test.py`. A program that crashes is started again, as systemd does, but in the end it counts as a failure.
- `tests/whole/ox62.py` asks a service or the pretend radio something: `ox62.py Radio look state`, `ox62.py Radio listen tune hz=7074000`, `ox62.py pretend press what=hand_mic seconds=2`.
- The programs find it through `OX62_BUS`, `OX62_ROOT` (`src/common/paths.hpp`), `OX62_CHIP` and `OX62_STREAM` (`src/radio/chip/link.hpp`), and `OX62_PICTURES` for the folder of `--pictures`.
- The pretend radio (`tests/pretend/radio.py`) is strict on purpose. Anything that would harm a real radio or send when it mustn't is a breach, and makes the run fail. What was sent is in `on-air.wav` and `on-air.jsonl` in the folder of `--logs`. `ctest` runs all of it too, and keeps these in `tests/logs` in the build folder.
