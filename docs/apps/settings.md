# Settings

**Its reason:** one place for everything that has no button or knob of its own.

**The list is `data/settings.json`**: 50 settings on five pages of ten, 36 of them with more inside. `spec/settings.json` next to this file is the first draft, with older names: don't build from it. Display and the web page draw from the list and hold none of their own. The tables at the end say the same in words, with what each does on the radio. Word numbers are those of `maps/radio-chip.md`. Nothing here has run on a real X6200.

## 1. Reading settings.json

The fields are in `docs/services.md`, "What an entry in settings.json says", and only those that apply are there. The ones used most: `name`, `label`, `help`, `kind`, `start`, `choices` ([{`value`, `label`}]), `owner` (the service that acts on it), `inside`. A line with anything in `inside` has the arrow (›).

| Kind | Stored as | Drawn as | Inner ring | Press | Button 3 in a submenu |
|---|---|---|---|---|---|
| `switch` | true or false | switch, 54 x 27 | right on, left off | flips it, or opens the submenu | Turn on, or Turn off |
| `slider` | number | slider 112 x 9 with a 20 px knob, then the value | one step; 5 steps a click when turned fast, if it has more than 50 | nothing | empty |
| `list` | the choice's `value` | the choice; arrows either side when chosen | next or last choice, stops at the ends | next choice, or opens the submenu. Over 6 choices: opens them as a list | Change, or Open |
| `text` | text. With `entry` "frequency", Hz as a number, 0 for none | the value, or "None" | nothing | opens the keyboard or number pad | Type |
| `action` | nothing | what `shows` or `look` says | nothing | does it | its `button` |
| `info` | nothing | what `shows` or `look` says | nothing | opens its card or list, if it has `opens` | Open, or empty |
| `submenu` | nothing | what `shows` says | nothing | opens it | only on a page, where no button is free |

**One pattern for everything that can be on or off** (owner, 31 December: "we want things to be cohesive and consistent"): the row on the page has its name at the left, what matters about it now ("2 devices", "1 connection", "Home Wi-Fi"), its switch, and the arrow when there's more inside. The first row inside is **On**, the same switch. Lists of what is let in are **Devices** or **Connections**, with **Remove all** under them. A switch over a set of sliders is **Tone on**.

Only where needed:

| Field | Means |
|---|---|
| `same` | The row's own switch or list, shown again as the first line inside. One setting, one key |
| `tab` | Which of the submenu's tabs it's on. Tab names are buttons, in the order they first appear: two on 2 and 4, three on 2 to 4 |
| `modes` | Only shown while the radio is in one of these modes |
| `words` | Words in place of a number: 0 is "Never", "Auto", "Off" |
| `middle` | The slider fills from the middle |
| `show_as` | "s": stored in ms, shown in seconds. "MHz": stored in Hz |
| `shows`, `shows_when`, `changed`, `look` | What the row says: words with other settings' values in them, or a service's Look and field |
| `needs` | Usable only while another setting has this value. Else dimmed, and `else` is the message |
| `more` | More choices are found while running, and follow the fixed ones |
| `kept` false | Not written to the card. Back to its start value after a restart |
| `secret` | Shown as dots. Read with Settings Change `secret`, never on Look |
| `pattern`, `entry` | What may be typed, and with which pad |
| `at_radio` | Can't be changed from the web page (section 6). "off": it may be turned on there, but not off |
| `no_default` | The Default button is empty |
| `button` | The word for an action on button 3 (section 4) |
| `do`, `opens`, `ask` | What the action calls (service, door, action), what it opens, and the question first. A switch with `do` isn't kept here: its service has the value |
| `receive` | MCP may change it while it borrows the radio |
| `hidden_until` | Not shown yet: Language, until there's a second one, and whatever waits for a part that isn't built |

A number shows as many decimals as its step has. The keys of `submenu`, `action` and `info` lines are names for the program, not stored settings.

## 2. The screens

A page. The top panels stay. No frequency bar.

```
+------------------------------------------------------------------------------+
| (bulb) Lights ---------------------    (chart) Signals -------------------   |
| [Brightness             ====O-- 70% ]   Waterfall                   Auto >   |
|  Button lights                   On     Spectrum               One third >   |
|  When left alone      Rain, 5 min >     Freq. line        3 pixels (on ) >   |
| (palette) Look --------------------     Marks                     All on >   |
|  Theme                     Matrix >     Sound view                 (off) >   |
|  Status bar            S units, % >                                          |
+---------------+---------------+--------------+---------------+---------------+
|     Radio     |    Transmit   |  (Display)   |    Connect    |     System    |
+---------------+---------------+--------------+---------------+---------------+
```

A submenu:

```
+------------------------------------------------------------------------------+
| Display > Waterfall                                            Lines a second|
|                                                                              |
|  Contrast              ===O--- Auto     Moves as you tune            (on )   |
|  Level                 ===O--- Auto     Smooth scrolling             (on )   |
| [Speed                 <  Normal  > ]   Zoom in on Morse               Off   |
|  View                       Centred                                          |
+---------------+---------------+--------------+---------------+---------------+
|      Back     |      (2D)     |    Change    |       3D      |    Default    |
+---------------+---------------+--------------+---------------+---------------+
```

A list inside a submenu, also used for devices, connections, faults, countries and time zones:

```
+------------------------------------------------------------------------------+
| Connect > Wi-Fi > Networks                              Looking for more...  |
|..............................................................................|
| [  Home Wi-Fi               ||||   (lock)   Joined                         ] |
|    Garden                   |||    (lock)   Saved                            |
|    Phone                    ||     (lock)                                    |
|    Cafe                     |      open                                      |
|                                                                              |
|..............................................................................|
+---------------+---------------+--------------+---------------+---------------+
|      Back     |               |  Disconnect  |     Forget    |               |
+---------------+---------------+--------------+---------------+---------------+
```

| Part | Where, on 800 x 480 | Colour |
|---|---|---|
| Two columns | left 12, right 406, each 382 wide. Rows 50 high, 6 between. Page from y 68, submenu from y 112 | `row`, `row_border` |
| Group heading | 24 high: icon 18, name 17 px, a thin line to the edge | `accent`, `text_dim`, `dialog_border` |
| Name | 16 from the row's left, 20 px, up to 21 letters | `text` |
| Value | right-aligned, 14 from the row's right, before the arrow | `text_soft`. Off or None: `text_mute` |
| The chosen row | | `sel_bg`, `sel_border`, `sel_text` |
| While the ring changes it, and 1 s after | frame and arrows | `edited` |
| Dimmed row | | `btn_off_text` |
| Title line, submenu | y 87: page, arrow, name at the left; the chosen row's help at the right, 17 px, up to 54 letters | `text_mute`, `text_value`, `text_dim` |
| List | y 112 to 418, 10 rows of 30, 776 wide. Name 28, second column 300, third 380 | `text`, `text_dim` |

- A page shows no help lines; the web page has room and does.
- Inside, lines fill the left column first, then the right, the larger half on the left. Never more than 12 on a tab.
- A row's text that is too long is cut with "...", the value first.

## 3. How changes happen

1. The knob turns. Display asks Settings: `set {name: value}`. The row moves at once.
2. Settings checks kind, range, choice and pattern, tells everyone, and writes to the card a second after the last change.
3. The owner follows it. Radio writes the word to the chip within 20 ms. "Now" is the rule for every setting; the tables name the few that need longer.
4. If Settings refuses, the row goes back and the sentence shows as a message.

- **Default** sends the shown tab's `start` values in one `set`. It leaves alone: actions, `secret` ones and `same` switches. The button reads **Undo** until you change something or leave. Don't use `reset {prefix}` for this: `display.spectrum` would also take the theme's colours.
- **The big knob and volume** go on working. Settings never borrows the radio, so you hear each change.
- **Filters** shows the mode you're in, and follows if you change it.

### 3.1 Speed-up

`dt` is ms per click, `k` = 5 + 5 x "Speed-up starts". Normal: 2^(0.5 + k / 2dt), at most 6. Strong: 2^(0.5 + k / dt), at most 15. Clicks times that, whole steps. The first click after a rest counts as one. From OpenX6X00 `src/screen_main.c`.

### 3.2 A tuner of your own

The built-in tuner sets its own power, so Tuner power and Tuner time can't change it. They're for a tuner outside the radio:

| ATU button | Held |
|---|---|
| ATU on | The built-in tuner finds a match, as stock |
| ATU off | A steady carrier at Tuner power, for at most Tuner time. Message, staying: "Sending 2.5 W for your own tuner. Press ATU to stop." Any button stops it. After: "Stopped. For the built-in tuner, press ATU first." |

The carrier is Radio Send `start {why: "antenna", sound: "linux", watts, at_most_s}` in USB-D with the dial moved down by the tone, put back after.

### 3.3 Split and the microphone

The chip ignores split, so Linux moves the frequency while it sends. It can't for the hand mic, VOX and the KEY jack. With the two VFOs up to 1500 Hz apart Radio does it with XIT. Further apart, once when Split comes on or the gap grows past it: "The hand mic and the Morse key will send on VFO A. Set VFO B within 1.5 kHz." The SPL tag stays `warn` until it's right.

## 4. The five buttons and the knobs

| Where | 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|
| A page | Radio | Transmit | Display | Connect | System |
| A submenu | Back | | what a press does | | Default, or Undo |
| A submenu with two tabs | Back | first tab | what a press does | second tab | Default, or Undo |
| A submenu with three tabs | Back | first tab | second tab | third tab | Default, or Undo |
| Networks | Back | | Join, or Disconnect | Forget | |
| Devices | Back | | Connect, or Disconnect | Remove | |
| Find new | Back | Look again | Pair | | |
| Devices, Connections | Back | | Remove | | |
| A list of choices, such as Country, Time zone or Keyboard layout | Back | | Choose | | |
| Licences | Back | | Open | | |
| What it did, Fault reports | Back | | | | |

**What a press does** in a submenu is in section 1. A dimmed row dims it, with the row's reason. An action says its own word:

| Action | Button 3 |
|---|---|
| Learn a USB key, Router button (WPS) | Start |
| Hidden network, Find by town | Type |
| Square code, Show the code, Show the password | Show |
| Find new | Search |
| Remove all | Remove |
| Set from radio | Listen |
| Check for updates | Check |
| OX62, Radio firmware | `care.md` 1 and 2 |
| Go back a version | Go back |
| Station lists | Update |
| Save now | Save |
| Bring back, First set-up again | Open |
| Settings only, Everything | Reset |

- **Outer ring** chooses: down the left column, then the right. It stops at both ends. **Inner ring** changes. In Country and Time zone it jumps to the next first letter; in other lists it does nothing.
- **Press** as in section 1. In a list it's button 3.
- **Hold** does nothing. **BAND, mode, A/B, FST, ATU** do their usual job.
- **APP** goes to the apps menu from anywhere, **GEN** to the main screen. Settings opens on the page you last used, on its first row.

## 5. What some entries open

### 5.1 Wi-Fi

**Networks:** strongest first, "Joined" and "Saved" ones on top. Columns: name, bars (4), lock or "open", state. Names are shown as text only, and a nameless one isn't listed. It looks again every 10 s while open.

| Step | Words |
|---|---|
| Join, locked and not saved | Keyboard "Password for Home Wi-Fi", 8 to 63 letters. Too short: "A Wi-Fi password has at least 8 letters." |
| Joining | In the row: "Joining", then "Try 2 of 3". Up to 3 tries of 20 s |
| Joined | "Joined Home Wi-Fi." |
| Refused, or no secrets | "Couldn't join. Check the password, or move closer." The password isn't kept |
| No answer, or dropped | "The router didn't answer. Move closer and try again." |
| Not found | "That network isn't in range." |
| No address | "Joined, but the router gave no address." |
| Anything else | "Couldn't join Home Wi-Fi." |
| Forget | Question: "Forget Home Wi-Fi? You'll need the password again." Cancel, Forget |
| List empty | "No networks found yet." No adapter: "This radio's Wi-Fi isn't working." |

**Router button (WPS):** a card, "Now press the WPS button on your router.", a bar for 2 minutes, Cancel. Ends with "Joined Home Wi-Fi." or "The router didn't answer. Join with the password instead."
**Turning Wi-Fi off from a web page that uses it** asks first: "You'll lose this page. Turn Wi-Fi off?"

### 5.2 Bluetooth

**Find new** looks for 30 s. Columns: name, kind (Headphones, Keyboard). Other kinds aren't listed. Pair: headphones need nothing more; a keyboard shows a card, "Type 123456 on the keyboard, then press Enter." Ends with "Connected to Headphones." or "It didn't answer. Put it in pairing mode and try again."
**Devices** connects a known one by itself when it turns up. Remove asks: "Remove Headphones?"

### 5.3 Birdie search

No longer in Settings: it's the Birdies app, `birdies.md` (owner, 31 December). Only Display, Marks, Birdies stays here.

### 5.4 Learn a USB key

Card: "Press the dot paddle.", then "Press the dash paddle.", then "Saved." Cancel at button 1. Nothing plugged in: "Plug the key in first." 10 s without a press: "Nothing came in." The same one twice: "That was the same paddle. Try again." Display stores the device and both codes in `morse.usb_key`. **Radio reads that device itself** and keys from it: the timing can't go over D-Bus.

### 5.5 Cards and lists of facts

| Entry | Shows |
|---|---|
| Versions | OX62 1.0.1 / Built 31 Jan 2027 / Linux 6.18 / Radio firmware 1.0.8 / Spare copy: OX62 1.0.0 |
| Battery | 8.1 V, 80% / Charging, or On battery / Plugged in: 13.6 V. Under 12.0 V in `warn`: "too low to keep it full" |
| Card space | Recordings, Pictures, Station lists and maps, Fault reports, Free. Under 500 MB free in `warn`. Once a start: "The card is nearly full. Delete some recordings." |
| Fault reports | When, which part, one line of what. The newest 10, at most 5 MB |
| What it did | Time, connection, what it asked for, result |
| Licences | Each part and its licence. Open: the full text, the outer ring scrolls |

## 6. On the web page

The same pages from the same file, one column on a phone. Differences:

- Each line shows its help text. A slider is a real slider, a list a drop-down, text a box.
- **What lets the radio send more is changed only at the radio** (`at_radio`): Transmit, RX only and Trainer to off, TX allowed, SSH, the radio firmware, and Factory reset. On the page they show their value and "Change this at the radio." Settings itself refuses them from the Web server's user, so it doesn't depend on the page. Presses from the Screen tab get the same answer.
- From away, Networks, Hotspot, Network, Away from home and Remove all are shown but not changeable: a slip would lock you out.
- Fault reports and backups can be downloaded there, and a backup brought back from a file.

## 7. Empty, waiting and error

| When | Words |
|---|---|
| Settings service restarting | Rows keep their values. A change: "Settings is restarting. Try again." |
| A value nobody has reported yet | "..." in `text_mute` |
| Radio chip silent | Radio and Transmit settings can still be changed, and go to the chip when it answers |
| No internet, for something that needs it | "This needs the internet." |
| Callsign empty where one is needed | The message of that app |

## 8. Settings with no line here

They belong to the front buttons and knobs. Same service, same rules, and in the backup.

`radio.agc` (auto, slow, fast, off), `radio.pre`, `radio.att`, `radio.atu`, `radio.nr`, `radio.nr_strength`, `radio.nb`, `radio.nb_strength`, `radio.notch`, `radio.volume` (0 to 100, starts at 30), `radio.squelch`, `radio.rf_gain`, `transmit.watts`, `radio.zoom`, `morse.wpm` (18), `morse.key` (straight, paddle; starts on paddle), `morse.tone_hz` (600), `morse.tone_volume` (30), `morse.break_in_ms` (200), `morse.usb_key`, `display.waterfall`, `display.settings_page`, `display.last_app`, `system.setup_done`. What an app remembers isn't a setting: each service keeps it with Settings `keep {name, value}`, under its own name (docs/services.md).

RIT, XIT, Split, the lock and mute are forgotten at a restart, so the radio never starts up sending somewhere unexpected.

## 9. It never

Borrows the radio (but for Set from radio), shows a password without being asked, has a Save button, has a second page of buttons, or changes something you didn't touch.

## 10. From OpenX6X00

- **As it is:** the steps and speed-up, the filter edges as a starting point, the 3D numbers, the transverter's From, To and Shift, the way birdies are found, the reasons a Wi-Fi join fails, the 15 keyboard layouts.
- **Refined:** 12 tabs of long lists are five pages that fit. Every value changes on the spot. Switches look like switches. Help says what a setting is for, not how it works. The words are for people who don't know the jargon.
- **Left out:** colour of each part of the screen (a theme does it), PA bias, register 32 and the TX range list (dangerous, or never needed), front-key jobs (they're fixed), voice announcements, all accounts for services OX62 doesn't have.

## 11. To prove on a real radio

The tone sliders (words 35 to 37), compression levels, AGC hang (word 27 bit 12), the band switches behind RX only, WPS, a second Wi-Fi adapter, the headset microphone, and whether Speaker off also silences what's in the side socket.

## 12. Every setting

Bold is a row on the page; the lines under it are inside. "Now" unless it says otherwise.

### Radio

| Setting | Key | Kind | Values | Starts as | What it does, and how |
|---|---|---|---|---|---|
| **Band buttons** | `radio.band_buttons` | list | `ham` Ham bands, `all` All bands | Ham bands | `bands` on Look then also holds medium wave and the shortwave broadcast bands between the ham bands, in order of frequency |
| **Tuning knob** › | `radio.tuning` | submenu | Shows "Speed-up on" or "Speed-up off" |  |  |
| Voice step | `radio.step_voice_hz` | list | 10, 100, 500 Hz, 1, 5, 10, 25, 100 kHz | 100 Hz | The same value FST changes while you are in this mode |
| Morse step | `radio.step_morse_hz` | list | the 8 steps | 100 Hz | The same value FST changes while you are in this mode |
| Digital step | `radio.step_digital_hz` | list | the 8 steps | 100 Hz | The same value FST changes while you are in this mode |
| AM step | `radio.step_am_hz` | list | the 8 steps and 9 kHz | 5 kHz | The same value FST changes while you are in this mode |
| Airband step | `radio.step_airband_hz` | list | the 8 steps | 25 kHz | The same value FST changes while you are in this mode |
| FM step | `radio.step_fm_hz` | list | the 8 steps | 10 kHz | The same value FST changes while you are in this mode |
| FM radio step | `radio.step_fm_radio_hz` | list | the 8 steps | 100 kHz | The same value FST changes while you are in this mode |
| Speed-up | `radio.speed_up` | list | `off` Off, `normal` Normal, `strong` Strong | Normal | OpenX6X00's formula, 3.1 above. None for steps over 5 kHz |
| Speed-up starts | `radio.speed_up_after` | slider | 1 to 5, step 1 | 3 | `onset` in the formula |
| Step follows zoom | `radio.step_follows_zoom` | switch |  | off | One place down the list of steps for every doubling of the zoom, never under 10 Hz. The stored step stays |
| **Transverter** › | `transverter.1.on` | switch |  | off | `hz` everywhere is the frequency on the air. The chip gets `hz` less the shift. Each filled-in one adds a stop to the BAND buttons |
| *First* From | `transverter.1.from_hz` | text | 0.1 to 10500 MHz, kept in Hz | 144.000 MHz | Part of the range it covers |
| *First* To | `transverter.1.to_hz` | text | 0.1 to 10500 MHz, kept in Hz | 146.000 MHz | As above. Ranges may not overlap: "The two overlap." |
| *First* Shift | `transverter.1.shift_hz` | text | 0.1 to 10500 MHz, kept in Hz | 116.000 MHz | From and To less this must be 0.1 to 55 MHz, or it is refused: "The radio itself can't tune there." |
| *First* Highest power | `transverter.1.max_watts` | slider | 0.1 to 5 W, step 0.1 | 0.5 W | Word 15 bits 8-15 is held to this inside the range |
| *Second* On | `transverter.2.on` | switch |  | off | As the first one's |
| *Second* From | `transverter.2.from_hz` | text | 0.1 to 10500 MHz, kept in Hz | empty | Part of the range it covers |
| *Second* To | `transverter.2.to_hz` | text | 0.1 to 10500 MHz, kept in Hz | empty | As above. Ranges may not overlap: "The two overlap." |
| *Second* Shift | `transverter.2.shift_hz` | text | 0.1 to 10500 MHz, kept in Hz | empty | From and To less this must be 0.1 to 55 MHz, or it is refused: "The radio itself can't tune there." |
| *Second* Highest power | `transverter.2.max_watts` | slider | 0.1 to 5 W, step 0.1 | 0.5 W | Word 15 bits 8-15 is held to this inside the range |
| **Side socket** | `radio.side_socket` | list | `headphones` Headphones, `speaker` Speaker | Headphones | Word 21 bit 5: 1 headphones, 0 speaker |
| **Mic buttons** › | `mic.menu` | submenu | Shows the three short jobs, "PRE, NR, Filter" |  |  |
| F1 | `mic.f1` | list | the 12 jobs | PRE | Display reads the key from the stream and does the job. Codes: radio-chip.md 5.4 |
| F2 | `mic.f2` | list | the 12 jobs | NR | Display reads the key from the stream and does the job. Codes: radio-chip.md 5.4 |
| F3 | `mic.f3` | list | the 12 jobs | Filter | Display reads the key from the stream and does the job. Codes: radio-chip.md 5.4 |
| F1 held | `mic.f1_held` | list | the 12 jobs | None | Display reads the key from the stream and does the job. Codes: radio-chip.md 5.4 |
| F2 held | `mic.f2_held` | list | the 12 jobs | None | Display reads the key from the stream and does the job. Codes: radio-chip.md 5.4 |
| F3 held | `mic.f3_held` | list | the 12 jobs | None | Display reads the key from the stream and does the job. Codes: radio-chip.md 5.4 |
| Up and down | `mic.up_down` | list | `tune` Tune, `band` Band, `memories` Memories, `volume` Volume | Tune | One click of the big knob, one BAND press, the next Memory, or volume by 2 |
| **Filters** › | `filter.menu` | submenu | Shows "Default", or "Changed" when any of this mode's presets was changed. Holding DFL opens it |  |  |
| *lsb/usb* Default from | `filter.voice.1.low_hz` | slider | 0 to 6000 Hz, step 50 | 100 Hz | Word 30, at once if this preset is in use. The two edges stay 50 Hz apart |
| *lsb/usb* Default to | `filter.voice.1.high_hz` | slider | 50 to 6000 Hz, step 50 | 2600 Hz | As above |
| *lsb/usb* DX from | `filter.voice.2.low_hz` | slider | 0 to 6000 Hz, step 50 | 200 Hz | Word 30, at once if this preset is in use. The two edges stay 50 Hz apart |
| *lsb/usb* DX to | `filter.voice.2.high_hz` | slider | 50 to 6000 Hz, step 50 | 2400 Hz | As above |
| *lsb/usb* Crowded from | `filter.voice.3.low_hz` | slider | 0 to 6000 Hz, step 50 | 300 Hz | Word 30, at once if this preset is in use. The two edges stay 50 Hz apart |
| *lsb/usb* Crowded to | `filter.voice.3.high_hz` | slider | 50 to 6000 Hz, step 50 | 2100 Hz | As above |
| *lsb-d/usb-d* Default from | `filter.digital.1.low_hz` | slider | 0 to 6000 Hz, step 50 | 50 Hz | Word 30, at once if this preset is in use. The two edges stay 50 Hz apart |
| *lsb-d/usb-d* Default to | `filter.digital.1.high_hz` | slider | 50 to 6000 Hz, step 50 | 3150 Hz | As above |
| *lsb-d/usb-d* PSK from | `filter.digital.2.low_hz` | slider | 0 to 6000 Hz, step 50 | 1250 Hz | Word 30, at once if this preset is in use. The two edges stay 50 Hz apart |
| *lsb-d/usb-d* PSK to | `filter.digital.2.high_hz` | slider | 50 to 6000 Hz, step 50 | 1750 Hz | As above |
| *lsb-d/usb-d* WSPR from | `filter.digital.3.low_hz` | slider | 0 to 6000 Hz, step 50 | 1400 Hz | Word 30, at once if this preset is in use. The two edges stay 50 Hz apart |
| *lsb-d/usb-d* WSPR to | `filter.digital.3.high_hz` | slider | 50 to 6000 Hz, step 50 | 1600 Hz | As above |
| *cw/cw-r* Default width | `filter.morse.1.width_hz` | slider | 50 to 2000 Hz, step 50 | 500 Hz | Word 30: the key tone less and plus half of it |
| *cw/cw-r* Crowded width | `filter.morse.2.width_hz` | slider | 50 to 2000 Hz, step 50 | 250 Hz | Word 30: the key tone less and plus half of it |
| *cw/cw-r* Weak width | `filter.morse.3.width_hz` | slider | 50 to 2000 Hz, step 50 | 150 Hz | Word 30: the key tone less and plus half of it |
| *am/sam* Default width | `filter.am.1.width_hz` | slider | 2000 to 12000 Hz, step 500 | 8000 Hz | Word 30: minus half to plus half |
| *am/sam* Crowded width | `filter.am.2.width_hz` | slider | 2000 to 12000 Hz, step 500 | 5000 Hz | Word 30: minus half to plus half |
| *am/sam* Weak width | `filter.am.3.width_hz` | slider | 2000 to 12000 Hz, step 500 | 4000 Hz | Word 30: minus half to plus half |
| *fm* Default width | `filter.fm.1.width_hz` | slider | 4000 to 15000 Hz, step 500 | 8000 Hz | Word 30: minus half to plus half |
| *fm* Narrow width | `filter.fm.2.width_hz` | slider | 4000 to 15000 Hz, step 500 | 6000 Hz | Word 30: minus half to plus half |
| *fm* Weak width | `filter.fm.3.width_hz` | slider | 4000 to 15000 Hz, step 500 | 5000 Hz | Word 30: minus half to plus half |
| *wfm* Default width | `filter.fm_radio.1.width_hz` | slider | 4000 to 16000 Hz, step 1000 | 16000 Hz | Word 30: minus half to plus half |
| *wfm* Crowded width | `filter.fm_radio.2.width_hz` | slider | 4000 to 16000 Hz, step 1000 | 8000 Hz | Word 30: minus half to plus half |
| *wfm* DX width | `filter.fm_radio.3.width_hz` | slider | 4000 to 16000 Hz, step 1000 | 6000 Hz | Word 30: minus half to plus half |
| **AGC fine-tune** › | `radio.agc_fine` | submenu | Shows "Normal", or "Changed" |  |  |
| Hang time | `radio.agc_hang` | slider | 0 to 3000 ms, step 100; 0 = "Off" | Off | 0: word 28 = 1000 for Slow, word 27 bit 12 = 0, as OpenX6X00 runs. Above 0: word 28 = this and bit 12 = 1, for Slow only. Fast is always word 28 = 100 |
| Knee | `radio.agc_knee_db` | slider | −100 to 0 dB, step 5 | −60 dB | Word 27 bits 0-7 |
| Slope | `radio.agc_slope_db` | slider | 0 to 10 dB, step 1 | 6 dB | Word 27 bits 8-11 |
| Auto for voice | `radio.agc_auto_voice` | list | `slow` Slow, `fast` Fast | Slow | Which of the two values goes in word 28 |
| Auto for Morse | `radio.agc_auto_morse` | list | `slow` Slow, `fast` Fast | Fast | As above |
| Auto for digital | `radio.agc_auto_digital` | list | `slow` Slow, `fast` Fast | Fast | As above |
| Auto for AM and FM | `radio.agc_auto_am_fm` | list | `slow` Slow, `fast` Fast | Slow | As above |
| **Noise and notch** › | `radio.noise` | submenu | Shows "Auto" or "By hand". Holding DFN opens it |  |  |
| Blanker width | `radio.nb_width` | slider | 0 to 100, step 1 | 10 | Word 23 bits 8-15 |
| Notch | `radio.notch_kind` | list | `auto` Automatic, `hand` By hand | Automatic | Word 24 bits 24-25 while Notch is on: 2 automatic, 1 by hand. 0 while it is off |
| Notch frequency | `radio.notch_hz` | slider | 100 to 3000 Hz, step 10 | 1000 Hz | Word 24 bits 0-11 |
| Notch width | `radio.notch_width_hz` | slider | 10 to 100 Hz, step 5 | 50 Hz | Word 24 bits 12-23 |
| **Tone and levels** › | `sound.menu` | submenu | Shows "Normal", or "Changed" |  |  |
| *Tone* Tone on | `sound.tone` | switch |  | on | Word 35 bit 25. With all five at 0 Radio writes 0 in the whole word |
| *Tone* 300 Hz | `sound.tone_300_db` | slider | −10 to 10 dB, step 1 | 0 dB | Word 35, 5 bits, signed |
| *Tone* 700 Hz | `sound.tone_700_db` | slider | −10 to 10 dB, step 1 | 0 dB | Word 35, 5 bits, signed |
| *Tone* 1200 Hz | `sound.tone_1200_db` | slider | −10 to 10 dB, step 1 | 0 dB | Word 35, 5 bits, signed |
| *Tone* 1800 Hz | `sound.tone_1800_db` | slider | −10 to 10 dB, step 1 | 0 dB | Word 35, 5 bits, signed |
| *Tone* 2300 Hz | `sound.tone_2300_db` | slider | −10 to 10 dB, step 1 | 0 dB | Word 35, 5 bits, signed |
| *FM tone* Tone on | `sound.fm_tone` | switch |  | on | Word 36 bit 25. With all five at 0 Radio writes 0 in the whole word |
| *FM tone* 50 Hz | `sound.fm_tone_50_db` | slider | −10 to 10 dB, step 1 | 0 dB | Word 36, 5 bits, signed |
| *FM tone* 300 Hz | `sound.fm_tone_300_db` | slider | −10 to 10 dB, step 1 | 0 dB | Word 36, 5 bits, signed |
| *FM tone* 1500 Hz | `sound.fm_tone_1500_db` | slider | −10 to 10 dB, step 1 | 0 dB | Word 36, 5 bits, signed |
| *FM tone* 5000 Hz | `sound.fm_tone_5000_db` | slider | −10 to 10 dB, step 1 | 0 dB | Word 36, 5 bits, signed |
| *FM tone* 12000 Hz | `sound.fm_tone_12000_db` | slider | −10 to 10 dB, step 1 | 0 dB | Word 36, 5 bits, signed |
| *Levels* Hear yourself | `sound.monitor` | slider | 0 to 100, step 1; 0 = "Off" | Off | Word 29 bits 0-7. 0 whenever volume is 0 or muted, because the chip would still play it |
| *Levels* Your recordings | `sound.recordings` | slider | −20 to 10 dB, step 1 | 0 dB | Gain on the recording as Sound plays it, on the air and in the speaker |
| *Levels* USB cable in | `sound.usb_in` | slider | 0 to 36, step 1 | 10 | Word 20 bits 0-7 while the USB cable sends. While Linux sends, Radio writes 10 |
| *Levels* USB cable out | `sound.usb_out` | slider | 0 to 36, step 1 | 10 | Word 20 bits 8-15 |
| *Levels* Button beeps | `sound.beeps` | switch |  | off | Sound plays them. Never while something is decoding, recording or sending |
| *Levels* Beep volume | `sound.beep_volume` | slider | 0 to 100 %, step 5 | 50 % | Gain on the beep |
| *Levels* Start-up sound | `sound.start_up` | switch |  | off | Played once, after the first good packet from the chip |
| *Levels* Speaker | `sound.speaker` | switch |  | on | Off: word 14 and word 29 at 0. Bluetooth, the web page and decoders still hear |

### Transmit

| Setting | Key | Kind | Values | Starts as | What it does, and how |
|---|---|---|---|---|---|
| **RX only** | `transmit.rx_only` | switch |  | off | Stops anything on the air first. Byte 280 = 0 and all 11 band switches 0 in the calibration block, power 0, VOX off, trainer bit on, no transmit bit ever set (radio-chip.md 8.4). The red RX tag shows |
| **TX allowed** | `transmit.allowed` | list | `ham` Ham bands, `anywhere` Anywhere | Ham bands | Ham bands: byte 280 = 0, and 1 only while the dial is in a ham band the chip's own table lacks. Anywhere: byte 280 = 1, 0.1 to 55 MHz. Never on FM radio or airband |
| **Power limits** › | `transmit.limits` | submenu | Shows "Digital 5 W" |  |  |
| Everything | `transmit.max_watts` | slider | 0.5 to 8 W, step 0.5 | 8 W | Holds word 15 bits 8-15. On battery the chip's 5 W still wins |
| Digital modes | `transmit.digital_max_watts` | slider | 0.5 to 8 W, step 0.5 | 5 W | Holds the power while `why` is "digital", and for the USB cable in a -D mode |
| Tuner power | `transmit.atu_watts` | slider | 0.5 to 5 W, step 0.5 | 2.5 W | The steady carrier in 3.2 above |
| Tuner time | `transmit.atu_s` | slider | 5 to 30 s, step 1 | 10 s | `at_most_s` of that carrier |
| **Split** | `transmit.split` | switch |  | off | The split bit stays 0, the chip ignores it. Linux moves the VFO in use while it sends. For the hand mic, VOX and the KEY jack Radio writes the difference into XIT when it is up to 1500 Hz; past that a message says so, 3.3 above |
| **XIT** | `transmit.xit_hz` | slider | −1500 to 1500 Hz, step 10 | 0 Hz | Word 43 |
| **Press to talk** | `transmit.talk` | list | `hold` Hold, `press` Press once | Hold | Only the radio's own talk button, which Linux keys with bit 18. The hand mic's button is a wire into the chip and always works by holding |
| **VOX** › | `transmit.vox` | switch |  | off | Word 22 bit 26. Only in LSB, USB, AM and FM. Off while RX only is on, while something else is sending, and while the web page is in control |
| Sensitivity | `transmit.vox_sensitivity` | slider | 0 to 100, step 1 | 50 | Word 22 bits 0-6 |
| Ignore speaker | `transmit.vox_ignore_speaker` | slider | 0 to 100, step 1 | 50 | Word 22 bits 7-13 |
| Stop after | `transmit.vox_stop_ms` | slider | 100 to 2000 ms, step 100 | 500 ms | Word 22 bits 14-25 |
| **Microphone** › | `transmit.mic_menu` | submenu | Shows "Automatic", "Built-in" or "Hand" |  |  |
| Use | `transmit.mic` | list | `auto` Automatic, `built_in` Built-in, `hand` Hand | Automatic | Word 21 bits 0-1 |
| Built-in gain | `transmit.mic_gain` | slider | 0 to 100, step 2 | 60 | Word 20 bits 16-23 = half of it |
| Hand gain | `transmit.hand_mic_gain` | slider | 0 to 100, step 2 | 40 | Word 20 bits 24-31 = half of it |
| Tone on | `transmit.mic_tone` | switch |  | on | Word 37 bit 25. With all five at 0 Radio writes 0 in the whole word |
| 300 Hz | `transmit.mic_tone_300_db` | slider | −10 to 10 dB, step 1 | 0 dB | Word 37, 5 bits, signed |
| 700 Hz | `transmit.mic_tone_700_db` | slider | −10 to 10 dB, step 1 | 0 dB | Word 37, 5 bits, signed |
| 1200 Hz | `transmit.mic_tone_1200_db` | slider | −10 to 10 dB, step 1 | 0 dB | Word 37, 5 bits, signed |
| 1800 Hz | `transmit.mic_tone_1800_db` | slider | −10 to 10 dB, step 1 | 0 dB | Word 37, 5 bits, signed |
| 2300 Hz | `transmit.mic_tone_2300_db` | slider | −10 to 10 dB, step 1 | 0 dB | Word 37, 5 bits, signed |
| **Speech compression** | `transmit.compression` | list | `off` Off, `low` Low, `medium` Medium, `high` High | Off | Word 25 bit 4 on, bits 0-3 = 1, 2, 3. Voice modes only, and not on sound that Linux sends |
| **Morse key** › | `morse.menu` | submenu | Shows "A, 3 to 1": the mode, then the dash length |  | **Holding KEY** opens it from any screen (owner, 31 December). Opened that way, Back returns to where you were |
| Key type | `morse.key` | list | `paddle` Paddle, `straight` Straight | Paddle | What is plugged into KEY. It had a button on KEY's row until Chat took a place there (owner, 31 December) |
| Iambic mode | `morse.iambic` | list | `a` A, `b` B | A | Word 33 bits 10-11 |
| Dash length | `morse.dash` | slider | 2.5 to 4.5, step 0.1 | 3 | Word 34 bits 16-31 = ten times it |
| Swap dot and dash | `morse.swap` | switch |  | off | Word 33 bits 8-9 = 2 instead of 1. Nothing with a straight key |
| Learn a USB key | `morse.usb_key_learn` | action | Display, which stores what it learnt in `morse.usb_key` |  | 5.4 above. Then any USB key or keyer keyboard sends as a paddle |
| Trainer | `morse.trainer` | switch |  | off | In Morse only: word 33 bit 29 and power 0 together, as the bit alone still transmits with a straight key. TRAINER shows where RX goes, in `warn`. Not kept after a restart |

### Display

| Setting | Key | Kind | Values | Starts as | What it does, and how |
|---|---|---|---|---|---|
| **Brightness** | `display.brightness` | slider | 5 to 100 %, step 5 | 70 % | The backlight. Never fully dark, so the screen can't get lost |
| **Button lights** | `display.button_lights` | list | `on` On, `off` Off, `touch` When touched | On | Touch: on for 10 s after any button or knob |
| **When left alone** › | `display.left_alone` | submenu | Shows "Rain, 5 min", "Dims, 10 min", "Dark, 30 min": the first that comes, or "Off" |  |  |
| Matrix rain | `display.rain` | switch |  | on | notices.md, "When left alone" |
| Rain after | `display.rain_after_min` | slider | 1 to 60 min, step 1 | 5 min | Counts from the last button, knob or key at the radio |
| Rain speed | `display.rain_speed` | list | `normal` Normal, `slow` Slow, `very_slow` Very slow | Normal | A row every 60, 120 or 240 ms |
| Dim timer | `display.dim_after_min` | slider | 0 to 60 min, step 1; 0 = "Off" | Off | Then the backlight goes to Dim to |
| Dim to | `display.dim_to` | slider | 5 to 50 %, step 5 | 20 % | Never brighter than Brightness |
| Dark timer | `display.off_after_min` | slider | 0 to 120 min, step 5; 0 = "Off" | Off | Backlight off, nothing drawn |
| Only on battery | `display.save_on_battery_only` | switch |  | off | For the Dim timer and Dark timer. The rain is not touched by it |
| **Theme** › | `display.theme` | list | `matrix` Matrix, `xiegu` Xiegu, `1bit` 1-bit | Matrix | Everything is drawn again at once |
| Waterfall colours | `display.waterfall_colours` | list | `theme` The theme's, `green` Green, `blue` Blue, `rainbow` Rainbow, `fire` Fire, `grey` Grey | The theme's | The colour table of the 2D waterfall |
| Spectrum line | `display.spectrum_line_colour` | list | `theme` The theme's, Green, Dark green, ... 12 in all | The theme's | A small square of the colour stands before its name |
| Spectrum fill | `display.spectrum_fill_colour` | list | `theme` The theme's, Green, Dark green, ... 12 in all | The theme's | A small square of the colour stands before its name |
| Filter shade | `display.filter_shade_colour` | list | `theme` The theme's, Green, Dark green, ... 12 in all | The theme's | A small square of the colour stands before its name |
| Text | `display.text_colour` | list | `theme` The theme's, Green, Dark green, ... 12 in all | The theme's | A small square of the colour stands before its name |
| **Status bar** › | `display.status_bar` | submenu | Shows "S units, %" from Signal meter and Battery |  |  |
| Meter style | `display.meter_style` | list | `bars` Bars, `needle` Needle | Bars | Same place, same size |
| Signal meter | `display.meter_unit` | list | `s` S units, `dbm` dBm | S units | The number at the right of the meter: "S7" or "-85" |
| Signal peak | `display.meter_peak` | switch |  | on |  |
| Battery | `display.battery` | list | `percent` Percentage, `volts` Volts | Percentage | "80%" or "7.9 V" |
| Battery time left | `display.battery_time` | switch |  | on | "~3h56" while it is still learning, "3h56" after |
| Clock seconds | `display.clock_seconds` | switch |  | on |  |
| **Waterfall** › | `display.waterfall_menu` | submenu | Shows "Auto", or "Changed" when Contrast or Level is |  |  |
| *2D* Contrast | `display.wf_contrast` | slider | −10 to 10, step 1; 0 = "Auto" | Auto | The span of dB from quiet to loud: automatic, times 1.1 to the power of minus this |
| *2D* Level | `display.wf_level_db` | slider | −20 to 20 dB, step 1; 0 = "Auto" | Auto | Added to the automatic level |
| *2D* Speed | `display.wf_speed` | list | `slow` Slow, `normal` Normal, `fast` Fast | Normal | 7, 14 or 28 lines a second |
| *2D* View | `display.wf_view` | list | `centred` Centred, `fixed` Fixed | Centred | Fixed: the frequency line moves, and the picture jumps when it is 40% of the width from the middle |
| *2D* Moves as you tune | `display.wf_moves` | switch |  | on | Off: older lines stay where they were drawn |
| *2D* Smooth scrolling | `display.wf_smooth` | switch |  | on | A pixel at a time, not a line |
| *2D* Zoom in on Morse | `display.wf_morse_zoom` | list | `1` Off, `2` ×2, `4` ×4, `8` ×8 | Off | Display enlarges the middle of the spectrum. Word 29 bits 12-15 stay 0, nobody has tried them |
| *3D* Depth | `display.wf3d_depth` | slider | 8 to 64, step 4 | 32 |  |
| *3D* Tilt | `display.wf3d_tilt` | slider | 0 to 10, step 1 | 5 |  |
| *3D* Height | `display.wf3d_height` | slider | 20 to 60, step 5 | 40 | Full height is (80 less this) dB over the noise |
| *3D* Noise floor | `display.wf3d_floor` | slider | 0 to 40, step 1 | 12 |  |
| *3D* Peaks | `display.wf3d_peaks` | switch |  | on |  |
| *3D* Smooth movement | `display.wf3d_smooth` | switch |  | on | 20 pictures a second between lines, or none |
| *3D* Colours | `display.wf3d_colours` | list | `strength` Strength, `waterfall` As in 2D, `blue` Blue | Strength |  |
| **Spectrum** › | `display.spectrum` | submenu | Shows the size |  |  |
| Size | `display.sp_size` | slider | 20 to 60 %, step 1; 25 = "One quarter", 33 = "One third", 50 = "Half" | One third |  |
| Smoothing | `display.sp_smoothing` | slider | 0 to 10, step 1 | 4 | Average over 1 + this many lines |
| Level | `display.sp_level_db` | slider | −20 to 20 dB, step 1; 0 = "Auto" | Auto | Added to the automatic level |
| Line width | `display.sp_line_px` | slider | 1 to 3 pixels, step 1; 1 = "1 pixel" | 1 pixel |  |
| Fill | `display.sp_fill` | list | `off` Off, `fading` Fading, `solid` Solid | Fading |  |
| Peak hold | `display.sp_peak` | switch |  | on |  |
| Peak hold time | `display.sp_peak_s` | slider | 1 to 10 s, step 1 | 3 s |  |
| Grid lines | `display.sp_grid` | list | `off` Off, `spectrum` Spectrum, `both` Both | Spectrum |  |
| **Freq. line** › | `display.freq_line` | switch |  | on | Off hides the line. The shade stays |
| Width | `display.freq_line_width` | list | `1` 1 pixel, `3` 3 pixels, `5` 5 pixels | 3 pixels |  |
| Filter shade | `display.freq_line_shade` | slider | 0 to 100 %, step 5; 0 = "Off" | 75 % |  |
| Shade | `display.freq_line_shade_where` | list | `inside` Inside, `outside` Outside | Inside |  |
| **Marks** › | `display.marks` | submenu | Shows "All on", "4 of 6" or "All off" |  |  |
| Station names | `display.mark_names` | switch |  | on |  |
| Memories | `display.mark_memories` | switch |  | on |  |
| Activity | `display.mark_activity` | switch |  | on |  |
| Birdies | `display.mark_birdies` | switch |  | on |  |
| Band strip | `display.mark_band_strip` | switch |  | on |  |
| Calling frequencies | `display.mark_calling` | switch |  | on |  |
| Morse text | `display.mark_morse` | switch |  | on | "What somebody sends. MSG takes the callsign from it". `morse.md`, "Morse on the main screen" |
| **Sound view** › | `display.sound_view` | switch |  | off |  |
| Shows | `display.sound_view_shows` | list | `both` Both, `spectrum` Graph, `waterfall` Waterfall | Both |  |
| Smoothing | `display.sound_view_smoothing` | slider | 0 to 10, step 1 | 4 |  |
| Level | `display.sound_view_level_db` | slider | −20 to 20 dB, step 1 | 0 dB |  |

### Connect

| Setting | Key | Kind | Values | Starts as | What it does, and how |
|---|---|---|---|---|---|
| **Wi-Fi** › | `wifi.on` | switch |  | on | NetworkManager |
| Networks | `wifi.networks` | info | Shows the network's name; opens a list |  | 5.1 above |
| Router button (WPS) | `wifi.button` | action | System Change `wifi_button` |  | 2 minutes, 5.1 above |
| Hidden network | `wifi.hidden` | action | System Change `wifi_join {name, password, hidden: true}` |  | Asks for the name, then the password |
| Adapter | `wifi.adapter` | list | `built_in` Built-in, then those found | Built-in | Built-in, and every Wi-Fi adapter in the USB socket by its maker's name. The Wi-Fi drops for a few seconds |
| Country | `wifi.country` | list | `auto` From your grid, then those found | From your grid | The two letters go to the Wi-Fi driver. Automatic takes them from your grid square, else the world setting |
| **Hotspot** › | `hotspot.on` | switch |  | off | NetworkManager, WPA2, 10.42.0.1, channel 1 or 6. Leaves your own network while it is on |
| Name | `hotspot.name` | text | 1 to 32 characters | x6200 | At once: anyone on it has to join again |
| Password | `hotspot.password` | text | 8 to 63 characters, secret | made or read | Made by the radio the first time: 10 letters and digits that can't be mixed up |
| Square code | `hotspot.square_code` | action | Display |  | Card with the code and, under it, name and password. WIFI:T:WPA;S:name;P:password;; |
| **Network** › | `network.menu` | submenu | Shows the radio's name |  |  |
| Radio name | `network.name` | text | 1 to 20 characters | x6200 | Host name and mDNS, in a few seconds. Small letters, digits and - |
| Wi-Fi address | `network.wifi_address` | list | `auto` Automatic, `hand` By hand | Automatic | By hand uses the three lines below. Only one of the two can be By hand |
| Cable address | `network.cable_address` | list | `auto` Automatic, `hand` By hand | Automatic | As above |
| IP address | `network.ip` | text | 0 to 18 characters | empty | On Automatic this shows the live one and can't be changed |
| Gateway | `network.gateway` | text | 0 to 15 characters | empty | As above |
| Name server | `network.dns` | text | 0 to 15 characters | empty | As above. Empty: the gateway |
| **Bluetooth** › | `bluetooth.on` | switch |  | off | BlueZ. The Wi-Fi shares its antenna and can get slower |
| Devices | `bluetooth.devices` | info | Shows the connected one's name, "None" or how many; opens a list |  | 5.2 above |
| Find new | `bluetooth.find` | action | System Change `bluetooth_find` |  | Looks for 30 s, 5.2 above |
| Headphone volume | `bluetooth.volume` | slider | 0 to 100, step 2 | 50 | PipeWire |
| Mute the speaker | `bluetooth.mutes_speaker` | switch |  | on | As Speaker off, only while they are connected |
| Headset microphone | `bluetooth.mic` | switch |  | off | Uses the headset as the sound to send. Not tried on this radio |
| Adapter | `bluetooth.adapter` | list | `built_in` Built-in, then those found | Built-in | Built-in, and any in the USB socket |
| **GPS** › | `gps.on` | switch | Shows "Not connected", "Looking..." or the grid square; nothing when off | on | A receiver in the USB socket. gpsd, which finds the speed by itself |
| Position | `gps.position` | info | Shows "IO91WM, 7 satellites", "Looking..." or "None yet" |  | Latitude, longitude, satellites |
| Set the clock | `gps.clock` | switch |  | on | Second in line, after the internet |
| Update grid square | `gps.grid` | switch |  | off | Changes your grid square when you have moved to another one, and stays quiet about it |
| **Web server** › | `web.on` | switch |  | on | Off closes every page at once |
| Transmit | `web.transmit` | list | `off` Off, `home` At home, `away` Home and away | Off | Radio asks for this itself each time the Web server starts to send. Changing it to Off stops one that is running |
| Show the code | `web.show_code` | action | Web Change `code` |  | notices.md, "Codes" |
| Devices | `web.devices` | info | Shows how many; opens a list |  | Name, home or away, last used. Remove asks: "Remove "Phone"?" "It needs a new code to get back in." Cancel, Remove |
| Remove all | `web.remove_all` | action | Web Change `devices_clear` |  | Asks first |
| Video quality | `web.video` | list | `fast` Fast, `normal` Normal, `sharp` Sharp | Normal | H.264, the figures in `web-page.md` 5 |
| Sound quality | `web.sound` | list | `low` Low, `normal` Normal | Normal | Help: "Low uses an eighth of the data". Low is Opus at 48 kbit/s, and is always used away from home |
| **MCP server** › | `mcp.on` | switch | Shows "1 connection", "2 connections" as Web server shows its devices; nothing with none (owner, 31 December) | off | Off stops what it is doing |
| Connections | `mcp.list` | info | Shows how many; opens a list |  | Name, connected or last used. Remove asks: "Remove "Laptop"?" "Its key stops working at once." Cancel, Remove |
| What it did | `mcp.did` | info | Shows nothing; opens a list |  | Time, connection, what, result |
| Remove all | `mcp.remove_all` | action | Mcp Change `connections_clear` |  | Asks first. Also turns MCP off |
| **Away from home** › | `tunnel.on` | switch |  | off | Starts and stops cloudflared. Refused with no key: "Fill in the tunnel key first." |
| Web address | `tunnel.address` | text | 0 to 253 characters | empty | Shown to you and used to check where a request came from. Without https:// |
| Tunnel key | `tunnel.key` | text | 0 to 4096 characters, secret | made or read | Starts with eyJ, else: "That isn't a tunnel key." |
| Status | `tunnel.status` | info | Shows "Off", "Starting", "No route yet", "Running", "Key refused" or "No internet" |  |  |
| Web server | `tunnel.web` | switch |  | on | Takes its door out of the tunnel |
| MCP server | `tunnel.mcp` | switch |  | on | As above |
| **SSH** › | `system.ssh` | switch, with the rows of `terminal.md` inside |  | off | A new password each time, only on your home network, off after a restart. notices.md, "Codes". Logs in as `ox62` |
| **Logbook** › | `logbook.auto_sync` | switch | Shows "Auto sync" beside the switch, on or off | on | Owner, 31 December. In the group Sharing, so that the page keeps to ten. The first row inside is the same switch, called Auto sync. On: contacts go to the sites that are turned on by themselves, an hour after saving, and confirmations are fetched once a day. Off: nothing goes or comes until Sync now, in Logbook under Sites |
| Report stations heard | `report.on` | switch |  | off | Every 5 minutes, what the decoders have read since, never a row you added or a callsign you corrected (`logbook.md`, "Adding by hand"). Without a callsign and a town nothing goes out, and Reporter's `state` is "no_call" |

### System

| Setting | Key | Kind | Values | Starts as | What it does, and how |
|---|---|---|---|---|---|
| **Units and keyboard** › | `system.language_menu` | submenu | Shows "Metric, US" |  | Called Language once there's a second one |
| Language | `system.language` | list | `en` English | English | Hidden in 1.0, which is English only. Every word is drawn again at once |
| Units | `system.units` | list | `metric` Metric, `imperial` Imperial | Metric | Weather, distances |
| Keyboard layout | `system.keyboard` | list | `us` US, `gb` UK, `de` German, ... 15 in all | US | libxkbcommon. The keys on the screen do not change |
| **Clock** › | `clock.menu` | submenu | Shows "Automatic", "By hand", or "Not set" while nothing has set it |  |  |
| Set itself | `clock.auto` | switch |  | on | In that order |
| Set from radio | `clock.from_radio` | action | System Change `clock_from_radio` |  | Borrows the radio, notices.md |
| Date | `clock.date` | text | 10 to 10 characters | made or read | Not stored: sets the clock and the clock chip. Not kept after a restart |
| Time | `clock.time` | text | 5 to 5 characters | made or read | As above, seconds become 0. Not kept after a restart |
| Time zone | `clock.zone` | list | `auto` From your grid, then those found | From your grid | From your grid: worked out from the square on the radio itself. Else every zone, by town |
| Hours | `clock.hours` | list | `24` 24, `12` 12 | 24 | The main screen only. The Logbook is always UTC |
| Time server | `clock.server` | text | 0 to 253 characters | Automatic | systemd-timesyncd |
| **Sleep timer** | `system.sleep_min` | list | `0` Off, `15`, `30`, `60`, `90`, `120` min | Off | System counts from the moment it's set, not from the last touch. A minute before: "Switching off in 1 minute. Press any button to stay on." Waits while something is sending, recording or being updated. Off again after it has run, and after a restart |
| **Charging** (group Power) | `system.charging` | switch |  | on | Word 21 bit 4, from the very first block. On again when the radio switches itself off for a low battery |
| **Callsign** › | `me.call_menu` | submenu | Shows your callsign with its ending, or "None" |  |  |
| Callsign | `me.call` | text | 0 to 11 characters | None | Capitals. 3 to 11, with a letter and a digit, else: "That doesn't look like a callsign." |
| Ending | `me.ending` | list | `` None, `/P` /P, `/M` /M, `/MM` /MM, `/A` /A, `/QRP` /QRP | None | Added wherever your callsign is sent or shown |
| Name | `me.name` | text | 0 to 20 characters | None | {NAME} in digital messages |
| **Grid square** › | `me.grid_menu` | submenu | Shows the grid square, or "None" |  |  |
| Grid square | `me.grid` | text | 0 to 6 characters | None | Two letters A-R, two digits, two letters A-X, else: "That isn't a grid square." |
| Find by town | `me.find_town` | action | Display |  | keyboard.md, "Towns" |
| Country | `me.country` | list | `auto` From your grid, then those found | From your grid | From your grid, else every country by name |
| **Updates** › | `system.updates` | submenu | Shows "Up to date", "New version" or "Never checked" |  |  |
| Check for updates | `system.update_check` | action | System Change `update_check` |  | care.md |
| OX62 | `system.update_install` | action | System Change `update_install` |  | care.md. Shows the version, and the new one after it: "1.0.0, 1.1.0 ready" |
| Go back a version | `system.update_back` | action | System Change `update_go_back` |  | care.md |
| Radio firmware | `system.firmware` | action | System Change `firmware_install` |  | care.md |
| Station lists | `system.station_lists` | action | Stations Change `update_lists` |  | Shows how old: "3 days old" |
| **Backup** › | `system.backup` | submenu | Shows "Never", or how long ago: "3 days ago" |  |  |
| Save now | `system.backup_save` | action | System Change `backup_save` |  | care.md |
| Bring back | `system.backup_restore` | action | System Change `backup_restore` |  | care.md |
| Save to | `system.backup_to` | list | `card` Card, `usb` USB stick | Card | The stick has to be there when you save |
| Memories | `system.backup_memories` | switch |  | on |  |
| Logbook | `system.backup_logbook` | switch |  | on |  |
| Passwords | `system.backup_passwords` | switch |  | off | Wi-Fi, hotspot and tunnel key. Never the devices or MCP keys |
| **Factory reset** › | `system.reset` | submenu |  |  |  |
| First set-up again | `system.reset_guide` | action | Display |  | Opens the guide, filled in with what you have |
| Settings only | `system.reset_settings` | action | System Change `factory_reset {everything: false}` |  | care.md |
| Everything | `system.reset_all` | action | System Change `factory_reset {everything: true}` |  | care.md |
| **About** › | `system.about` | submenu | Shows "No faults", or "2 faults" |  |  |
| Versions | `system.versions` | info | Shows the OX62 version; opens a card |  | A card: OX62, build, Linux, radio firmware |
| Fault reports | `system.faults` | info | Shows "None" or how many; opens a list |  | A list: when, which part, one line. Files come off through the web page |
| Battery | `system.battery` | info | Shows "8.1 V"; opens a card |  | A card: volts, percent, charging, plugged-in volts |
| Temperature | `system.temperature` | info | Shows "41 °C" or "106 °F" |  |  |
| Card space | `system.card_space` | info | Shows "24 GB free"; opens a card |  | A card: recordings, pictures, reports, maps, free |
| Licences | `system.licences` | info | Shows nothing; opens a list |  | A list of parts, then the licence's own words |

**Notes.** All bands on the BAND buttons: 1.8, medium wave, 3.5, 5.9, 7, 7.2 (broadcast), 9.4, 10.1, 11.6, 13.57, 14, 15.1, 17.48, 18, 21, 21.45, 24, 25.67, 28, 50 MHz, then FM radio and airband. **Transverter:** the design's picture shows To as 28.000; here From and To are the ends of the range on the air, as in OpenX6X00, because the shift already says the rest.
