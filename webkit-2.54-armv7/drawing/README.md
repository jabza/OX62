# From the web page to the screen (engine: WPE WebKit 2.54)

How a page gets from WebKit into the picture that Display draws, how it scrolls, how the knobs move in
it, and what happens when a page or the whole browser misbehaves. Everything here ran on a PC (four busy
cores) and, for the counts, in an emulated Cortex-A7. **Nothing has run on a radio.** Words used:

- **counted**: instructions or bytes, counted while it ran. The same on every computer.
- **measured here**: a time on this PC. Not the radio's.
- **read**: found in the source, not run.
- **guess**: said so each time.

## 1. The answer in short

- **2.54's new drawing runs whole on a chip with ES 2 only. It is a little cheaper than 2.52's, not visibly smoother.** The threads that paint
  and put together need 0 to 31 % fewer instructions, the chip gets 24 to 44 % fewer drawing commands with shorter programs, but 4 to 25 %
  more tiles to paint than 2.52 with "only what changed" switched on.
- **On a page with much script 2.54 was dearer**: the saved Wikipedia page needs 25 and 41 % more instructions (two pairs of runs) for a scrolled picture on the PC. Not
  from drawing: with scripts off it is 15 % cheaper than 2.52. Why its scripts cost more wasn't looked into.
- The pass mark "at least as smooth as 2.52 on our kind of chip" is **not shown**. By the counts the drawing itself is no worse in any run; how
  long a Mali-400 needs nobody knows until a radio draws a page. The reasons to take 2.54 are the closed holes and the finished WPEPlatform,
  not smoothness.
- **Way to the screen: the chip paints, and Display gets the finished picture without a copy.** One scrolled picture costs 4.2 to 5.6 million ARM
  instructions, so 30 a second need a fifth to a quarter of one core (guess: 0.7 instructions a clock), more with busy scripts.
- **Without the chip it works too**, painted by the processor into shared memory, no device and no OpenGL. That is the way out when the chip
  isn't there. As the normal way it is too slow for pages where something stays in place while the rest scrolls.
- **3D works** (WebGL 1, a cube and a globe), WebGL 2 gets a plain no. A page with 3D can hold the chip for up to ten seconds, and with it the
  radio's screen: that needs a time limit in Linux's settings and a small change to its driver (section 8).
- The door to Display held against a browser that had been taken over.

## 2. Is 2.54 smoother than 2.52 on our kind of chip?

### How it was counted

- Engines: 2.52.6 and 2.54.6 as ready-made packages (Arch for the PC, Debian for ARM), our own browser
  program around both. The last ones of both branches are a few fixes further on.
- Chip: Mesa 26.2.8's own Lima driver (the Mali-400's) on a pretend chip that takes the jobs and draws
  nothing. So everything the processor does for the chip is real, and the jobs and tiles are counted,
  but **how long the chip needs is not known**.
- In slow motion: 3 pictures a second instead of 30, the knob and the glide ten times slower too, so the
  emulated page keeps up and each picture moves as far as it would on the radio. 40 turns of two clicks.
- Three pages: `text` (plain text with links), `news` (a header that stays, boxes with shadows, colour
  runs, a fixed badge: the worst ordinary kind) and `wiki` (a saved copy of Wikipedia's page about
  amateur radio).
- "2.52 + changed parts" is 2.52 with damage tracking switched on. "2.54 old way" is 2.54 with
  `WEBKIT_USE_SKIA_FOR_COMPOSITION=0`: the same program, but the page is put together by the old part. On
  ARM that is the only fair comparison, because Debian's 2.52 for ARM has no WPEPlatform.

### Counted, for one picture while scrolling

Millions of instructions. "Drawing" is the threads that paint and put together. WebKit's scrolling thread is in "All" but not in "Drawing": it
jumps between 0.02 and 0.48 from run to run, more than the engines differ. Worked out from the logs by `tools-local/table.py`.

| Page | Where | Engine | All | Drawing | Commands | Jobs | Tiles |
|---|---|---|---|---|---|---|---|
| text | PC | 2.52 | 3.85 | 0.82 | 13.1 | 2.5 | 1,629 |
| | PC | 2.52 + changed parts | 3.94 / 3.92 | 0.82 / 0.82 | 12.7 | 2.5 | 1,498 |
| | PC | **2.54** | **3.48 / 3.56** | **0.70 / 0.74** | **7.7** | 2.4 | 1,587 |
| | PC | 2.54 old way | 3.69 | 0.79 | 12.8 | 2.4 | 1,470 |
| | ARM | **2.54** | **4.20 / 4.43** | **1.26 / 1.27** | 7.7 | 2.5 | 1,608 |
| | ARM | 2.54 old way | 4.37 / 4.56 | 1.43 / 1.43 | 12.9 | 2.5 | 1,491 |
| text, 800 x 480 | PC | 2.52 + changed parts | 3.85 | 0.84 | 14.0 | 2.5 | 1,709 |
| | PC | **2.54** | **3.52** | **0.71** | 7.9 | 2.4 | 1,770 |
| | ARM | **2.54** | **4.17** | **1.28** | 7.7 | 2.4 | 1,755 |
| | ARM | 2.54 old way | 4.38 | 1.47 | 13.7 | 2.4 | 1,673 |
| news | PC | 2.52 | 4.99 (weak: only 36 pictures) | 1.96 | 25.9 | 6.9 | 3,173 |
| | PC | 2.52 + changed parts | 3.95 / 4.13 | 1.35 / 1.40 | 20.3 | 4.6 | 2,216 |
| | PC | **2.54** | **4.06 / 3.83** | **1.36 / 1.33** | **15.5** | 5.2 | 2,694 |
| | PC | 2.54 old way | 3.79 | 1.35 | 20.3 | 4.6 | 2,172 |
| | ARM | **2.54** | **4.94** | **2.34** | 15.3 | 5.2 | 2,672 |
| | ARM | 2.54 old way | 5.26 | 2.45 | 20.5 | 4.7 | 2,237 |
| wiki, scripts on | PC | 2.52 | 8.55 | 2.06 | 15.3 | 3.4 | 1,891 |
| | PC | 2.52 + changed parts | 8.76 / 8.44 | 2.27 / 2.07 | 16.1 | 3.7 | 1,495 |
| | PC | **2.54** | **12.35 / 10.54** | **1.57 / 1.55** | 10.9 | 3.3 | 1,863 |
| | PC | 2.54 old way | 12.65 | 2.22 | 16.4 | 3.9 | 1,562 |
| wiki, scripts off | PC | 2.52 + changed parts | 6.61 | 2.07 | 17.3 | 5.1 | 1,658 |
| | PC | **2.54** | **5.63** | **1.44** | 12.4 | 4.6 | 1,978 |
| wiki | ARM | **2.54** | **5.62** | **1.85** | 8.5 | 2.6 | 1,756 |
| | ARM | 2.54 old way | 5.98 | 2.23 | 13.4 | 2.8 | 1,524 |

Two numbers with a stroke: the same run done twice. They differ by up to 5 % for the plain pages and 15 % for the one with scripts, so smaller
differences say nothing. The page's own thread on the wiki page: 4.2 to 4.3 million in 2.52, 7.0 to 7.8 in 2.54 (either way of putting together), and
2.6 in both with scripts off. The ARM runs of that page cost as much as the PC's without scripts and were still at rest, so its outside scripts
most likely didn't load there: **how dear 2.54's scripts are on ARM isn't known.**

In the second of each pair for `wiki` (8.44 and 10.54) the network proxy was switched off in the test script, in the first it was on. The way 2.54
compares is the same in both.

Pictures lost: none; every picture WebKit made was taken. Bytes copied: 0 in all of these.

Real speed on this busy PC (measured here): `text` 27 to 28 pictures a second with 2.54, 27 to 29 with 2.52. A test page drawn by software held to ES 2.0:
25 with 2.54, 27 with 2.52. From a turn of the knob to the first new picture (14 single turns, twice, middle): 2.52 33 and 66 ms, 2.54 63 and 33 ms. None of that
is a difference one could trust, but none of it speaks for 2.54 either.

A whole picture is 1,300 tiles of 16 x 16. The programs for the chip's pixels that put a page together are 1 or 2 instructions long in 2.54
and 3 to 5 in 2.52 (told by Lima's own compiler), glyphs 5 in both. With two layers of these on 1,500 to 2,700 tiles the chip would need about 5
to 10 ms for a picture (**guess**, 2 pixel cores at 384 MHz), of the 33 it has.

An older set of counts (names ending in `-f`) had WebKit's own beat ten times too fast against the pictures and showed twice the cost; it isn't used.

**With shared memory while the chip paints** (the picture is read back from the chip): 1,294 KB read for every picture, from memory the
processor reads slowly. Don't.

### What 2.54 can use on this chip

| Part | On the Mali-400 (OpenGL ES 2) |
|---|---|
| Putting the page together with Skia | runs; nothing was seen to fall back |
| Redrawing only what changed | runs. Inside a scrolled page nearly everything changes; it pays for a blinking cursor, a spinner, the fading scroll bar (34 KB instead of 1,294 KB with shared memory) |
| Preparing the drawing on another thread (DDL) | runs (default) |
| Edges smoothed by 4 samples (MSAA) | the driver offers it, WebKit uses it only for the canvas of a page, never for the page itself: 0 such targets counted in both engines |
| Fences (the chip says when it is done) | run: about 2 for each picture |
| Explicit sync (a fence handed over with the picture) | off: our program doesn't offer it. Not needed, the kernel keeps the same fence with the picture's memory and `poll()` tells (section 3) |
| Kinds of target | the usual 32-bit ones; the Mali's own layout for the finished pictures |
| WebGL 2, shaders of ES 3, instanced drawing | not there, and nothing of the page needs them |

### What is left of the makers' +36 %

The makers' number is from a Raspberry Pi 4 (a much bigger chip, ES 3.1) with MotionMark, a test that
throws thousands of moving layers at the screen. On our pages, against 2.52 with changed parts on the PC: 10 to 15 % fewer instructions for drawing on `text`, 0 to 5 % on `news`, 25 to 31 %
on `wiki`. On ARM against the old way in the same program: 11 to 13, 4 and 17 %. Over the whole picture 3 to 6 % is left on ARM. Their other number, the chip busy
39 % of the time and not 56, can't be told from counts: fewer and shorter commands speak for 2.54, more tiles against it.

## 3. The way to the screen

### Three ways, and the choice

| | A: the chip paints, the picture stays on it | B: the processor paints, the chip puts together | C: no chip at all |
|---|---|---|---|
| Copied for one scrolled picture | **0 bytes** | 0 bytes, but 179 to 286 KB uploaded to the chip | 1,294 KB by the browser, and again by Display into its texture |
| ARM instructions for one, `text` | 4.2 M | 5.9 M | 7.4 M |
| `news` | 4.9 M | 74 M | **367 M** |
| `wiki` | 5.6 M | not counted | 13.5 M |
| Scrolls while the page's script is busy (200 ms of every 250; measured here) | 17.6 pictures a second | not measured | 9.3 |
| 3D (WebGL 1) | yes | yes | no, pages are told so |
| Needs a device | `/dev/dri/renderD128` | the same | none |

The ARM numbers for B and C are too high: Debian builds for chips without NEON, and painting by the
processor lives on it. On the PC, with that kind of instructions, C's `news` picture costs 56 M against
4.8 M for `text`, so the shape stays: plain pages are cheap, pages with something that stays in place are
not, because C paints the whole page anew for every step.

**Taken: A, and C when the chip isn't there.** Display's hello says whether it takes pictures from the chip;
the browser looks whether it may open the chip's drawing device; if either says no, it switches
`AcceleratedCompositing`, `HardwareAcceleration` and WebGL off and paints straight into the shared memory.
Nobody chooses anything. B has no advantage left and isn't used.

Why not C as the normal way, although it needs no device: pages with a fixed header would scroll at about
two pictures a second without NEON and perhaps twelve with it, one core full (guess). The owner has decided that 3D stays and that the page's process may open the video
decoder and the chip's drawing device, so the lockdown has that hole already.

For C one small patch is needed: WPE starts OpenGL in every page's process and kills the process when there
is none, even when nothing uses it. `patches/0001-WPE-start-OpenGL-only-when-wanted.patch` makes it wait
until the settings want it, as GTK does. It fits the sources of 5bc83b47; not compiled. What C does was run
with an empty OpenGL library in the driver's place: no `/dev/dri` was opened, and the proofs of sections 5 to 7 ran like that.

### Handing over a picture

- **A.** WebKit paints by turns on two "sheets" (memory of the chip, 800 x 414 in the Mali's own layout). The
  first time our program sees one, it passes the sheet's file to Display; after that only its number.
  Display makes a texture from it once and draws it under its panels like any other. Nothing is copied.
- Display takes a sheet only when the chip has finished painting it: `poll()` on the sheet's file with no
  waiting. Not finished: the old picture stays, and it looks again at its next beat.
- **C.** One piece of shared memory, 800 x 480 x 4 bytes, made by Display and sealed so that nobody can make it
  shorter. WebKit's changed parts are copied in, their places told, Display puts those parts in its texture
  and says "taken". The browser writes only after "taken", so nothing tears.
- In both, the next picture is only made after "taken". A browser that is slow holds up nobody, a Display that
  is busy just gets fewer pictures.
- A page at rest: 0 pictures in 10 s and 2 M instructions in 10 s (counted), so practically nothing. A page whose
  scripts keep something moving goes on painting: the saved Wikipedia page did, in both engines, and stopped with scripts off.
- Sideways panel: nothing for the browser to do. Display turns its whole picture as it does now.

### Scrolling: WebKit does it

WebKit scrolls by itself, fed with a wheel's exact steps. Not a taller picture that Display slides: things that
stay in place would slide along, the page would think the screen is taller than it is, and a scrolled picture
costs 4.2 M instructions, which isn't worth avoiding. Not the panel either: it shows Display's bars as well.

Each click of the big knob is 48 lines; the page gets there in 200 ms, fast first and slow at the end, and
clicks that come while it glides are added. Measured here: 27 to 29 pictures a second of 30 asked. A test page
with line numbers in the picture, drawn by software and read back, had no torn and no blank one. From a turn to the first new
picture: 33 to 66 ms, one or two of Display's beats, the same in both engines.

### Video

A playing video goes the same way as the page (tried with VP8, 640 x 360, 30 a second: 150 of 150 pictures shown,
in A and in C). In A the finished picture stays on the chip. Whether the pictures of the chip's own decoder go in
without a copy is the video job's part.

## 4. The door

A Unix socket that keeps messages whole (`SOCK_SEQPACKET`), one connection at a time, made by Display. A message is a
head (what, length) and a body, at most 4,096 bytes. All of it is `proof/door.hpp`, 188 lines, no library.

| From Display | What it says |
|---|---|
| start | version, size, pictures a second, full screen, theme, sheets welcome or not; with it the shared memory |
| size | the page's part has another size (full screen on or off) |
| taken | picture number N is taken, the next may come |
| seen | the page is on the screen, or isn't (then WebKit stops painting) |
| turn | which knob, how many clicks |
| push | the double knob's press |
| key, text | a key of a real keyboard; text from the on-screen keys |
| go | an address or words to look for |
| find | words to find in the page; empty ends it |
| act | back, forward, reload, stop, text bigger, smaller, as it was, next and previous hit, a page down, up |
| answer | the answer to a question, by number; -1 is "put away" |

| From the browser | What it says |
|---|---|
| sheet | number 1 to 4, size, kind, layout; with it the sheet's file. Only when start allowed it |
| picture | number, size, which sheet (0: the shared memory), 1 to 16 changed parts |
| page | loading, secure, can go back and forward, typing, sound, place in the page, title, address |
| peek | where the outer ring stands and the name of that page |
| ask | a question of the page: tell, yes or no, words, a list, name and password, a file, save a file, a colour |
| note | one line for the message line |

**What Display checks**, all in `Gate` and `Purse`: the length; that the picture's number is the last one plus one
and that one isn't waiting still; its size is exactly what Display asked for (or asked before that); every changed
part lies inside; at most 200 messages a second; a sheet's file really is memory of the chip (the kernel's own list
says so), is big enough for what is said about it, and has one of four kinds and one of two layouts. Text is cut to
length and cleaned: whole characters only, no control characters, nothing that turns the writing direction.
Anything wrong ends the connection and the browser. The page's place on the screen isn't in any message, so the
top bar can't be reached.

**Tried**: `proof/bad.cpp` is a browser that has been taken over. 39 single tries and 90,000 messages of nonsense
against the receiver built with the compiler's checks for memory faults: all as they should be, no fault, no file
left open, and it still opens for a new browser. It found one real slip in our own code (a copy of nothing from
nowhere), mended.

## 5. The knobs

- **Big knob**: scrolls (above).
- **Inner ring**: next or previous thing to press. A small script in a world of its own (`proof/links.js`, the page
  can't see or change it) lists links, buttons, boxes, lists, and things that only a script makes pressable, in reading
  order, leaves out what is covered, brings the next one into view, and marks it. Leaving a text box ends typing.
- **Press**: a real click in the middle of what is marked.
- **Outer ring**: tells the name of the page it would go to, opens it after 0.6 s of rest, stops at both ends.

The three ways, 30 steps each on saved copies of three real pages (Wikipedia / BBC News / ARRL; measured here, 2.54.6):

| Way | moved on to something new | chosen one could be seen | left out although it could be pressed | first step after scrolling down |
|---|---|---|---|---|
| Our script | 30 / 30 / 30 | 30 / 30 / 30 | 1 / 1 / 1 | the first thing on the screen |
| Tab key | 30 / 28 / 28 | 30 / 30 / 28 | 0 / 2 / 0 | **link number 0, at the top of the page, not on the screen** |
| WebKit's spatial navigation | 14 / 17 / 13 | 30 / 29 / 29 | 32 / 46 / 31 | something on the screen |

Our script it is. The tab key goes through a page nearly as well, but it starts at the top again after the big knob has
scrolled (seen on the Wikipedia page), which is what people will do all the time; it doesn't know things only a script makes pressable, and its mark is
the page's own, which many pages switch off. Spatial navigation leaves out every third link and gets stuck.

**The mark** is a yellow frame with a dark edge inside and outside, so it shows on white, black and pictures, in all
three themes. It must be set property by property: many sites (DuckDuckGo, OpenStreetMap) refuse any style sheet
they didn't bring, and with one the mark was a small black square in the middle. Found on the real pages, mended.

**Fonts**: without the usual settings of fontconfig every link has a height of 0, a click at it misses and the ring
finds nothing. The image needs `/etc/fonts/conf.d` and at least a sans, a serif and a mono font.

## 6. What pages want

All tried with 2.54.6 in way C, by knob, keys and answers sent from the stand-in:

| | How it goes |
|---|---|
| Drop-down list | the choices come as a question, Display shows its own list; headings and grey lines can't be chosen |
| Text box | press, then text from the on-screen keys or a keyboard |
| Check box, button, file box | press |
| Date, time, colour | WebKit for WPE has no picker: all of them are plain text boxes ("2027-01-01", "#ff0000"). Rare, left so |
| Slider | a press puts it in the middle; it can't be moved finely. Not solved |
| Alert, yes or no, words | a question; after three in a row without the person doing anything the rest are put away unseen |
| Name and password of a site | a question that must name the site; Cancel works |
| Download | a question with the cleaned name and the size (`a/../list of N0CALL.bin` came as `a_.._list_of_N0CALL.bin`); stored after a yes |
| New window | opens in place of the page, only after a press; pages can't open one by themselves |
| The page's own full screen | gets the page's part, 800 x 414, never the top bar; Esc or Back ends it |
| Place, camera, notices | no, without asking |
| Find | all hits marked, next and previous, "12 found" |
| Text size | 50 to 300 % in steps of 10; the place in the page moves a little when the text grows |

**Going back** (three saved pages, then back twice; measured here):

| | Page's process | Back to the first page | Same place |
|---|---|---|---|
| No page kept | 222 MB | loaded anew, 0.3 to 0.9 s until it begins to show | yes, but its script starts over |
| Kept, WebKit's usual marks, limit 380 MB | 243 MB | nothing was kept, thrown out at half the limit: 0.3 to 1.7 s | as above |
| Kept, our marks (0.6 and 0.75 of the limit) | 262 MB | 0.2 to 0.45 s | the very same picture |
| Kept, no limit | 364 MB | 0.03 to 0.09 s | the same |

So keeping pages stays on, with our marks: it costs memory only as long as there is some, and on the radio, where
loading a page anew takes many seconds, it is worth most.

Four public pages (Wikipedia, DuckDuckGo's plain page, OpenStreetMap, Hackaday), one load each: open, scroll, and
the ring goes from link to link. 80 to 192 MB for the page's process.

## 7. When things go wrong

| What | What happens (tried) |
|---|---|
| The page's process dies | the last picture stays, "This page stopped. Reload it to try again."; Reload starts a new process |
| A page hangs (endless script) | "This page isn't answering." after 3 s; it can't be scrolled, in either engine; the address, back and reload end its process and go on |
| A page asks without end | put away after three; leaving ends its process after 4 s |
| A page floods (new picture all the time, asks for 20,000 new titles a second) | 30 pictures a second, no more; the titles don't fill the door |
| A page eats memory | ended at its limit, "This page needs more memory than the radio can give it." |
| The browser program dies | Display sees the door close and goes on; the last picture is still its own |
| The browser is taken over | section 4 |

`leave()` in `proof/browser.cpp` is new: without it, a hanging page held the person, because WebKit loads a new
page of the same site in the same, hanging, process.

## 8. 3D

- **WebGL 1 works on ES 2 alone** in 2.54.6: `cube.html` (a turning cube, a page's box over it) and `globe.html` (a globe
  with grid, night side and 30 great-circle lines). With Mesa's software OpenGL held to ES 2.0 the pictures are right
  (`proof/out/cube-soft-54.png`, `globe-soft-54.png`); on the pretend Mali Lima's compiler takes every shader and both make
  28 to 29 pictures a second (nothing is drawn there).
- **WebGL 2**: `getContext('webgl2')` gives null, so the page shows its plain version. No crash.
- **Where the work runs**: in the page's own process (ANGLE turns WebGL into ES 2 there). WebKit's separate process for it is off
  by default in both engines and would cost memory. So the page's process needs `/dev/dri/renderD128`, nobody else does: not our
  program, not the network process.
- **Pages without 3D without any device**: only in way C. In way A every page is painted by the chip and needs it.

### Two programs on one Mali-400 (read in Linux 6.18's lima driver, not run)

- One job at a time, first come first served, no difference between programs. A running job can't be interrupted.
- A job that takes too long is ended after **10 seconds** and the chip is reset. Until then Display can't draw anything.
- `heavy.html` shows how easy that is: a page of 10 lines, 3,000 rounds for each pixel. Lima's compiler takes it. By its length it
  would need about 10 s for one picture on our chip (guess). Drawn by software here, the page froze, our program said "This page isn't
  answering", and leaving it worked; Display's stand-in never waited.
- The driver doesn't tell a program that its job was thrown away, and doesn't shut a program out that does it again and again.

**What keeps the radio's screen going** (to be done, section 9): a time limit of 150 ms instead of 10 s; Display's jobs before all
others (`patches/0002-drm-lima-let-a-privileged-process-go-first.patch`, 5 lines, fits 6.18.71, not compiled); and Display looks at the
time its own drawing takes: when it was held up for more than 100 ms five times in ten seconds while Browser is open, it ends the
browser and says why. Then the worst a page can do is a screen that sticks for a moment, some times, and then the page is gone. The
receiver and its sound don't use the chip.

The memory a page takes on the chip is ordinary memory (shmem), taken by the page's process, so it should count for the 512 MB (read, not run).

## 9. What the others must do

**Display**
- The door as in `proof/door.hpp`: `Gate`, `Purse`, `plain()` can be taken as they are. Only user 915 may connect.
- A texture from a sheet (`EGL_EXT_image_dma_buf_import` with the layout told) once per sheet; `poll()` before each use; let go when the size
  changes or the door closes. In way C upload only the changed parts.
- Draws everything that isn't the page: lists, questions, the name under the outer ring, the message line, the on-screen keys, the row of buttons.
- A watch on its own drawing time that ends the browser (section 8).

**The image (os/)**
- WebKit: patch 0001; WPEPlatform on; built for the A33 with NEON (without it painting by the processor is about seven times dearer, see section 3).
- Linux: `lima.sched_timeout_ms=150` on the command line; patch 0002, and `CAP_SYS_NICE` for Display, never for the browser.
- The unit: `/dev/dri/renderD128` alone of the drawing devices, never `card*`; `OOMPolicy=continue`, else Linux ends the whole service when only the
  page's process was too big, and nobody can tell the person why.
- fontconfig's usual settings and DejaVu Sans, Serif and Mono.
- Programs for the chip are compiled when first needed (10 for the text page, from 20 shaders). Mesa keeps them on disk; in our lockdown nothing written by a page
  should be read again later, so either every start compiles anew, or the image brings a read-only store. To be timed on the radio.

**Settings**: nothing. **Sound**: nothing from here.

## 10. Not proven

- **Nothing was drawn by a Mali-400.** How long the chip needs for a page, for Display's own picture beside it, and whether the picture is right
  there (its layout, the colours, the edges) is only known on the radio. This decides the pass mark.
- The programs were ready-made packages: Debian's for ARM without NEON and with slow JavaScript, so nothing here says how scripts run on the radio. Our own build of 5bc83b47 wasn't tried.
- 2.52 on ARM was not counted (Debian's has no WPEPlatform); the old way inside 2.54 stands for it.
- Not known: why 2.54 needs more instructions for Wikipedia's scripts on the PC.
- The saved Wikipedia page still asks Wikipedia for a few small files, so each run of it with the network on fetched those again; more than the one load each we promise
  ourselves for public pages.
- The times of going back were taken with the network proxy switched off in the test script, so the saved pages could fetch nothing; that line is out again and they
  weren't taken anew.
- Neither patch was compiled. What the kernel does with a hanging job was read, not seen.
- Memory of the whole browser against the 512 MB: only the page's process was looked at, on 64 bits.
- Watching Display's drawing time isn't built. The fine movement of sliders and keeping the place when the text grows aren't solved.
- YouTube, sound and the chip's own decoder: other jobs. Signing in on real sites wasn't tried.

## 11. Doing it again

    tools-local/build.sh 54                     the proof's programs (52 for the older engine)
    tools-local/a.sh NAME PAGE < commands       way A on the pretend Mali
    tools-local/c.sh NAME PAGE < commands       way C, no OpenGL
    ENGINE=54 tools-local/try.sh soft NAME PAGE < commands     real pictures by software, held to ES 2.0
    tools-local/links.sh                        the three ways from link to link
    tools-local/back.sh NAME                    going back, with OX_CACHE and OX_MEMORY
    tools-local/bad.sh                          the hostile browser
    tools-local/everything.sh x86|arm           all counts (about an hour each), then table.py LOG

Commands for the stand-in are lines like `turn 0 2`, `push`, `wait 500`, `png out/x.png`, `report x`: see `proof/display.cpp`.
`proof/serve.py` serves the test pages on this computer only. Results: `proof/out`, `proof/counts/*.log`.
