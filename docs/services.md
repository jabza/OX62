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

- Arguments and answers are JSON. Fields are lower case with underscores and end in their unit: `hz`, `dbm`, `db`, `watts`, `percent`, `ms`, `s`. Times are seconds since 1970 in UTC, named `time`. Modes are `lsb usb lsb-d usb-d cw cw-r am sam fm wfm`.
- A refusal is a `Refused` with one plain sentence, because it may be shown to a person as it is.
- For something big, like a list, `Changed` leaves the value out and whoever follows it asks again.
- `src/common/bus.hpp` does all of this. Nothing else in OX62 talks to D-Bus directly, apart from the System service, which also talks to NetworkManager, BlueZ, RAUC and systemd.

## Two things that don't go over D-Bus

- **The spectrum**: Radio writes each line to `/run/ox62/spectrum` (`src/common/ring.hpp`), in dBm, already corrected for PRE, ATT, RF gain and zoom.
- **Sound**: PipeWire. `ox62.radio` is what the receiver hears after the filter and before the volume, 48 kHz mono. `ox62.speaker` plays to the person. `ox62.send` goes on the air, and is only heard there while Radio is sending for someone. The Screen tab's video comes from Display as `ox62.screen`.

## Settings

Everything a person can set lives in the Settings service, under a name like `radio.agc`. `data/settings.json` lists every one with its kind, range, start value, words and place in the menus. Display and the web page draw their Settings pages from that file.

- To change one, ask Settings. The service whose job it is follows it. Nothing else keeps its own copy on the card.
- Settings tells everyone at once and writes to the card a second later, so a knob turned quickly is one write.
- Where you're tuned isn't a setting. Radio owns it and has Settings keep it.
- Passwords and keys are never on Look. They are read through the Change door.

`src/common/settings.hpp` is the shared way to follow them.

## Who is in charge of the radio

Radio decides this in one place, so every other service only has to ask.

- **The person** is whoever is in control: at the radio, or one web page. `take_control` moves it. Any real button, knob, key or microphone press brings it back to the radio at once.
- **Borrowing.** An app or MCP that needs its own frequency, mode or filter calls `borrow`. While it lasts, what it changes is laid over the person's own settings. When it ends, however it ends, the radio is back as the person had it, with anything they changed meanwhile. It ends when the borrower says so, when its program ends, or, for MCP, as soon as a person touches anything.
- **Sending** is a lease too. It ends when the sender says so, when its program ends, when `hold_ms` passes without a renewal, when `at_most_s` is up, when RX only comes on, and when the radio chip stops answering.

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

Each is one single-threaded loop (`src/common/loop.hpp`). Work that takes long, like decoding, runs in a thread of its own and hands its result back with `post()`.

### Radio

**Look**

| What | Value |
|---|---|
| `state` | `vfo` ("A"), `vfos` {"A": {`hz`, `mode`}, "B": …}, `hz`, `mode`, `band` ("20m", "airband", "fm" or empty), `bands_part` ("cw", "dig", "phone", "beacon", "broadcast" or empty), `step_hz`, `low_hz`, `high_hz` (the filter), `preset` (1 to 3, 0 when changed by hand), `rit_hz`, `xit_hz`, `split`, `locked`, `muted`, `span_hz`, `can_send` (null, or the sentence that says why not), `sending` (null, or {`why`, `by`, `name`, `since`}), `borrowed` (null, or {`by`, `why`}), `control` {`who`: "radio" or "web", `name`} |
| `meter` | `dbm`, `peak_dbm`, `squelched`; while sending `watts`, `swr`. About 10 a second |
| `power` | `percent`, `volts`, `plugged_in`, `charging`, `minutes_left` (null when not known), `steady` (false until it can be trusted) |
| `chip` | `firmware`, `expected` (true or false), `answering` |
| `atu` | `tuning`, `swr`, `result` (null, "matched", "no_match", "did_not_start") |
| `bands` | Every stop on the BAND buttons and the ham bands' edges and parts |

**Listen**

| Action | Arguments | |
|---|---|---|
| `tune` | `hz`, and if wanted `mode`, `vfo` | Without a mode, the usual one when crossing into a different part |
| `nudge` | `clicks`, `fast` | The big knob: whole steps, landing on a multiple of the step |
| `rit` | `hz` | Forgotten when you tune somewhere else |
| `step` | `by` (1 or -1) | The FST button |
| `lock` | `on` | |
| `mute` | `on` | |
| `mode` | `mode` | |
| `band` | `by` (1 or -1) or `name` | Where you last were on it |
| `vfo` | `use` ("A", "B", "other") or `copy` true | |
| `filter` | `preset`, or `low_hz` and `high_hz` | |
| `receive` | any of the receiving settings, by name: `radio.agc`, `radio.nr`, … | Only while borrowing. Everyone else changes the setting |
| `borrow` | `why`, `vfo` ("B" to work there), `speaker` (false for quiet), `touch` ("end" or "share"), `no_sending` | |
| `give_back` | `stay` true to leave the frequency and mode where they are | |
| `take_control` | `name` | From the Web server only |
| `touched` | | From Display: a person is at the radio |

**Change**: `firmware_mode {on}` lets go of the chip so System can update its firmware.

**Send**

| Action | Arguments | |
|---|---|---|
| `start` | `why` ("talk", "message", "digital", "antenna", "usb"), `sound` ("mic" or "linux"), and if wanted `name`, `hold_ms`, `at_most_s`, `watts` | Answers {`id`} |
| `hold`, `stop` | `id` | |
| `morse` | `text`, `wpm` if not the setting | Keys the text itself, as the timing can't go over D-Bus. `morse` on Look says how far it is |
| `morse_stop` | | |
| `tune_atu` | | |

Radio itself checks RX only, TX allowed, the power limits, the antenna protection and, for the Web server's user, that `web.transmit` is on.

### Settings

| Door | What |
|---|---|
| Look | `settings` (all of them; `Changed` carries only the ones that changed), `memories` |
| Listen | `memory_add {hz, mode, name}` |
| Change | `set {name: value, …}` (all or none), `reset {prefix}`, `secret {name}`, `set_secret {name, value}`, `memory_change {id, …}`, `memory_delete {id}`, `memory_move {id, to}`, `place {…}` (from Radio), `export`, `import` |

### Logbook

| Door | What |
|---|---|
| Look | `contacts {search, since, limit, offset}`, `contact {id}`, `summary {by}`, `heard {search, mode, since, limit, offset}`, `heard_map` |
| Listen | `heard_add [{call, grid, hz, mode, dbm or snr, time, text}, …]` |
| Change | `contact_add`, `contact_change`, `contact_delete`, `heard_clear`, `export_adif` |

### Stations

| Door | What |
|---|---|
| Look | `here` (the name of what the radio is tuned to), `name {hz}`, `names {from, to, kinds, max}`, `local`, `countries`, `global`, `special`, `aircraft`, `activity`, `place`, `find_town {text}`, `country_of {calls}`, `birdies`, `lists` |
| Listen | `spots [{…}]` (from Activity) |
| Change | `update_lists`, `add_birdies`, `clear_birdies` |

### Sound

| Door | What |
|---|---|
| Look | `state` {`recording`, `playing`, `output`}, `recordings`, `messages` |
| Listen | `record`, `record_stop`, `play {file}`, `play_stop`, `beep {kind}` |
| Change | `recording_delete {file}`, `message_record {n}`, `message_change {n, …}` |
| Send | `message_send {n}`, `message_stop` |

### Display

| Door | What |
|---|---|
| Look | `state` {`screen`, `app`} |
| Listen | `press {key, how, may_send}` and `turn {knob, clicks}` from the Screen tab, `code {kind, code, name, seconds}` to show a code, `tell {text, kind}` for a small message |

A press from the Screen tab carries `may_send`, which the Web server sets from the Transmit setting. Without it, nothing that press leads to can use the Send door.

### System

| Door | What |
|---|---|
| Look | `network`, `wifi_networks`, `bluetooth`, `clock`, `gps`, `updates`, `card`, `versions`, `faults` |
| Listen | `wifi_scan` |
| Change | `wifi_join`, `wifi_button`, `wifi_forget`, `hotspot {on}`, `bluetooth_find`, `bluetooth_pair`, `bluetooth_remove`, `clock_set`, `clock_from_radio`, `update_check`, `update_install`, `update_go_back`, `firmware_install`, `backup_save`, `backup_restore`, `factory_reset`, `ssh {on}`, `switch_off`, `restart` |

The apps' own services (Digital, Morse, Scanner, Antenna, Activity, Flights, Weather, Bands, Web, Mcp) are described at the top of their own source files.

## Trying it on a computer

`tests/run-here.sh` starts everything on a pretend radio, with the screen in a window or, with `--pictures FOLDER`, saved as files.
