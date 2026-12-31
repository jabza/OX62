# The on-screen keyboard

**Its reason:** you can type a name or a password with no keyboard plugged in.

One screen, used everywhere text is needed. It covers all but the top panels.

```
+------------------------------------------------------------------------------+
| Password for Home Wi-Fi                                      8 to 63 letters |
|                                                                              |
| +-------------------------------------------------------------------------+  |
| | ..........k_                                                            |  |
| +-------------------------------------------------------------------------+  |
|                                                                              |
|           1    2    3    4    5    6    7    8    9    0                     |
|           q    w    e    r    t    y    u    i    o    p                     |
|             a    s    d    f    g    h    j   [k]   l                        |
|           z    x    c    v    b    n    m    Space   Del                     |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|     Cancel    |    Letters    |              |      Show     |      Join     |
|               |      abc      |              |               |               |
+---------------+---------------+--------------+---------------+---------------+
```

Title (14, 87), 20 px, `text_value`, with the help line at the right, 17 px, `text_dim`. Field y 116, 736 x 52, letters 24 px: a long text keeps its end in view, with "..." at the left. Keys 62 x 45, 7 apart, rows centred, from y 184; Space and Del are 92 wide. `row`, chosen `sel_*`. It opens with the middle key of the top letter row chosen (T), or with digits only, on 5.

## The five buttons

| | 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|
| Text | Cancel | Letters: abc, ABC, #+= | | | what it does: Done, Send, Save, Join |
| Password | the same | the same | | Show, or Hide | Join, or Done |
| Capitals only (callsign, grid square, Morse) | Cancel | | | | Done |

- **Letters** steps through small, capital and signs. After one capital it stays on capitals. A name starts on a capital and goes to small letters after it.
- **The third set, signs**, is every sign a Wi-Fi password can have:

```
! " # $ % & ' ( ) *
+ , - . / : ; < = >
? @ [ \ ] ^ _ ` {
| } ~ £ €   Space   Del
```

- Button 5 is dimmed until the text may be used, and then says why not: the sentence comes from whoever opened it.

## Knobs, and other ways to type

- **Outer ring** chooses a key along the row and goes on to the next row at the end. **Inner ring** changes the row. **Press** types it. **Hold** on Del clears everything; on any letter it types the capital.
- **Volume** works. **The big knob** tunes. **GEN and APP** are Cancel. The other front buttons do nothing.
- **A USB or Bluetooth keyboard** types straight in, in the layout of `system.keyboard`. Enter is button 5, Esc is button 1, the arrows move the cursor.
- **While one is connected the keys on the screen are hidden, in the whole system** (owner, 31 December; Android does the same). What's left is the title, the field, and under it "Type on your keyboard. Enter is Join, Esc is Cancel" (y 196, `text`) and "Turn the double knob to type on the screen instead" (y 222, `text_dim`), as in `docs/images/terminal.png`. Letters, on button 2, goes too. The first turn or press of the double knob brings the keys back, until this field closes: a wireless keyboard's receiver counts as a keyboard even when the keyboard itself is off or flat. Plugged in or out while a field is open: it changes at once and the text stays.
- **In the Morse part of a band, typing on the main screen opens Chat** with your words in its box (`morse.md`, Chat). There it's a box inside the page, not this screen.
- **What counts as a keyboard:** udev's `ID_INPUT_KEYBOARD`, which wants a full set of letters. Headphones with volume keys, a USB Morse key and the radio's own buttons don't. The keyboard icon in the top row is lit by the same rule.
- **This is one answer for everybody,** `have_keyboard()` in Display. It also holds for the first switch-on, the number pad (`go-to-frequency.md`: the wheels stay, its keys go), Practice (`morse.md`) and Terminal.
- **The hand microphone** types digits and the point; CE is Del.
- **From the web page:** if a page is in control while this is open, the page shows a box with the same title, and what's typed there lands here. Passwords too.

## Passwords

Each letter shows for 1 second and then becomes a dot. Show keeps them readable until you press Hide or leave. A password never goes to the Screen tab's video: the field is blanked there, always.

## What it's told, and gives back

| Field | Type | |
|---|---|---|
| `title`, `help` | text | "Your name" |
| `text` | text | what's there already, with the cursor at the end |
| `min`, `max` | numbers | how long |
| `set` | "text", "capitals", "digits" | which letters |
| `secret` | true, false | |
| `button` | text | the word on button 5 |
| `check` | the text to a sentence, or nothing | run on each key |

Back comes the text, or nothing if cancelled. Leaving it any other way is Cancel. It's a part of Display, not a service.

**Characters:** what the font has. The 95 of a normal keyboard, plus £ € ° ×, and the accented letters of the 15 layouts from a real keyboard. Anything else is not typed.

**Never** guesses words, stores what you typed, or reads it out.

## Towns

"Find by town" (Settings, System, Grid square) is the third step of the first switch-on in this screen's place: the field, three town tiles, the keys. Choosing a town fills in `me.grid` and closes. "London, IO91WM." as a message.

## From OpenX6X00

- **As it is:** rows as on a real keyboard, the small knob moves and a press types, a password is typed with it, real keyboards work alongside, and its 15 layouts.
- **Refined:** the field and all keys on one screen, where the box floated over the picture. Two rings, so any key is a few clicks away. Cancel and Done are front buttons, not keys, so they're always in the same place.
- **Left out:** the arrow keys, the key that hides the keyboard, and punctuation around the letters.
