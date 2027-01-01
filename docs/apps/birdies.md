# Birdies

**Its reason:** it finds the false signals the radio makes itself, so that you, Scanner and MCP don't take them for stations. It was in Settings; the owner made it an app on 31 December.

The pictures, in `docs/images/page-two.png`, are binding for the look. **Frame:** as Broadcasts. This page wins over `settings.md` 5.3.

| | 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|
| Nothing done yet | **Search** | | | | |
| Searching | **Search**, Stop | | | | |
| Found | **Search** | | **Listen to**, the chosen one | **Not a birdie** | **Clear all** (asks) |

- **Nothing done yet:** what birdies are, in three lines, and "Unplug the antenna, then press Search."
- **Search** asks: "Search for false signals? Unplug the antenna first. It takes a few minutes, and you can't listen meanwhile." Cancel, Search.
- **Searching:** a bar, the band it's on, how many so far, and how long it will still take, once it has timed the first bands. Stop keeps the birdies you had before. After: "12 found. Plug the antenna back in." More than 200 found: "That's too many to be birdies. Was the antenna still plugged in?" and it keeps the ones from before.
- **What it covers:** every part the radio receives that has a use: ham bands, broadcast bands, airband, FM radio, and aircraft and sea on HF. The method is OpenX6X00's `src/birdie*.c`: what stays put within one bin on two passes is a birdie.
- **The list:** frequency (right edge 12), where it is (18), strength (right). **Listen to** tunes there and the app stays open, so you can hear one; a press of the double knob is the same. **Not a birdie** takes one out that was a real station.
- **Whether they're marked on the waterfall** stays in Settings, Display, Marks, with the other marks, and only there.

Scanner does it: Change `birdie_search {on}`, Look `birdie_search` while it runs and `birdie_result` for how it ended. Stations keeps the list: Change `add_birdies {birdies: [{hz, dbm}, …]}`, `remove_birdie {hz}`, `clear_birdies`, Look `birdies` {`searched` (time), `list` [{`hz`, `band`, `dbm`}, …]}.

**Never** transmits. While sending: "Wait until the radio has finished sending."
