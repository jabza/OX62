# Explore

**Its reason:** you don't need to know a single frequency. It suggests about ten things worth hearing now, from where you are. Decided by the owner on 31 December.

The picture, in `docs/images/page-two.png`, is binding for the look. **Frame:** as Broadcasts.

## The list

Twelve at a time. Columns: name (0, 22), what you'll hear (23, 32, `text_dim`), frequency (right edge 67, `accent`), chance (four bars at 71, as Broadcasts' strength). Header right: the time in UTC. Status: name, frequency, mode and country; the second line is one sentence about it, from the station lists. Times in the list say UTC: "News in English until 01:00 UTC". The row the radio is on has the `near_bg` ground, the mark for "you're here" (`broadcasts.md`).

**Listen to** tunes to the chosen one, in the right mode, and the app stays open; a press of the double knob is the same.

| | 1 Show | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|
| | Everything, Stations, Ham radio, Air and sea, Mysteries | **More ideas**: the next twelve | **Listen to**, its frequency. Where an app reads it: **Open**, that app, such as Digital modes | **Read**, Field guide: the page about it. Dimmed where there is none | **Memory**, Save |

**Open** goes to that app, on this frequency and in its mode, so you hear it there too. A press is the same as button 3 on every row.

## How it chooses (ox62-online, which has the band forecast)

1. **What there is.** Stations `find` with `on` now: stations in English or a language of your country, special stations, Volmet, aircraft families of your area, time signals, digital calling frequencies, local FM and AM (at most two); the parts of the ham bands for Morse and voice; Activity's newest reports while online.
2. **Can you hear it?** For a sender whose place is known: the band forecast from there to you, now, on that frequency, with a typical power for its kind. For a ham frequency: how open the band is, as Bands shows it. Local stations have their own bars. Under one bar: out. What your radio really heard counts more than any forecast: a frequency on which a decoder, Scanner or Bands heard something in the last hour gets one more bar.
3. **Variety.** At most two of one kind in twelve, and at least one each, when there is one, of: a station with speech, a mystery, aircraft or ships, a time signal, digital, Morse, ham voices.
4. **Order:** chance first, then the more unusual. One long shot (one bar) may be last, and says "A long shot" in place of a time, as there's no room for both.
5. **New to you** goes before what you've already tuned to from here in the last seven days.

The list doesn't change under your hand: a new one comes only with More ideas, Show, or opening the app again. Something that goes off air meanwhile is dimmed and says "Ended at 01:00 UTC". After the last ideas, More ideas starts again: "Those were all. From the start again."

**With no internet** it works the same, without Activity's reports. **With no grid square:** "Choose your town, and it knows what reaches you. It's in Settings, System, Grid square." and the list goes by the time only, with no bars.

## Data and actions

Explore (a name of its own in `ox62-online`), Look `explore {show, skip}` answers {`time`, `ideas` [{`id`, `name`, `hears`, `text`, `hz`, `mode`, `iso`, `bars` (1 to 4, 0 not known), `kind`, `until`, `app`, `page`}, …], `more`}. MCP may ask it: "what's worth hearing right now?" Listen `explored {id}` remembers that you went there.

**Remembered:** Show, for good; what you tuned to, seven days. **Borrows** nothing. **Never** transmits, tunes by itself, or suggests a frequency the radio can't receive.

**On the web page:** the same list and buttons.
