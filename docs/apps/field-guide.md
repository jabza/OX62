# Field guide

**Its reason:** someone new to radio can learn from the radio itself, with no internet: what there is to hear, what the words mean, and what to do next. Decided by the owner on 31 December.

The picture, `docs/images/field-guide.png`, is binding for the look. No status line says "Press to ...". **Frame:** as Broadcasts (`broadcasts.md`): header, column headings, list, status line, five buttons.

## Three tabs along the bottom

| | 1 Guide | 2 Words | 3 | 4 Cheat sheets | 5 |
|---|---|---|---|---|---|
| Guide | chosen | | **Open**, the chosen chapter | | **Carry on**, with the page you read last. Empty until you've read one |
| Words | | chosen | **Open**, the longer meaning | | empty |
| Cheat sheets | | | empty | chosen | **Sheet**, steps to the next |

The tab you're on is drawn as chosen, as the five pages of Settings are. The app opens on the tab you used last.

## Guide

Chapters, then pages. **Open**, or a press of the double knob, opens the chosen one; button 1 is then **Back**.

| Chapter | Pages, about | What's in it |
|---|---|---|
| Start here | 7 | This radio, what the screen shows, the knobs and buttons, a first evening of listening |
| Things to hear | 12 | Shortwave stations, aircraft, ships, weather, time signals, number stations and other mysteries, hams |
| The bands | 17 | Each band, and CB (what it is, channels by number, 9 and 19, and that sending needs an approved CB set in most countries; opens the app `cb-channels`): what's on it, day and night, summer and winter |
| Signals | 15 | What each kind looks and sounds like, and which app reads it |
| Antennas | 7 | A wire that works, height, earth, SWR, the ATU, safety near power lines |
| Ham radio | 8 | What it is, getting a licence, callsigns, a first contact, good manners, low power, hills and parks, logging |
| Problems | 6 | No sound, too much noise, nobody answers, the wrong mode |

**A chapter** is a list: name, a few words, and in Signals and The bands where to hear it. **A page** has text on the left (46 letters a line), and on the right a picture (296 x 128) with up to three facts. The text may be longer than the screen: the outer ring moves through it, with the scroll mark at the right.

| | In a chapter, for the chosen page | On a page |
|---|---|---|
| 1 Back | to the chapters | to the chapter, or to the app that opened the page |
| 2 Next page | empty | also in the next chapter. The inner ring goes both ways |
| 3 Open, and a press | the page | the app that reads or finds it: "Digital modes". Empty where there is none |
| 4 Example, Play / Stop | the same | plays a short recording of the signal, so you know what to listen for. Empty where there is none |
| 5 Hear it | the same | tunes to it, now, and stays on the page. Where a page has several frequencies, the one most likely to work now, by the band forecast |

**Any app may open a page** (Explore and Noise finder do, with **Read / Field guide**): Back then returns to that app as it was.

## Words

About 150 words, A to Z, digits first: the word (`accent`), then its meaning in one line of at most 56 letters. The outer ring moves one, the inner ring goes to the next letter. **Open** shows the longer meaning as a page, with the words it mentions. There button 1 is **Back**, and 3 is **Open**, the Guide's page about it, or empty where there is none.

## Cheat sheets

One screen each, never longer, so you can read one while talking. The inner ring or button 5 changes the sheet; it remembers the last one.

1. **Alphabet:** the letter, its word, its Morse. 2. **First contact:** what to say, line by line, with your own callsign filled in. 3. **Q codes.** 4. **Reports:** readability, strength and tone, and what the S units mean. 5. **Morse short forms:** CQ, DE, K, KN, TU, 73. 6. **Numbers in Morse, and signs.** 7. **This radio:** what each button does, pressed and held. 8. **Wire lengths:** a quarter and half wave for every ham band.

Sheet 7 is made from `DESIGN.md`. If a button's job changes, this sheet changes with it: a test compares them.

## Contents: rules for whoever writes it

- Written for OX62 from scratch, in plain words. Nothing is copied from a book or a website, and there are no photos of other people's. GPL 3 like the rest.
- Every fact is checked against a source, and a second person checks it again. Sources are listed in `data/guide/SOURCES.md`, not on the pages.
- Many countries: where the rules, the band edges or the frequencies differ, say so, and use the radio's own band plan for its region. Never tell someone they may transmit; say what a licence is and who gives it.
- Listening comes first: most pages must be useful to someone who will never transmit.
- Safety where it matters: power lines, lightning, falling from roofs, touching an antenna that is sending.
- Nothing personal in the examples: N0CALL, IO91WM, London.
- **Pictures** of signals are made by our own programs from made-up signals, saved as strengths (one byte a dot), and coloured with the theme's own waterfall colours. Diagrams are drawn lines, in the theme's ink. So all three themes match.
- **Examples** are made by our own encoders (FT8, RTTY, PSK31, SSTV, Morse, weather fax, NavTex and so on), 8 to 15 seconds, 12 kHz mono FLAC. A voice example (USB tuned right, too high, too low) is made with a free speech program whose voice may be passed on.
- About 6 MB in all, in the read-only system.

## Data

Files in `/usr/share/ox62/guide`: `guide.json` (chapters and pages), `words.json`, `sheets.json`, `pictures/`, `examples/`. Display reads them itself, and so does the web server. There is no service for it: nothing here changes while the radio runs.

A page: `id`, `title`, `line` (for the chapter's list), `text` (paragraphs), `picture`, `facts` [{`name`, `value`}], `hear` [{`hz`, `mode`, `region`}], `open` (an app), `example`, `see` (other pages).

**Remembered** (Settings, not shown there): `guide.tab`, `guide.page`, `guide.sheet`. **Example** is played by Sound, as a recording is; it borrows the speaker the same way. **Hear it** is Radio's `tune {hz, mode}`: you picked somewhere to go, so you stay there.

**On the web page:** all of it, as pages with links, and a box to search. **Claude** doesn't need it.

**It never** transmits, needs the internet, or keeps score.

**From OpenX6X00:** nothing like it exists there. Its CW Trainer's lessons are in the Morse app; a page about Morse opens it.
