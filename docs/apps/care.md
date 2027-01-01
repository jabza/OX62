# Care: updates, backup, reset, clock and power

**Its reason:** the few jobs in Settings, System that take a while or can't be undone. How the boxes look is in `notices.md`.

All of it is the System service's work; Display shows it and asks. Look `updates`: `ox62`, `ready` (null or {`version`, `what`, `bytes`}), `spare`, `checked` (time), `job` (null or {`what`, `step`, `percent`, `left_s`}), `result` (null or {`what`, `ok`, `words`}).

## 1. Updating OX62

**Looking:** once a day while online, at a time that differs from radio to radio, and with Check for updates. It asks GitHub for the newest release and sends nothing about you. "Checking..." then "OX62 is up to date." or "OX62 1.1.0 is ready to install."
**The sign:** a dot in `info` on Settings in the apps menu, on the System button and on the Updates row. No message by itself.

The OX62 row: "1.0.0", or "1.1.0 ready", "Downloading 42%", "Installing 80%", "Restart to use 1.1.0". A press:

| Row says | Button 3 | Press |
|---|---|---|
| 1.0.0 | Check | checks |
| 1.1.0 ready | Install | the question below |
| Downloading, Installing | Stop | "Stop the update? Nothing has changed yet." Go on, Stop |
| Restart to use 1.1.0 | Restart | "Restart now? It takes about a minute." Later, Restart |

```
+------------------------------------------------------------------------------+
|                                                                              |
|           +------------------------------------------------------+           |
|           |                                                      |           |
|           |  Install OX62 1.1.0?                                 |           |
|           |                                                      |           |
|           |  Better Morse reading, and Flights is quicker.       |           |
|           |  64 MB. You can go on using the radio.               |           |
|           |                                                      |           |
|           +------------------------------------------------------+           |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|     Cancel    |               |              |               |    Install    |
+---------------+---------------+--------------+---------------+---------------+
```

1. Refused: under 20% and not plugged in ("Plug the radio in first."), no internet, or not enough room.
2. Downloads to the card, checks the signature, writes the spare copy. The radio works as usual; it's the lowest-priority job there is.
3. Saves a copy of your settings.
4. "OX62 1.1.0 is installed. It starts when you restart." It never restarts by itself.
5. **The new version proves itself:** Radio, Settings, Display and Sound up for 60 s. Then: "OX62 1.1.0 is working."
6. After 3 starts that don't get there, the old one comes back: "OX62 1.1.0 didn't start properly, so 1.0.0 is back." with your settings from step 3.

| Error | Words |
|---|---|
| No internet, or GitHub silent | "Couldn't reach the internet. Try again later." |
| Cut off | goes on where it was, 3 tries. Then "The download stopped." and button 3 is Go on |
| Signature | "This update isn't from OX62, so it wasn't installed." |
| Writing fails | "The card couldn't be written. The old version is still fine." |

**Go back a version:** "Go back to OX62 1.0.0? Your settings and Memories go back to how they were on 12 December. Your Logbook and recordings stay." Cancel, Go back. Then it restarts. No spare copy: dimmed, "There's no older version on the card."

## 2. Xiegu's radio firmware

The row says "1.0.8", or "1.0.7, 1.0.8 ready". Only versions in OX62's own list are offered, checked by size and SHA-256 (`radio-chip.md` 14). At the radio only.

| Step | Screen |
|---|---|
| Press, already right. Button 3 is Check | "1.0.8 is the right one." |
| Question. Button 3 is Install | "Install radio firmware 1.0.8? It comes from Xiegu's website, 371 MB. You can't use the radio for about 5 minutes. Keep it plugged in." Cancel, Install |
| Not plugged in (under 9.0 V) | "Plug the radio in first." |
| Download. Button 3 is Stop | the row: "Downloading 42%". About 5 minutes; you can go on using the radio. The file is kept, so a second try is quick |
| Not the right file | "Xiegu's file isn't the one we tested, so nothing was changed." |
| Ready | question: "Ready to write it. You won't hear anything until it's done." Later, Write |
| Writing | below. No buttons work, the power button neither |
| Done | card, no buttons: "Done. The radio switches off by itself in about 4 minutes. Then switch it on again." with the time counting |
| Next start | "The radio firmware is now 1.0.8." |

```
+------------------------------------------------------------------------------+
|                                                                              |
|           +------------------------------------------------------+           |
|           |                                                      |           |
|           |  Writing the radio firmware                          |           |
|           |  Don't switch off or unplug the radio.               |           |
|           |                                                      |           |
|           |  [################--------------------------]        |           |
|           |  About 30 seconds left                               |           |
|           |                                                      |           |
|           +------------------------------------------------------+           |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|               |               |              |               |               |
+---------------+---------------+--------------+---------------+---------------+
```

Before writing, System stops what sends, saves everything, and Radio lets go of the chip (`firmware_mode`). Once it's written only Display stays up and the card is made read-only, so the power can go safely.

**If it goes wrong:** before the chip is wiped, "Nothing was changed. Try again." After: "It didn't finish, so the radio can't hear anything yet. Press Write to do it again." It offers that again at each start until it's right. The part of the chip that takes new firmware is never wiped, so this should always be possible, but nobody has had to do it on a real X6200.

## 3. Backup

**Save now** makes one file, `ox62-2026-12-31-0014.backup`: settings and messages always; Memories, Logbook and Passwords as the switches say. Recordings aren't in it. The web devices, MCP keys and the radio chip's own calibration never are.

| When | Words |
|---|---|
| Done | "Saved on the card. Download it from the web page too." / "Saved on the USB stick." |
| No stick | "Plug in a USB stick first." |
| Can't be written | "The USB stick couldn't be written." |

The newest 5 on the card are kept. **Bring back** lists the files on the card and a plugged-in stick: date, version, what's in it, size. Buttons: Back on 1, Bring back on 3, Delete on 4.

Question: "Bring back 31 December? Your settings and Memories change to the ones in the file. Contacts are added, and none are removed." Cancel, Bring back. Then it restarts: "Everything from 31 December is back."

"This backup is from a newer OX62. Update first." / "This file is damaged." / "No backups here yet." It checks the whole file before changing anything, and saves a backup of now first.

## 4. Factory reset

| | Goes | Stays |
|---|---|---|
| First set-up again | nothing. Opens the guide | everything |
| Settings only | all settings, messages, Wi-Fi networks, paired and web devices, MCP keys, tunnel key | Memories, Logbook, recordings, backups |
| Everything | all of it, backups on the card too | both OX62 copies, and always the radio chip's calibration |

Settings only: "Put all settings back? Your Memories, Logbook and recordings stay." Cancel, Reset. Everything:

```
+------------------------------------------------------------------------------+
|                                                                              |
|           +------------------------------------------------------+           |
|           |                                                      |           |
|           |  Delete everything?                                  |           |
|           |                                                      |           |
|           |  Settings, Memories, Logbook, recordings, backups    |           |
|           |  on the card, Wi-Fi and devices. You can't bring     |           |
|           |  them back. The OX62 version stays.                  |           |
|           |                                                      |           |
|           +------------------------------------------------------+           |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|     Cancel    |               |              |               |    Hold to    |
|               |               |              |               |     delete    |
+---------------+---------------+--------------+---------------+---------------+
```

**Hold to delete:** button 5 for 3 seconds, filling as you hold; let go and nothing happens. It says "Deleting..." and restarts into the first switch-on. If the power goes meanwhile, it carries on at the next start.

## 5. Clock from a time station

Question, because it takes the radio: "Set the clock from the radio? It listens for up to 6 minutes, then goes back to where you were." Cancel, Listen. Then a card with a bar and Cancel: "Listening for RWM on 9.996 MHz", "Heard it. Waiting for the next minute."

System asks Digital (Listen `time_station_start`), which borrows with `speaker` on, tries RWM (4.996, 9.996, 14.996 MHz) and WWV and BPM (5, 10, 15 MHz) for 5 s each, and stays on the clearest. Two minute marks that agree within 30 ms are enough: Digital says how far out the clock is, and System sets it. WWV's code can also set the date. OpenX6X00 `src/time_station.c` and `src/time_code.c` do this, with the silent minutes of each station.

"Clock set from RWM. It was 1.2 s slow." / "The clock was already right." / "No time station heard. Try again later, or from another place." / "The clock is more than 30 seconds out. Set it by hand first." (only WWV can do better) / touched meanwhile: "Stopped. The clock wasn't changed."

## 6. Battery and switching off

| When | What happens |
|---|---|
| 5%, not plugged in | "Battery 5%. Plug the radio in." Again each 5 minutes. The number is in `err` |
| 7.0 V or less, 3 readings in a row | the countdown below. During a transmission it waits up to 15 s for its end |
| Back to 7.2 V, or 12.0 V from outside for 5 s | it goes away: "Plugged in, so the radio stays on." |
| Plugged in, under 12.0 V, and still falling | the same card with "This charger is too weak to keep it on." |
| 0 | saves, charging on again, off |

```
+------------------------------------------------------------------------------+
|                                                                              |
|           +------------------------------------------------------+           |
|           |                                                      |           |
|           |  The battery is empty                                |           |
|           |                                                      |           |
|           |  Switching off in 24 seconds.                        |           |
|           |  Plug the radio in to keep it on.                    |           |
|           |  [#########################------------]             |           |
|           |                                                      |           |
|           +------------------------------------------------------+           |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|               |               |              |               |   Switch off  |
+---------------+---------------+--------------+---------------+---------------+
```

Any button but 5 does nothing, and the knobs work. No battery reported: never.

**The power button**, pressed shortly: the screen goes dark at once, and everything else goes on. Any knob, key or button brings it back, and that first press does nothing else, except that Stop, talk and the volume work at once. It also comes back for a code, an empty battery, something that went wrong, and when somebody talks or keys at the radio. What sends by itself doesn't bring it back.

**The power button**, held for 1 second: "Switching off..." on a dark screen, at most 10 s, then the power goes. While updating: "Updating. Switching off in a moment." and it stops at a safe place. While the chip is written: nothing. If Linux itself hangs, its timer restarts the radio after 30 s and the button works again.

In order: stop sending and give back the radio, end recordings, save where you are, stop every part, card read-only, screen dark, charging on (unless it's off in Settings and the battery isn't empty), then the chip is told to cut the power (`radio-chip.md` 12.2).

## 7. The rest

- **On the web page:** all of it but what `settings.md` 6 keeps at the radio. A page shows the same rows and steps, and goes on by itself after a restart. Backups can be downloaded, and one brought back from a file.
- **Never:** installs, restarts or deletes by itself, sends reports, or touches the radio chip's calibration.
- **Borrows:** only the clock (section 5) and the radio firmware (all of it).
- **From OpenX6X00, as it is:** the signed update with the step back after three bad starts, the firmware writer, the low-battery numbers, the time stations, and what a reset keeps. **Refined:** Linux is updated too, you're told what happens to your settings before you go back, and one card shows each job. **Left out:** updating from a file (the card can be written again on a computer), the choice of firmware versions, and spoken warnings.
- **To prove on a real radio:** the switch between copies, the second try after a failed firmware write, and a clean switch-off at 7.0 V.
