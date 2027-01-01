# Watch

**Its reason:** Scanner needs you there. This listens for hours by itself, and shows afterwards what came on, with recordings. Decided by the owner on 31 December.

The pictures, in `docs/images/page-two.png`, are binding for the look. **Frame:** as Broadcasts.

## A new watch

Up to 20 frequencies: frequency (right edge 12), mode (14), name (20). The last row, **Add from Memories**, opens your memories as a list to tick.

| 1 Watch | 2 Add | 3 | 4 Until | 5 |
|---|---|---|---|---|
| New, then the watches you have, newest first | the frequency you're on, shown | **Remove**; on Add from Memories **Open**, Memories | 1 hour, 3 hours, 07:00 (the next one), I stop it | **Start** |

In the list to tick, button 1 is **Back** and 3 is **Add**, with the frequency, or **Remove** on a ticked one. A press of the double knob is the same as button 3, there and on Add from Memories.

Status: "It takes turns between the 4, so it can miss a short call." With one: "It hears everything on this one." Second line, on battery and when it won't last: "The battery lasts until about 04:10. Plug it in for the whole night." With no estimate yet: "Plug it in for a long watch."

Opened from another app or with an empty list, the frequency you're on is already in it.

## While it runs, and afterwards: the night at a glance

One row for each frequency, a line of time to its right (x 300 to 768), and a mark wherever something was on air. Longer is wider, stronger is taller and brighter, so 1-bit reads too. The whole watch always fits the width. Header: the date and times; right: "Running, until 07:00" or "Finished", "Stopped by you", "Stopped: the battery was low".

**Open** shows that frequency's times: time, length, strongest, Saved, and the shape of the sound. **Play** there plays the chosen one; while it plays the button says Stop and the inner ring goes back and forward, as in Logbook's Recordings. A press of the double knob is the same as button 3.

| | 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|
| Running | Watch, tonight | | **Open**, the chosen frequency | | **Stop**, This watch (asks) |
| Finished | Watch, its date | | **Open**, the chosen frequency | | **Delete** (asks) |
| One frequency | Back | | **Play**, Stop | Delete | **Save** |

**Stop** asks what tuning asks too (below): "Watch is running until 07:00. Stop it?" Cancel, Stop.

**Save** copies it into Logbook's Recordings, for good. What isn't saved belongs to the watch.

## How it listens (ox62-scanner, Scanner's own engine)

- One receiver, so it takes turns: 1 second on each, and it stays while something is on air. "On air" is Scanner's Auto level (10 dB over the quiet level, which it learns for each frequency), then 5 seconds of quiet.
- **A recording** starts when it notices, or 5 seconds before with a single frequency. At most 10 minutes; a station that goes on longer is recorded for those 10 minutes and marked as on air for as long as it was there, looked at once a minute.
- **Always there** (on air in the first 3 looks in a row, a minute apart): recorded once for a minute, marked all along, and then only looked at once a minute, so that it doesn't keep the others waiting.
- **Room:** a watch may use 2 GB, and all watches together 4 GB; the oldest goes first. Under 1 GB free on the card it stops recording and only marks. The last 10 watches are kept.
- Written so that a power cut loses at most the recording under way.

## Everything else on the radio meanwhile

- **The speaker is quiet**, and sending is blocked, as in Scanner. The screen dims, goes dark or shows the falling letters as set; the first touch only wakes it.
- **A watch goes on when you leave the app.** The frequency bar then says "Watch" with the frequency it is on, and the radio stays borrowed. Tuning, BAND, a mode, talking, or an app that needs the receiver asks first: "Watch is running until 07:00. Stop it?" Cancel, Stop. This is the only place where tuning asks something, because a slip would cost a night.
- **MCP and the web page** can start one, read it and hear it. MCP can't delete one, and can't stop one that was started at the radio.
- **Sleep timer:** a watch counts as in use: it waits until the watch has ended. **Low battery:** it stops at the first warning and keeps everything.
- After a restart it doesn't start again by itself; the night has a gap where the radio was off, and says so.

## Data and actions

Every field and action is in `docs/services.md`, Scanner. The files are in `/data/ox62/watch/<id>/`. Sound writes and plays them as it does recordings.

**Start can say no:** "Add a frequency first.", "A watch can have 20 frequencies.", "Choose a time that is still to come.", "A watch can last a day at most.", "The battery is low. Plug the radio in first.", "Watch is running. Stop it first.", "Wait until the radio has finished sending." **Save:** "It's still being recorded." or "There is no recording of that."

**It never** transmits, starts by itself, or records a frequency you didn't choose.

**From OpenX6X00:** its MCP's "watch" (listen for hours for a callsign or a word) is the `listen` tool in `maps/web-and-mcp.md`, and stays: that one reads digital signals, this one keeps sound.

## To prove on a real radio

Whether 1 second is enough for the meter to settle after a tune (Scanner's 120 ms look says yes). Whether frequencies that fit in one spectrum picture can be watched at the same time, which would miss fewer calls: tried later, not promised.
