# The first time you switch on

**Its reason:** three questions, so that updates, messages and local stations work from the first day.

Version 1.0 is English only, so the design's Language step is hidden. It comes back by itself as step 1 when a second translation file is there, with a fourth dash and the tiles of the design's picture.

It opens when `system.setup_done` is false: on a new card, after a factory reset, and from Factory reset, First set-up again. It covers the whole screen, top panels too. The receiver plays meanwhile, at the normal starting volume.

## 1. The screens

```
+------------------------------------------------------------------------------+
| Wi-Fi                                                        (1)  ( )  ( )   |
| For updates, Activity and Weather.                                           |
|                                                                              |
| [ (wps)  Press the WPS button on your router                                ]|
|          No password needed                                                  |
|                                                                              |
|   (wifi) Home Wi-Fi          ||||                                   (lock)   |
|   (wifi) Garden              |||                                    (lock)   |
|   (wifi) Cafe                |                                      open     |
+---------------+---------------+--------------+---------------+---------------+
|               |               |     Start    |      Skip     |      Next     |
+---------------+---------------+--------------+---------------+---------------+
```

```
+------------------------------------------------------------------------------+
| Your callsign                                                (x)  (2)  ( )   |
| For your messages and Logbook. No callsign? Just skip it.                    |
|                                                                              |
| +-------------------------------------------------------------------------+  |
| | N0CALL_                                                                 |  |
| +-------------------------------------------------------------------------+  |
|           1    2    3    4    5    6    7    8    9    0                     |
|           Q    W    E    R    T    Y    U    I    O    P                     |
|             A    S    D    F    G    H    J    K   [L]                       |
|           Z    X    C    V    B    N    M    Space   Del                     |
+---------------+---------------+--------------+---------------+---------------+
|      Back     |               |              |      Skip     |      Next     |
+---------------+---------------+--------------+---------------+---------------+
```

```
+------------------------------------------------------------------------------+
| Your grid square                                             (x)  (x)  (3)   |
| Type it, or type your town to find it.                                       |
|                                                                              |
| +-------------------------------------------------------------------------+  |
| | LON_                                                                    |  |
| +-------------------------------------------------------------------------+  |
| [London               ]  [Long Beach           ]  [Longyearbyen         ]    |
|  IO91WM  United Kingdom   DM03VS  United States    JQ78TF  Norway            |
|           1    2    3    4    5    6    7    8    9    0                     |
|           Q    W    E    R    T    Y    U    I    O    P     (and the rest)  |
+---------------+---------------+--------------+---------------+---------------+
|      Back     |               |              |      Skip     |      Next     |
+---------------+---------------+--------------+---------------+---------------+
```

```
+------------------------------------------------------------------------------+
|                                    (tick)                                    |
|                                    Ready                                     |
|                         Turn the big knob to tune.                           |
|                      Press APP for everything else.                          |
|              Turn the double knob to choose, press it to open.               |
|                GEN always brings you back to the main screen.                |
|              Wi-Fi                                  Home Wi-Fi               |
|              Callsign                                   N0CALL               |
|              Grid square                                IO91WM               |
|              In a browser                          x6200.local               |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|      Back     |               |              |               |     Start     |
+---------------+---------------+--------------+---------------+---------------+
```

| Part | Where, on 800 x 480 | Colour |
|---|---|---|
| Title | (32, 20), 32 px | `text_value` |
| Help | (32, 64), 19 px | `text_dim` |
| Dashes, one a step | from the right edge at 768, y 34, each 34 x 6, 10 apart. Now, done, to come | `accent`, `control_border`, `track` |
| WPS tile | y 104, 736 x 78 | `row`, chosen `sel_*` |
| Network rows | 56 high, 9 between, from y 191, three at a time; the list scrolls | the same |
| Field | y 104, 736 x 52. Letters 24 px, 3 px apart, with a cursor | `bg`, `control_border`, `text_value`, `accent` |
| Keys | 62 x 45, 7 between. On the grid step 62 x 38, because the towns need room | `row`, chosen `sel_*` |
| Town tiles | y 166, three of 238 x 62, at x 32, 281 and 530: name, then square and country | the same |
| Ready | as in `docs/images/first-switch-on.png`: a tick 74 high, "Ready" and four lines, centred, at y 141, 166, 191 and 216; then the table, x 140 to 660, names at the left, values at the right, 35 a line from y 258, with a thin line under each. No step marks | tick `accent`; names `text_dim`, values `text_value` |

## 2. What each step does

| Step | Next is usable when | What Next does |
|---|---|---|
| Wi-Fi | joined, or a network cable is in | goes on. Joining itself is **Join** on button 3, or a press on a row, exactly as in `settings.md` 5.1, with the same words. On the WPS row it says **Start**, and it's empty on the network you're on |
| Callsign | the field holds 3 to 11 letters and digits, with at least one of each | sets `me.call` |
| Grid square | it's a grid square, 4 or 6 long, or a town is chosen | sets `me.grid`. Country, time zone and local stations follow by themselves |
| Ready | always. Start | sets `system.setup_done`, goes to the main screen |

- Next while not usable is dimmed, and says why: "Join a network, or press Skip." / "That doesn't look like a callsign. You can press Skip." / "Type a grid square or a town, or press Skip."
- **Skip** leaves the setting as it was and goes on.
- **Back** keeps what you typed. It's empty on the first step.
- Each step saves as you leave it. If the power goes, it starts at the first step again with what you had filled in.
- With a cable in, the Wi-Fi step says "You're connected by cable, so you don't need Wi-Fi." and Next is chosen.
- **The grid field** takes both. What looks like a square (two letters, two digits) is one; anything else with two letters or more searches the towns as you type: Stations Look `find_town {text}`, the three best, biggest towns first. The list is on the radio. None: "No town like that. Try a bigger one nearby."
- A plugged-in GPS with a position fills the field in, with "From your GPS." as the help line.
- The clock isn't asked. The internet, a GPS or your phone sets it. While nothing has, Ready has a fifth line, "Clock" with "Not set yet" in `warn`. Once it's set there's nothing to say, so no line.
- Ready lists what was skipped as "Not set. You'll find it in Settings."

## 3. Knobs and other buttons

- **Outer ring** chooses a network, a key or a town, in that order down the screen. **Inner ring** changes the row of keys, as on the keyboard (`keyboard.md`). **Press** joins, types or picks the town.
- A plugged-in keyboard types at once. Enter is Next, Esc is Back.
- **Volume** works. **The big knob** tunes, but the frequency isn't shown here.
- The other front buttons do nothing: "Finish this first, or press Skip." The power button works.
- The Matrix rain doesn't start here.

## 4. Waiting and errors

| When | Words |
|---|---|
| Looking for networks | "Looking for networks..." where the rows go |
| None found | "No networks found yet. You can press Skip." |
| Joining, and why it failed | `settings.md` 5.1 |
| System or Settings restarting | "One moment..." and Next dimmed |

## 5. Data and actions

| From | What |
|---|---|
| System Look | `network` {`state`, `name`, `address`, `cable`}, `wifi_networks` [{`name`, `bars`, `locked`, `saved`, `joined`}], `clock` {`set_by`}, `gps` {`grid`} |
| System Change | `wifi_join {name, password}`, `wifi_button`. Looking for networks needs no action: `wifi_networks` sends `Changed` |
| Stations Look | `find_town {text}` [{`name`, `country`, `grid`}] |
| Settings Change | `set` |

**On the web page:** not shown. A browser that connects before it's done sees the normal page. The same things are in Settings there.

**It never** asks for your name, an email address or an account, checks a callsign on the internet, or sends anything anywhere.

## 6. From OpenX6X00

- **As it is:** a guide on the first start, one thing on each step, Back at the left and Next at the right, Skip, a last page with what's set, and that it can run again from Settings.
- **Refined:** three steps instead of six. You type straight on the step instead of opening a window. Towns can be searched.
- **Left out:** the steps for a keyboard (it just works), country and time zone (the grid square gives them), and the paragraphs of explanation.
