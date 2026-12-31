# Memories

**Its reason:** gets you back to your saved frequencies quickly.

**Frame.** The same as Broadcasts. The top bar and the frequency bar stay; the frequency bar is the same as on the main screen, with the band or the station's name at its left, never the app's. Below, on 800 x 480: a header line (y 138), a gap that can hold small column headings or a thin progress line (y 152 to 170), a list of seven rows of 30 px (y 172 to 387, 770 px wide), a status line (y 398), a second one when needed (then at y 389 and 411, under rows of 29; `maps/ui-parts.md` has the exact places), and the five buttons. List and header type is 10 px a character, status type 9 px, so one column of a sketch is 10 px. `[ ]` marks the chosen row, drawn with `sel_bg`, `sel_border` and `sel_text`. Colour roles are the theme's own names. Nothing is told by colour alone, so 1-bit works. Pressing a dimmed button shows the reason as a small message; the reasons are listed below. A button in ( ) in a sketch is dimmed.

## Screen

```
+------------------------------------------------------------------------------+
| MEMORIES                                                             7 saved |
|                                                                              |
|..............................................................................|
|[ Shannon Volmet                       8.957    MHz   USB                    ]|
|  Sunday net                           3.7605   MHz   LSB                     |
|  FT8 on 20m                          14.074    MHz   USB-D                   |
|  BBC Radio 4                         93.200    MHz   WFM                     |
|  Clubnight 10m                       29.600    MHz   FM                      |
|  Emergency, airband                 121.500    MHz   AM                      |
|  14.285 USB                          14.285    MHz   USB                     |
|..............................................................................|
| Shannon Volmet is on air here now.                                    1 of 7 |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|     Go to     |      Edit     |   Listen to  |     Delete    |     Memory    |
|   Frequency   |  Rename, move |   8.957 MHz  |               |      Save     |
+---------------+---------------+--------------+---------------+---------------+
```

| Column | Starts, width | Side | Colour |
|---|---|---|---|
| Name | 0, 31 | left | `text` |
| Frequency in MHz, at least 3 decimals, more only when needed | 35, 14 | on the decimal point | `accent` |
| Mode | 52, 5 | left | `text_dim` |

- One list, in your own order. The memory the radio is on now has the `near_bg` ground (in 1-bit a dotted frame): the same mode, within 10 Hz.
- **Header right:** how many. **Status left:** "Shannon Volmet is on air here now." when the station lists have someone there, otherwise the band: "20m, voice". **Right:** "1 of 7".

A memory is a **name, a frequency and a mode**. The filter comes with the mode. AGC, PRE, ATT and ATU belong to the whole radio, so a memory doesn't touch them.

**The order matters** in three places: this list, Memories on the main screen's double knob, and Scanner.

## The five buttons

The middle one plays what you've chosen (owner, 31 December: "I agree with your suggested recommendations for memories"); `docs/images/memories.png`.

| | 1 | 2 Edit | 3 | 4 Delete | 5 Memory |
|---|---|---|---|---|---|
| Usual | **Go to**, Frequency: the number pad | "Rename, move" | **Listen to**, with its frequency | asks first | **Save** |
| Editing | **Rename** | On | **Put here** | dimmed | dimmed |
| No memories | **Go to**, Frequency | dimmed | **Listen to**, dimmed | dimmed | **Save** |

- **Listen to** tunes there and the app stays open. A press of the double knob is the same.
- **Go to** opens the number pad (`go-to-frequency.md`) over the list (owner, 31 December). Go tunes there and closes the pad, you're still in Memories, and Memory, Save keeps it.
- **Edit** picks the chosen memory up, as below, and has Rename beside it. A second press of Edit is Put here.
- **Rename** opens the keyboard (keyboard.md) with the name it has: title "Name for 8.957 MHz USB", help "Up to 31 letters", button 5 **Save**. Left empty, it gets the name it would have had by itself. Then you're still editing.
- While editing:

```
+------------------------------------------------------------------------------+
| MEMORIES                                                             7 saved |
|                                                                              |
|..............................................................................|
|  Sunday net                           3.7605   MHz   LSB                     |
|  FT8 on 20m                          14.074    MHz   USB-D                   |
|[ Shannon Volmet                       8.957    MHz   USB                    ]|
|  BBC Radio 4                         93.200    MHz   WFM                     |
|  Clubnight 10m                       29.600    MHz   FM                      |
|  Emergency, airband                 121.500    MHz   AM                      |
|  14.285 USB                          14.285    MHz   USB                     |
|..............................................................................|
| Turn the outer ring to move it, or press Rename.                      3 of 7 |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|     Rename    |      Edit     |   Put here   |    (Delete)   |    (Memory)   |
|               |       On      |              |               |     (Save)    |
+---------------+---------------+--------------+---------------+---------------+
```

- **Put here** leaves the memory where it is now. A press of the double knob is the same.
- **Delete** asks a question (notices.md): "Delete Shannon Volmet?" with "8.957 MHz USB. You can't bring it back." Button 1 Cancel, button 5 **Delete**. The next one is then chosen.
- **Memory / Save** saves what the radio is on now, at the end of the list, and chooses it. It's the same button, in the same place, as GEN and Broadcasts have.

Dimmed ones say "Press Put here first." while editing, and "No memories yet." with an empty list.

**Its name** is what the main screen shows for that frequency when that's a station or a known frequency, like "Shannon Volmet" or "FT8". Otherwise it's the frequency and mode, "14.285 USB".

| When saving | Message |
|---|---|
| Saved | "Saved to Memories." |
| The same frequency and mode is there already | "Already in Memories, as Shannon Volmet." In this app it's chosen too |
| 100 memories | "Memories is full. Delete one first." |

GEN's Memory button, Broadcasts and Volmet use the same words and the same rule.

## Knobs and other buttons

- **Outer ring** chooses. While editing, it carries the memory up and down.
- **Press** is Listen to. While editing, it's Put here.
- **Inner ring** and **hold** do nothing. The two rings sit together, so a memory only moves after you've pressed Edit.
- **The big knob, BAND and the rest** work as always.
- **APP** goes to the apps menu, **GEN** to the main screen. You stay on the frequency. Leaving while editing leaves it where it is.
- **While transmitting,** a press says "Wait until the radio has finished sending."

The app opens on the memory the radio is on, otherwise the one chosen last.

## Empty, waiting and error

| When | Words | Where |
|---|---|---|
| None | "No memories yet. Memory, Save keeps the frequency you're on." | middle of the list, `text_dim` |
| Can't be written to the card | "Couldn't save it. The card may be full." | message |
| Its part isn't up yet, or has restarted | as in notices.md, section 5 | |

## Remembered

The memories and their order, for good. They're in the backup if Memories is on there. A system update or factory reset is as Settings says. Until you switch off: the one chosen.

## What it borrows

Nothing. You picked somewhere to go, so you stay there.

## Data and actions

**Settings**, Look `memories`, sent again when it changes: a list in your order.

| Field | Type | Unit, values |
|---|---|---|
| `id` | whole number | never used twice |
| `name` | text | 1 to 31 letters |
| `hz` | whole number | Hz |
| `mode` | text | `lsb usb lsb-d usb-d cw cw-r am sam fm wfm` |

| Door | Action |
|---|---|
| Listen | `memory_add {hz, mode, name}`: `name` left out or empty gives the automatic one. Answers `{id, name}`, or refuses with the sentences above |
| Change | `memory_change {id, name}`, `memory_delete {id}`, `memory_move {id, to}` |

**From others:** Radio: `tune {hz, mode}`, `state`. Stations: `name {hz}` for the automatic name and the status line; it follows this list, because your own names always win.

## On the web page

The same list, moved by dragging or with up and down arrows, with a box to type the frequency, mode and name of a new one. MCP can read the list and add to it when you ask. It can't change, move or delete one.

## It never

Changes a memory by itself, saves AGC, PRE, ATT or ATU, or transmits.

## From OpenX6X00

- **As it is:** one row each with name, frequency and mode, 31 letters, 100 of them, press to tune, dragging, no doubles. `src/dialog_channels.c`, `src/channel_list.h`.
- **Refined:** Channels is called Memories everywhere. Save is one press and names it by itself. Delete asks. Choosing one leaves the list open, as in every other app.
- **Left out:** several lists and moving between them, and the app that comes with a channel: names and your own order are enough for 100, and Digital modes and Broadcasts keep their own frequencies. AGC, PRE and ATT per channel (they belong to the whole radio). Ready-made channels on a new radio (Broadcasts and Digital modes have those stations). Close (APP does it).
