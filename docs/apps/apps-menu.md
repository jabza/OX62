# The apps menu

**Its reason:** the way to everything that isn't on a button, on one screen.

```
+------------------------------------------------------------------------------+
| +-----------------++-----------------++-----------------++-----------------+ |
| |(~) Digital modes||(.-) Morse       ||(|) Scanner      ||(/) Antenna check| |
| |  FT8, PSK, SSTV ||Learn, read, send||Stops on signals ||Sweep, transmits | |
| +-----------------++-----------------++-----------------++-----------------+ |
| |(|) Bands        ||(o) Activity     ||(A) Broadcasts   ||(+) Flights      | |
| | What's open now || Who's on air now|| Stations by name|| Aircraft around | |
| +-----------------++-----------------++-----------------++-----------------+ |
| |(*) Weather      ||(=) Memories     ||(b) Logbook      ||(-) Settings     | |
| | Charts, warnings||Saved frequencies|| Contacts, heard || GPS, clock, all | |
| +-----------------++-----------------++-----------------++-----------------+ |
+---------------+---------------+--------------+---------------+---------------+
|     Apps      |     Wi-Fi     |  Bluetooth   |      MCP      |    RX only    |
|    1 of 2     |   Home Wi-Fi  |     Off      |      On       |      Off      |
+---------------+---------------+--------------+---------------+---------------+
```

The top panels stay. The box covers the frequency bar and the picture: (2, 66), 796 x 358, `dialog` with a `strip_border` frame. Up to twelve tiles a page, of 191 x 110, 6 apart sideways and 7 down, from (9, 73). In each: the icon, 36 px, centred at 27 across; the name 17 px at 49, `text`; the second line 13 px, `text_dim`. The chosen one has `sel_bg`, `sel_border` and `sel_text`. The order, names and second lines are fixed.

**The second page** (`docs/images/apps-menu-2.png`), in the same places from the top left: **Field guide** "Learn about radio" (Tabler icon `book`), **Explore** "What to hear now" (`compass`), **CB channels** "The 27 MHz band" (`truck`), **Watch** "Listens for hours" (`moon-stars`), **Noise finder** "Tracks down buzz" (`bolt`), **Birdies** "False signals" (`feather`), **Terminal** "Type commands" (`terminal-2`). The empty places stay empty: no tile, and the outer ring stops at the last one. The icons are drawn as the first page's are, at the same size and line width.

## The five buttons

| | 1 Apps | 2 Wi-Fi | 3 Bluetooth | 4 MCP | 5 RX only |
|---|---|---|---|---|---|
| Press | the next page, after the last the first | on, off | on, off | on, off | on, off |
| Second line | "1 of 2" | the network's name, "Joining", "Not joined", "Cable" or "Off" | the device's name, "On" or "Off" | "On", "In use" or "Off" | "On" or "Off" |
| Setting | | `wifi.on` | `bluetooth.on` | `mcp.on` | `transmit.rx_only` |

- The second line is `text_value` when on, `text_mute` when off.
- RX only looks like the other three, on or off (owner, 31 December). The red tag above your callsign shows it wherever the frequency bar does.
- The change happens at once and the menu stays open.
- MCP switched on with no connections: "MCP is on. Add a connection on the web page." Switching Wi-Fi off doesn't ask first, even if a web page is using it.

## Knobs and other buttons

- **Pages** (owner, 31 December; Go to moved to the Memories app): 12 tiles each, always in the same places. A new page is drawn at once, with its first tile chosen, or its last when you turned back onto it. An app that isn't built yet has no tile.
- **Outer ring** goes through the tiles, left to right, then the next row, then the next page, and stops at both ends. **Press** opens the app.
- **Inner ring** does nothing, as nothing here has a value. **Hold** does nothing.
- **APP** closes the menu and goes to the main screen, as **GEN** does. **APP inside an app** comes back here.
- **The big knob, BAND, the mode buttons and volume** do their usual job. The frequency shows for 2 seconds as a message, because the bar is covered.
- **KEY, MSG, DFN, DFL** go to the main screen with their row.

## Holding APP: the app for where you're tuned

Asked for by the owner on 31 December. A second's hold, on any screen, this menu and inside an app too. The first line that fits wins:

| | Where the radio is | Opens |
|---|---|---|
| 1 | On a channel of your country's CB plan (within 1 kHz) | CB channels, on that channel |
| 2 | On a known spot of a digital mode, or that spot is inside the filter | Digital modes, in that mode |
| 3 | Talking on a ham band: USB, LSB or FM outside its Morse part | Logbook, a new contact (decision 62) |
| 4 | On a station that Stations names, by its kind: weather chart, NavTex, Volmet | Weather, on that page |
| | HF aircraft frequency | Broadcasts, Aircraft, on that row |
| | any other station | Broadcasts, on that row in the list it's in |
| 5 | In a broadcast band, with no station known | Broadcasts, Local |
| 6 | Airband | Flights |
| 7 | Mode CW, or the Morse part of a band | Morse, Chat |
| 8 | AM on a ham band, with no station known | Logbook, a new contact |
| 9 | Anything else | nothing: "No app for this frequency. Press APP for all of them." |

- **The new contact** has time, frequency, mode, power and report filled in, and the keyboard for the callsign is open. Save QSO saves it and goes back to where you were. If you leave it unsaved with a callsign in it, the next hold goes on with it.
- It changes neither the frequency nor the mode by itself; the app does only what it does when opened by its tile.
- Already in that app: it goes to that page or row, and if you're there, nothing happens.
- An app that isn't working says so, as its tile does. Locked or sending: the same as a press of APP.
- Because of the hold, the press now counts when you let go. The choice is one function (frequency, mode, Stations' `match`, region → app and page) with a test for each line, for the lines that overlap (FT8 inside a Morse part, a station inside a ham band) and for the edges of the bands.

## What it shows and remembers

- The app you opened last is chosen, on its page. After a restart too: `display.last_app`.
- **A dot in `info`** (8 px, 10 from the tile's top right) on Settings while a new version is ready.
- **A part that stopped working** (`notices.md` 5): its tiles are dimmed and the second line reads "Not working". Pressing one: "Morse keeps stopping. See System, About, Fault reports."
- Everything else opens at once, even with no internet or no callsign: the app says what it needs.

## Data and actions

System Look `network` and `bluetooth`, `updates` (`ready`); Mcp Look `state` (`on`, `connected`); Settings for the four switches. Display knows which parts run from D-Bus itself. The app's reason and its icon name are Display's own.

**On the web page:** the Apps tab. The same tiles in the same order, two across on a phone. All pages are one long list there, so there is no Apps button. The four switches sit at the top of the Settings app there, so the tab holds only apps. RX only can be turned on there, not off.

**It never** moves or hides a tile, or opens anything by itself.

## From OpenX6X00

- **As it is:** its icons, the 4 x 3 tiles with a name, and a menu on the APP button.
- **Refined:** one page instead of several, a second line that says what each is for, the switches people look for right underneath, and it remembers where you were.
- **Left out:** hiding and reordering apps (12 fit), folders, and a list of actions mixed in with the apps.
