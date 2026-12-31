# Browser

**Its reason:** you can look something up without a phone or a computer: who that callsign is, what that strange signal was, when that station sends, how to fix the antenna. And you keep hearing the radio meanwhile. Decided by the owner on 31 December: an app of 1.0.0 (`maps/decisions.md`, 79).

The pictures are binding for the look: `browser/design/pictures`, 40 screens, the main ones in all three themes; numbers in brackets below are theirs. The website in them is made up. **Frame:** its own, because the page is the app: no frequency bar, no header, no status line.

**Nothing here has been tried on a real X6200.** What was tried, on a computer: the engine draws the pages of the pictures, dark pages, text sizes, the smallest letters and the fitting of wide pages.

## The page

- It fills everything under the top bar, 800 x 414 from y 66 (01). With **Full screen** on, all 800 x 480 (04). There is no bar along the bottom.
- **One dot of a page is 1.25 dots of the screen**, so its usual letters are as big as OX62's own, and it's laid out 640 wide, as on a small tablet.
- **A page made for a wider screen is drawn smaller until it fits**, as phones do, down to 0.75. That fits pages up to 1,066 wide. Wider still, the page moves sideways to the link you choose.
- **No letter is smaller than 14 dots**, OX62's own smallest, whatever the page asks for. Without this rule Signal ID Wiki has letters of 9 to 11 dots (measured).
- **Dark or light:** a website that offers both is told what your theme is: dark in Matrix and Xiegu, light in 1-bit. Other pages stay as they were made.
- **1-bit:** the page is drawn in black dots on paper. Grey becomes fewer dots, with extra contrast, so letters stay whole and dark photos lose some detail.
- Until a page has something to show, the screen is the theme's ground, never white.

## The five buttons

**A press on any of the five lays their row over the page, a second press does what it says** (02). The page doesn't move. The row goes again 4 s after the last press, or at once when what you pressed opens something else. It slides in and out in 200 ms.

With it comes the **page bar**, in the place and shape of the frequency bar: the page's name, under it the website. At its right "Not secure" in `warn` for a page that anyone on the way could read or change; nothing when all is well. A long website name loses its beginning, never its end, because the end says whose it is. A name in letters our fonts don't have is replaced by the address; an address that mixes alphabets is shown in its plain `xn--` form, so that it can't pass for another.

| | Says | Does |
|---|---|---|
| **1 Address** | | the keyboard, to type an address or words to look for (13) |
| **2 Favourites** | | your favourites, and this page added to them (09) |
| **3 Reload** | **Stop** while there's something to stop: the page is loading (03), or "Sound" (26) or "Microphone" under it | loads the page again, or stops that |
| **4 Text size** | 100% | lights up, and the inner ring changes it at once: 75, 100, 125, 150, 200% (08) |
| **5 Full screen** | On, Off | so pressing 5 twice changes it |

- **Text size** changes only the letters; pictures and the page's order stay. One size for all pages, remembered. The row stays until 4 s after the last click.
- **In full screen** the row brings the top bar with it (05), so there's one picture to learn. Full screen is remembered. A page can't switch it on: a video's own full screen fills the page's part only.

## The knobs

| | |
|---|---|
| **Big knob** | scrolls. One click is 60 dots, two lines, faster when you turn faster by the same rule as tuning (`settings.md`, 3.1, at most 6 times). It glides, 200 ms |
| **Inner ring** | goes from link to link, buttons and boxes too, in reading order. The first turn on a page takes the first one you see; nothing is chosen before. After scrolling it starts from what you see. If the next is off the screen, the page follows, but never more than three quarters of a screen at once: with nothing to choose there, it only scrolls |
| **Press** | clicks the chosen one |
| **Outer ring** | back, to the left, and forward, to the right |
| **Volume** | the radio's volume, as always |

- **The chosen link** has a frame of 3 dots in `sel_border` with a black line round it (01), so it shows on light and dark pages. In 1-bit it's ink.
- **Back and forward:** a turn shows the card of the page it would go to, with the ones on both sides (15). Further clicks go further. The page opens when the ring has rested 0.6 s. Back at the page you're on it says "You're here" (16), and nothing happens. It stops at both ends, and there the arrow is gone. The page comes back at the place where you left it. Favourites isn't one of these pages: it has its button.
- **20 pages** are kept this way, also after Browser was closed.
- **Holds:** none of our own. GEN held is a screenshot, APP held opens the app for where you're tuned.
- **BAND, mode, A/B, FST, ATU** do their usual job, and the frequency bar shows for 3 s over the page (28). There's no other place for tuning here.

## Leaving

- **APP** closes Browser and shows the apps, **GEN** the main screen. No question. KEY, MSG, DFN and DFL close it too and go to the main screen with their row. The short press acts when you let go.
- Closing ends the whole program and frees its memory. **Opened again, it's on the page where you were,** at the same place, loaded anew. What you had typed on it is gone.

## Favourites

The screen of button 2, and the first one you see: when Browser has never been used, after Clear, or with Remember pages off (09, 10).

- **The box** on top is Address again (11). **Add this page** beside it: one press, and the tile takes the page's name. It's not there when no page is open, and says "In favourites", dimmed, when the page is one already.
- **Tiles** as in the apps menu, 191 x 79, four in a row; twelve fit, more glide. Up to 48.
- The outer ring goes up and down a row, the inner one tile. Press opens.

| | 1 Back | 2 Edit | 3 Open | 4 History | 5 Settings |
|---|---|---|---|---|---|
| Usual | to the page. Empty when none is open | "Rename, move" | the chosen one, its name under it. **Type** on the box, **Add** on the tile | the pages opened | of Browser |
| Editing (12) | **Rename** | On | **Put here** | **Delete**, asks | dimmed |

Edit works as in Memories: the ring carries the tile, Put here leaves it.

**To begin with:** Wikipedia, Signal ID Wiki, Priyom, Space weather, DX-World, IARU, eHam, QRZ. Each has to open well in the finished image, or it's left out; see "To try".

## Typing an address

The keyboard of `keyboard.md`, titled "Open a page", with three tiles under the box, as for a town (13; with a keyboard plugged in 14).

- **The tiles** are favourites and pages you've opened that begin like what you typed, and as the third always **Find "..."**, "In this page". With an empty box: the last pages opened.
- **A dot and no space** makes it an address, and button 5 says **Go**. Anything else is searched for: **Search**.
- It tries the secure address first (https) and the open one only if there is none; then the page bar says "Not secure".
- The Letters page has the full stop on the first set, and / : - _ ? = & on #+=.

**Search** is DuckDuckGo to begin with, its plain page: no account, small (35 kB, measured), and it works without programs in the page. Settings changes it.

**Find** (17): the word is marked everywhere, the page bar counts "2 of 7". 1 **Done**, 2 **Previous**, 3 **Next**, 4 **Word** changes it, and the inner ring goes to the next and the one before. The row stays while you look.

## Boxes, lists and questions in a page

- **A text box:** a press opens the keyboard, titled with the box's own name. 1 Cancel, 2 Letters, 5 **Done** puts it in the page. 4 is **Enter** in a box of one line, which also sends a search, and **New line** in a big one.
- **A password** shows dots, "For www.example.org" at the right, and 4 is **Show** (19). It's never stored. Nothing of OX62's own is ever asked for while Browser is open: no PIN, no password, no code.
- **A list** opens as a card (18): 1 Cancel, 3 Choose. While a keyboard or card is open, the outer ring doesn't go back.
- **A question from the page** says who asks: "www.example.org says" (20). Cancel, OK. From the third in a row, button 3 is **No more**, and that page can't ask again.
- **A website that asks for a name and password** before showing anything: two keyboard screens, one after the other.
- **A keyboard plugged in** types straight into the page's box. Then Tab, Enter, the arrows, PgUp, PgDn, Space, Home and End do what they do in every browser, and Alt and an arrow back and forward, Ctrl L Address, Ctrl D Add, Ctrl R and F5 Reload, Ctrl F Find, Ctrl and + - 0 Text size, F11 Full screen, Esc Stop. Print Screen stays the radio's.

## Sound and microphone

**You hear the radio while you browse.** The radio's chip can't play both, so while a page plays, the receiver is quiet.

- **No page plays by itself**, video neither: only after you've pressed something on it.
- While it plays, the signal meter's place says **RECEIVER PAUSED**, "The page plays sound", in `warn` (25). In full screen the top bar comes for 4 s and goes again, so a video isn't covered.
- The receiver is back a second after the page falls silent, or with 3 Stop.
- **The microphone:** a page has to ask, and Display asks you (22): "www.example.org wants to use the microphone." "Only this page, and only until you leave it. The radio is quiet meanwhile." 1 **Don't allow**, 5 **Allow**. A longer name gets a line of its own. Nothing is remembered. A page that isn't secure can't ask.
- While it's on: **MICROPHONE ON** and the website's name in the same place (23), and in full screen the top bar stays (24). Leaving the page, closing Browser, Stop or the talk button ends it at once.
- **Watch, a decoder or a recording comes first:** "Watch is listening. Stop it?" 1 Cancel, 5 Stop (27). With Cancel the page stays silent.
- What a microphone is for here: dictating, translating, voice notes. Calls and the camera don't work.

## When something goes wrong

A screen in the page's place, with the row always there. 1, 2 and 3 keep their places; 3 is **Try again**.

| | Title | Words | 4 | 5 |
|---|---|---|---|---|
| 32 | No internet | "Home Wi-Fi is there, but it doesn't reach the internet." or "No Wi-Fi." "The page opens by itself when it's back." | | |
| 33 | There's no site called exmaple.org | "Look at the spelling, or search for it." Address opens with what you typed | **Search** | |
| 34 | This site can't prove it's www.example.org | "It may only be out of date. But somebody could be in between, so don't type anything secret there." | | **Open anyway**, until Browser is closed. Not there when the site itself forbids it |
| 35 | The radio's clock isn't set | "Without the right date it can't check any site. The internet sets it, and then the page opens by itself." | **Set clock** | |
| 36 | This page is too big for the radio | "It wanted more memory than there is to spare, so it was closed. Without its pictures it may fit." | **No pictures**, this page only | |
| 37 | This page stopped working | "Only the page. The radio carries on as before." Shown the second time; the first time it's opened again without a word | | |
| 39 | That's in your home, not on the internet | "Browser only opens the internet, so that a bad page can't get at anything you have at home." 3 is empty | | |

- **The website doesn't answer:** as 32, "www.example.org doesn't answer", "It may be down. Others work." after 30 s.
- **The page hangs** for 5 s (38): the page bar says "Isn't answering" in `warn`, with the row, whose 3 is Stop. APP and GEN work as always, whatever a page does.
- **A file** (21): "That's a file. The radio can't save files from websites." Sending files to a website doesn't work either: "The radio can't send files to websites." A PDF opens in the page if the engine keeps its reader for them, else it's a file like the others.
- **A video this radio can't play:** the page's own words; our message "This video can't be played here." only when the page has none.

Not asked, simply not done: other windows (a link that wants one opens in the same page), notifications, where you are, "Are you sure you want to leave?".

## Settings of Browser

"Browser > Settings" from Favourites, button 5 (30); on the web page too, under Settings. Not one of the five pages of Settings: those are full, and this belongs here, as Sites belongs to the Logbook. 1 Back, 3 Change, 5 Default.

| Name | Key | Kind | Start | Help | Why it's there |
|---|---|---|---|---|---|
| Search with | `browser.search` | list: DuckDuckGo, Google, Bing, Wikipedia | DuckDuckGo | Where it looks for your words | People are used to one |
| Adverts, trackers | `browser.adverts` | list: Blocked, Shown | Blocked | Blocked is faster. Some sites want them | A few sites refuse to work without |
| Pictures | `browser.pictures` | switch | on | Off saves time and data | Slow or paid internet |
| Stay signed in | `browser.stay` | switch | off | Off: until you switch the radio off | Others may use the radio |
| Remember pages | `browser.remember` | switch | on | For History, the last page and the tiles | The same |
| Clear | | action | | Pages, and all that websites left here | Selling it, lending it |

**Clear** asks (31): "Clear the browser?" "The 46 pages and all that websites left here. Your favourites stay." Cancel, Clear. **History** (29) has the same one: a list by day, newest first, at most 500 pages and 90 days. 1 Back, 3 Open, 4 Delete, the chosen line, without a question, 5 Clear.

## What stays and what doesn't

| | |
|---|---|
| Stays | favourites, the settings, text size, Full screen, the pages opened (name, address, time), the 20 of the outer ring with their places |
| Until the radio is switched off | what websites leave to know you again (cookies). With Stay signed in on, it stays |
| Until Browser is closed | everything else: the pages' own storage, "Open anyway", pictures and programs loaded |
| Never | passwords, what you typed into a page, a yes to the microphone |

- **Kept by OX62, not by the browser:** favourites, the last page and History. The browser program is only ever given an address to open. It can't read the lists.
- With Remember pages off, no page is kept: Browser opens with Favourites, and the outer ring only knows the pages since then.
- In a backup: favourites and settings. Not History, not sign-ins.
- **Sites can't follow you** from one to the next: each only sees what it left itself. That's how today's browsers do it, and it has no switch.

## When something else happens

| | |
|---|---|
| **Sending**, whoever starts it | signal panel and frequency bar as on the main screen, over the page, "Sending from Phone" too; in full screen they come back for as long as it lasts (06). A page's sound stops, the microphone too |
| **A notice or question of the radio's** | as everywhere; in full screen with the top bar (07). It can't be taken for the page's: a page never reaches the top bar's place while it's there |
| **Sleep timer, low battery, update** | as everywhere |
| **Dim, rain, dark** | count from your last touch, as everywhere. Not while a page plays a video with sound. The page is told that nobody looks, and stops drawing |
| **MCP or the web page tunes** | the radio tunes; the page stays |
| **Internet goes** | the page stays readable. Only the next one says "No internet" |

**Paused meanwhile,** because nobody sees it: spectrum, waterfall, rain, reading Morse for the main screen. **Goes on:** the receiver, the last minute for Playback, a recording, Watch.

## Elsewhere

- **Apps menu:** second page, after Terminal: **Browser**, "Open websites", Tabler's `world` (40).
- **The web page** has no Browser: you have a better one there. Its Screen tab says "The browser is only on the radio itself." and takes no presses, because you may be typing a password at the radio. Favourites can be added, named and ordered there, under Settings, Browser: typing is easier.
- **MCP** can't open it, see it, or read favourites or History. A bad website could otherwise write orders for it on the page.
- **Screenshots** (GEN held) work, as you're at the radio. A password's box is empty in them.
- **Logs and fault reports** never have an address or a page's name.

## Data

- `browser.search`, `browser.adverts`, `browser.pictures`, `browser.stay`, `browser.remember`; not shown: `browser.text_size` (75 to 200), `browser.full_screen`.
- **What Display needs from the browser program:** the picture and what changed in it; the page's name and address; loading, how far; can go back, can go forward; secure or not; plays sound; asks for the microphone, a list, a text, a file; "2 of 7"; stopped, too big, not answering. **What it sends:** open this address, back, forward, reload, stop, scroll, next link, press, text for the box, find, text size, scale, pictures on or off, seen or not seen. How is `browser/picture`'s paper. Display takes nothing from it on trust: every text is cut to length and shown as text only.

## To try

On the radio: the speed of the big knob; whether 60 dots a click is right; whether 14 dots can be read at arm's length; how long opening takes; the second until the receiver is back.

In the finished image: every website of the starting favourites. On a computer (2.54.6 for PCs, unpacked, not our build) six of the eight opened; **DX-World and QRZ ended the page's program every time**, and why isn't known. DuckDuckGo's usual page asked for proof of being human there, its plain page didn't.

**A campsite's or hotel's Wi-Fi with a sign-in page** can't be signed in to from here: that page is on the local network, which Browser isn't allowed to reach. Use a phone's hotspot.

**It never** transmits, tunes, opens by itself, plays by itself, reaches your home network, or saves a file.

**From OpenX6X00:** nothing. It has no browser.
