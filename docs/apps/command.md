# The `ox62` command

**Its reason:** the radio can be asked and tuned from the Terminal, over SSH, and by small scripts, with no key and no network. Decided by the owner on 31 December.

```
ox62@x6200:~$ ox62 get-receiver
14.100.000 USB   S4, -104.7 dBm
Filter 100 to 2,900 Hz   AGC Auto   PRE off   ATT off
ox62@x6200:~$ ox62 tune 14.074 usb-d
ox62@x6200:~$ ox62 find-stations habana
ox62@x6200:~$ ox62 listen ft8 --minutes 5
```

## The same code for MCP and the command

Agreed by the owner on 31 December. `src/tools` is a library built into both programs. It has, for each tool, its name, one sentence, and its arguments with kind, limits, start value and whether it may stand without its name. Behind each is the function that asks the services and gives an answer as data. `ox62-mcp` puts MCP around it; `ox62` puts words around it. Nothing about a tool is written twice, and a test fails when one of the two lacks a tool without a reason in the list.

- **Names** are MCP's with a dash: `get_receiver` is `get-receiver`.
- **Only what `maps/web-and-mcp.md` keeps for MCP.** Both use Look and Listen alone. So neither can transmit or change a setting, and D-Bus sees to that (`maps/rights.md`).
- **It isn't MCP:** it asks the services itself, so it works with MCP off, needs no key, and doesn't light the robot.

## What's different, because a person types it

| | MCP | `ox62` |
|---|---|---|
| Frequencies | kHz | MHz, as everywhere on the radio. `14074khz` works too |
| `tune` | borrows VFO B and gives it back after 5 minutes | tunes the VFO you're on and stays, like the big knob |
| Refused when it would disturb the person at the radio | yes | no: you are that person |
| Long jobs (`listen`, `check-bands`, `check-beacons`, `record`) | a job number to ask about | writes each thing as it's heard. Ends by itself after `--minutes`, or with Ctrl C, and the radio goes back |
| Pictures and recordings | inside the answer, or a link | a file, in the folder you're in or at `--to`, and its name is written |

## Writing and answers

- `ox62` alone lists the tools, a line each. `ox62 help tune` says everything about one, with an example.
- Arguments: the usual ones in their order, everything else as `--name value`. Yes-or-no ones are only `--name`.
- Answers are lines for people, in columns, with no colour when they go into a file or another program. `--json` gives the data as MCP would.
- Something wrong: one sentence, the same one the screen would say, on the error output. The end code is 0 for done, 1 for refused or failed, 2 for a mistake in what was typed: "tune needs a frequency, like 14.074."
- Lines are at most 80 letters, so they fit the Terminal app.

**It never** transmits, changes a setting, runs in the background, or asks questions.

**From OpenX6X00:** the tools and their limits, from its MCP server. The command is new.

**Tests:** each tool against the pretend radio, in both forms; every mistake with its sentence and end code; Ctrl C and a closed terminal in the middle of `listen` (the radio goes back); as the user `ox62` with the real D-Bus rules: Change and Send refused.
