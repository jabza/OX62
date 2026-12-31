# Terminal

**Its reason:** you can look into the radio and use its Linux without a laptop, with a keyboard or just the knobs. Decided by the owner on 31 December: an app of its own, as an ordinary user, with the on-screen keyboard of every other screen.

The picture, `docs/images/terminal.png`, is binding for the look. **Frame:** as Broadcasts, without columns or a status line.

## The screen

Header: "TERMINAL", then `ox62@x6200`; right, the size, "80 x 15". Below it the terminal: 80 columns of 9 px from x 40, 15 rows of 18 px from y 150, in the status type. With **Text, Small**: 110 columns of 7 px, 22 rows of 12 px. The program running is told the size and every change of it.

- Letters `text`, bold `text_value`, dim `text_dim`, the cursor `accent`. The 16 colours of Linux programs become the theme's: red `err`, yellow `warn`, green `ok`, the rest steps between `text_mute` and `text_value`. 1-bit has ink and paper, with bold and reversed. No program can choose a colour that can't be read.
- 1,000 lines are kept. While you look back, new output doesn't move them; the header's right says "120 lines back".
- UTF-8. A sign the fonts lack, or a byte that is no letter, is a small box. The lines, corners and blocks of frames are drawn, not letters. An accent that comes as a sign of its own is left out.
- **What a program leaves behind,** colours, a hidden cursor or letters turned into pieces of frames, is put right at the next prompt, over SSH too.
- **Another size keeps the lines there is room for,** the last ones, also while `vi` or `less` has the screen.
- The bell is a short beep, at most one a second, and none while sending or recording.

## Buttons and knobs

| 1 | 2 Stop | 3 Type | 4 Text | 5 Close |
|---|---|---|---|---|
| empty | sends Ctrl C, even to a program that reads nothing | the on-screen keyboard | Normal, Small | ends it. Asks when something is still running: "listen.sh is still running. End it?" |

- **Outer ring** looks back a line at a time, **inner ring** a page. **Press** is Type. Typing goes back to the end.
- **The big knob, BAND, the volume knob** and the rest work as always, so you can tune while a script runs.
- **Leaving the app ends nothing.** What runs goes on, and the app opens on it again. Close, `exit` or switching off ends it.

## Typing with the knobs

The keyboard of `keyboard.md`, title `ox62@x6200:~$`, or the last line of the screen up to the cursor. You write a whole line, then it runs.

| 1 Cancel | 2 Letters | 3 Earlier | 4 Tab | 5 Run |
|---|---|---|---|---|
| back to the terminal | abc, ABC, #+=, **Keys** | the command before, and the one before that | what the shell completes | the line and Enter |

- **Tab** sends what you've typed and Tab to the shell, and the field takes over what the shell makes of it.
- **Keys**, only here: Esc, Tab, the four arrows, Home, End, PgUp, PgDn, Ctrl C, Ctrl D, Ctrl Z, F1 to F10. Each goes at once, for programs like `top` and `vi`.
- **A program that asks for a password** has switched its echo off. The keyboard then shows dots, as for every password, and Earlier never has it.

**With a keyboard plugged in,** everything you type goes to the program, Esc and F-keys too. Only Print Screen stays the radio's. A key like ^ or ~ on the keyboards of Europe waits for the next one: ^ and e make ê, ~ and / make ~/. The on-screen keyboard stays away until you press Type or the double knob, and then it comes with its keys.

## Who you are

The user `ox62`, number 1000, home `/data/home/ox62`, which outlives updates and goes with a factory reset.

| | |
|---|---|
| May | read the system, its log, the recordings and pictures; use the network; keep files at home and run them, `./listen.sh`; ask OX62's services through Look and Listen, with the `ox62` command (`command.md`), so a script can tune |
| May not | open Change or Send, so it can't transmit or change a setting; read passwords, keys or the settings file; reach the radio chip, the sound that goes on the air or the card's raw blocks; become root; run files from anywhere else on the Data area |

**No way to root from here**, by construction: no program in the system has the set-user bit, the user has no password and isn't in any group of OX62's, and the shell is started so that it can't gain rights (`NoNewPrivileges`). Together with SSH it gets 256 MB, 64 processes and the lowest share of the processor, so no script can hold up the radio. What needs too much is ended, and the shell stays.

## How it's made

- **`terminal.socket` and `terminal@.service`** (systemd). Display makes the pair of terminal ends itself and hands one over the socket `/run/ox62/terminal`, which only Display's user may open. The service runs as `ox62`: a small program takes the end, makes it its own terminal and becomes the login shell. Display never runs a program itself. When Display stops, the shell gets the hang-up, like a line that was cut: after a restart of Display a new one starts.
- **What the program writes** goes through a finished library for terminals, libtsm 4.8.1, never through code of our own. `libtsm.patch` has our few changes to it, each with its reason: it can't show what you type by itself, and broken letters and new sizes go right. It can be anything, on purpose or not: it must not crash Display, hang it, fill the memory, or write into the shell's input. Questions get numbers for an answer, never text from the screen, the title or the clipboard, and `noise_test` tries this with nonsense every time.
- At most 60 pictures a second worth of output is drawn; a flood like `yes` is read on, and only its last state drawn.
- Nothing typed or shown goes into the log or a fault report.

## Elsewhere

- **The web page** has no Terminal: over the internet it would be a way into the radio. While Terminal is open, the Screen tab shows "The terminal is only on the radio itself." and takes no presses.
- **MCP** can't open it, see it or type in it.
- **Screenshots** work, as you're at the radio.

## SSH, the same user

SSH logs in as `ox62` too. **Root access** is a second switch under SSH, off, and off again after a restart. With it on, `root` can log in as well, with the same password of the day. Turning it on asks: "Turn on root access?" "Root can change anything, even what protects the radio's transmitter." Cancel, Turn on. Turning it on or off ends open SSH connections, and turning SSH off takes Root access with it. Only at the radio. The Terminal app never has it.

| Connect, Ways in, SSH › | Name | Kind | Start |
|---|---|---|---|
| SSH | `system.ssh` | switch | off, and off after a restart |
| Root access | `system.ssh_root` | switch, dimmed while SSH is off | the same |
| Show the password | `system.ssh_show` | action | |

**It never** transmits, starts by itself, or is reachable from outside.

**From OpenX6X00:** nothing. Its image logs in as root.
