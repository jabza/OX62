# Logbook

**Its reason:** keeps a record on the radio, even with no signal.

**Frame.** The same as Broadcasts. The top bar and the frequency bar stay; the frequency bar is the same as on the main screen, with the band or the station's name at its left, never the app's. Below, on 800 x 480: a header line (y 138), a gap that can hold small column headings or a thin progress line (y 152 to 170), a list of seven rows of 30 px (y 172 to 387, 770 px wide), a status line (y 398), a second one when needed (then at y 389 and 411, under rows of 29; `maps/ui-parts.md` has the exact places), and the five buttons. List and header type is 10 px a character, status type 9 px, so one column of a sketch is 10 px. `[ ]` marks the chosen row, drawn with `sel_bg`, `sel_border` and `sel_text`. Colour roles are the theme's own names. Nothing is told by colour alone, so 1-bit works. Pressing a dimmed button shows the reason as a small message; the reasons are listed below. A button in ( ) in a sketch is dimmed. Times in Contacts and Heard are UTC. Recordings and Pictures show your own time and say so in the header.

**List has four choices: Contacts, Heard, Recordings and Pictures.** The last two are described near the end. **Contacts** are people you've talked to. **Heard** is what the decoders have read, and what you heard yourself and added. The two stay apart: nothing goes from Heard to Contacts by itself, and only Contacts are exported or sent to a site.

## Contacts

```
+------------------------------------------------------------------------------+
| LOGBOOK   Contacts, all bands                        248 contacts, 14:35 UTC |
|  UTC           Callsign    Band Mode   Reports    Country          Online    |
|..............................................................................|
|[ 31 Dec 14:31  DL0CALL     20m  USB    59 57   DE Germany         Waiting   ]|
|  31 Dec 14:12  JA0CALL     20m  CW     599 579 JP Japan           Sent       |
|  31 Dec 13:50  EA0CALL     20m  FT8    -12 -07 ES Spain           Confirmed  |
|  30 Dec 19:04  F0CALL/P    40m  LSB    59 55   FR France          Refused    |
|  28 Dec 21:15  SM0CALL     80m  PSK31  599 599 SE Sweden          Confirmed  |
|  28 Dec 20:58  EI0CALL     80m  LSB    59 59   IE Ireland         Confirmed  |
|  9 Nov 2025    W0CALL      10m  USB    55 57   US United States   Confirmed  |
|..............................................................................|
| DL0CALL, Anna, Berlin, JO62. 14.285 MHz, 5 W. Park DE-0123          1 of 248 |
| Your hill: G/AB-123. Nice signal, first contact                              |
+---------------+---------------+--------------+---------------+---------------+
|      List     |      View     |     Open     |     Sites     |      New      |
|    Contacts   |      List     |              |               |               |
+---------------+---------------+--------------+---------------+---------------+
```

| Column | Starts, width | Side | Colour |
|---|---|---|---|
| Date and time; in an earlier year the date with its year | 0, 12 | left | `text_dim` |
| Callsign | 14, 11 | left | `text` |
| Band | 26, 4 | left | `accent` |
| Mode: USB, LSB, CW, AM, FM, or the digital mode | 31, 6 | left | `text_dim` |
| Reports, sent then received | 38, 7 | left | `text` |
| Flag and country | 46, 2 and 49, 15 | left | `text_dim` |
| Online: Waiting, Sent, Confirmed, Refused; empty when it goes nowhere. See "Online logbooks" | 65, 10 | left | `text_dim`; Confirmed `accent`, Refused `warn` |

Newest first. The gap has the headings in small type (`text_head`). **Header:** the band shown; at the right how many, and the time. **Status,** the chosen contact: callsign, name, place, grid square, frequency, power, their reference with its kind; then your reference and the note, or, without them, "Turn the inner ring for other bands."

A press opens it. A new one looks the same:

```
+------------------------------------------------------------------------------+
| LOGBOOK   New contact                                              14:35 UTC |
|                                                                              |
|..............................................................................|
|[ Callsign             DL0CALL           Germany. Contacted twice, 12 Dec    ]|
|  Report sent          59                                                     |
|  Report received      57                                                     |
|  Name                 Anna                                                   |
|  Place                Berlin                                                 |
|  Grid square          JO62              930 km                               |
|  Their hill or park   DE-0123           Park                                 |
|..............................................................................|
| More below: your hill or park, note, frequency, mode, power, date   1 of 16 |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|      Back     |    Save QSO   |    Correct   |               |               |
|               |               |   Callsign   |               |               |
+---------------+---------------+--------------+---------------+---------------+
```

Label at 0, 20 (`text`), value at 21, 16 (`text_value`), note at 39, 35 (`text_dim`): the same form, with the same buttons, as Talking to in Digital modes and Morse. 16 rows, scrolling: this table and Your callsign, Your grid square and Date, which "Adding by hand" at the end describes. Long values run on over the note. **Status:** what stands there when is in "Adding by hand".

| Row | Starts as | Inner ring | A press types | Note at the right |
|---|---|---|---|---|
| Callsign | empty, or from Activity | the last six callsigns heard on this band | letters, figures and / , 3 to 15 | country, and "New country", "Contacted twice, 12 Dec" (the last time) or "Contacted today on 20m" |
| Report sent, Report received | 59; 599 in Morse, RTTY, PSK and Olivia; empty in the others | voice 31 to 59, 59+10, 59+20; 599 kind 111 to 599; others -30 to +20 | the report, 12 at most | |
| Name, Place | empty, or as in the last contact with them | nothing | 31 letters | |
| Grid square | the same | nothing | 4 or 6 characters | how far away |
| Their hill or park | empty, or from Activity | nothing | the reference, 15 at most | its kind: "Park", or "Not a known kind, saved as it is" |
| Your hill or park | as in your last contact, when that was less than 6 hours ago; else empty | the last five you used | the same | its kind |
| Note | empty | nothing | 63 letters | |
| Frequency or band | where the radio is; empty for an earlier contact | the band | number pad | the band |
| Mode | the radio's, or the one open in Digital modes | the next mode | nothing | |
| Power | what it's set to | 0.5 W a click | watts, or nothing | |
| Date, Time (two rows) | when the callsign was typed, or came from Activity | a day, a minute a click | 2026-12-31; 14:31 | "UTC. 15:31 your time" |

- **Your hill or park** stays filled in while the last contact with it is less than 6 hours old, so an activation is typed once and yesterday's isn't sent out today. Not until midnight UTC: that's in the middle of the morning in Japan and of the evening in America.
- **The kind of a reference** comes from its shape: `G/AB-123` Hill, `DE-0123` Park, `DEFF-0123` Nature, `B/PA-0123` Bunker and so on, by the rules of `src/field/flog.c`, `field_ref_prog()`. Capitals are put in.
- **Save QSO** needs only a callsign (an earlier contact also a time, a band and a mode), and goes back to the list, where New is.
- **What Activity's Log button does:** opens this form with the callsign, frequency, mode and reference filled in. Nothing is saved until you press Save QSO.
- **Digital modes** saves its own contacts by itself, with grid square and reports.

## Heard

```
+------------------------------------------------------------------------------+
| LOGBOOK   Heard, 20m                                  63 stations, 14:35 UTC |
|  UTC           Callsign    Band Mode   Signal     Country          Distance  |
|..............................................................................|
|[ 14:34         JA0CALL     20m  FT8    -14 dB  JP Japan            9,560 km ]|
|  14:34         EA0CALL     20m  FT8     -3 dB  ES Spain            1,265 km  |
|  14:31         DL0CALL     20m  FT8     +4 dB  DE Germany            930 km  |
|  14:20         PY0CALL     20m  JS8    -19 dB  BR Brazil           9,480 km  |
|  13:58         K0CALL      20m  WSPR   -24 dB  US United States    6,120 km  |
|  12:44         OK0CALL     20m  PSK31          CZ Czechia          1,040 km  |
|  30 Dec 22:10  VK0CALL     20m  FT8    -20 dB  AU Australia       16,990 km  |
|..............................................................................|
| JA0CALL, PM95, Japan. 14.074 MHz FT8, heard 6 times since 13:02 UTC. 1 of 63 |
| Turn the inner ring for other bands.                                         |
+---------------+---------------+--------------+---------------+---------------+
|      List     |      View     |     Open     |     Delete    |      New      |
|     Heard     |      List     |              |               |               |
+---------------+---------------+--------------+---------------+---------------+
```

| Column | Starts, width | Side | Colour |
|---|---|---|---|
| Last heard; with the date when it isn't today | 0, 12 | left | `text_dim` |
| Callsign | 14, 11 | left | `text` |
| Band | 26, 4 | left | `accent` |
| Mode | 31, 6 | left | `text_dim` |
| Strength, in the mode's own measure | 38, 6 | right | `text` |
| Flag and country | 46, 2 and 49, 15 | left | `text_dim` |
| Distance, km or miles as in Settings; empty when neither a grid square nor the transmitter's place is known | 65, 9 | right | `text` |

One row for each station on each band and mode, the latest first. Hearing it again moves it to the top. Rows you added are apart ("Adding by hand"). **Status:** callsign, grid square, country, frequency, mode, and "heard 6 times since 13:02 UTC". The second line is the note, or without one "Turn the inner ring for other bands."

The map:

```
+------------------------------------------------------------------------------+
| LOGBOOK   Heard, 20m                                  63 stations, 14:35 UTC |
|                                                                              |
|..............................................................................|
|      .-~~-.    _..--.      __....-----.._     JA0CALL                        |
|    ,'     \  /  *  /   .-*'            `\     Japan, PM95                    |
|    \  o    )'  \_.' ,-(@)       *        /    9,560 km, north-east           |
|     `-.__,'      * '`---._              ,'    14.074 MHz FT8, -14 dB         |
|         \_        (       \_   `-._           Last at 14:34 UTC, 6 times     |
|         (  o`.     \     /      `   (___)                                    |
|          \_,'       `--'             `---'    * Contacted   o Heard          |
|..............................................................................|
| 54 placed by grid square, 9 by country.                              1 of 63 |
|                                                                              |
+---------------+---------------+--------------+---------------+---------------+
|      List     |      View     |     Open     |      Time     |      Zoom     |
|     Heard     |      Map      |              |   24 hours    |     World     |
+---------------+---------------+--------------+---------------+---------------+
```

- **Map** 424 x 212 px, drawn as in Bands, with you in the middle ("@", `text_head`). Coast `text_dim`. No night or sun here: Bands has those.
- **Stations:** a filled dot for somebody contacted on that band and mode, a ring for somebody only heard (`accent`), the same marks as on the map in FT8 (owner, 31 December). How long ago is what Time is for. Without a grid square, a small square in the middle of the country (`text_mute`). The chosen one: `text_head`, in a box, with a line to you along the shortest path.
- **Right side,** 30 characters: the chosen station, one thing a line, and what the marks mean.
- **Zoom:** World; 8,000 km; 2,000 km (5,000 and 1,200 miles) from you to the edge.

## The five buttons

| Where | 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|
| Contacts, list | **List** Contacts | **View** List | **Open** | **Sites** | **New** |
| Contacts, map | **List** Contacts | **View** Map | **Open** | **Sites** | **Zoom** |
| New contact | **Cancel**; **Back** once it's saved | **Save QSO** | **Add** or **Correct**, empty on Mode, dimmed on a contact that's on a site | empty | empty |
| A saved contact | **Back** | **Save QSO**, dimmed until something is changed | **Add** or **Correct**, the same | empty | **Delete** |
| Heard, list | **List** Heard | **View** List | **Open** | **Delete** | **New** |
| Heard, map | **List** Heard | **View** Map | **Open** | **Time** 1 hour, 24 hours, 7 days, All | **Zoom** |
| Recordings, Pictures | see "Adding by hand" | | | | |
| Sites | **Back** | **Sync now** | **Open** | empty | empty |
| One site | **Back** | **Forget login** | what a press does on that row | **Test** | empty |

- **Find** is only on the web page, above both lists. It looks in the callsign, name, place, country, reference and note. An empty one shows all again.
- **Button 3** is **Add** on an empty row and **Correct** on a filled one, with the row's name under it (Callsign, Report, Name, Place), as under Talking to.
- **Cancel** with a callsign typed and nothing saved asks: "Save the contact with DL0CALL?" Button 1 **Keep editing**, 4 **Don't save**, 5 **Save QSO**. The same after correcting, with other words ("Adding by hand"). Leaving any other way (APP, GEN, switching off) keeps the form, and it's there next time. Your hill or park stays filled in for the next contact. Activity's Log asks the same first when another contact is still unsaved.
- **Delete** asks a question (notices.md): "Delete the contact with DL0CALL?" with "31 December 14:31 UTC, 14.285 MHz USB. You can't bring it back." Button 1 Cancel, button 5 **Delete**.
- **Delete in Heard,** and of a contact that's on a site: "Adding by hand".

| Dimmed button | Says |
|---|---|
| Delete with an empty list | "There's nothing here to delete." |
| Open with no pictures | "There are no pictures yet." |
| Save QSO without a callsign | "Add their callsign first." |
| Save QSO, nothing changed | "Nothing has changed." |

## Knobs and other buttons

- **Outer ring** chooses a row, or a station on the map: from west to east. Turned quickly in a list of 50 or more it moves 3 and then 10 rows a click, as in Broadcasts.
- **Inner ring** in both lists chooses the band shown: All bands, in Heard then Added by you, then the bands that have something, from 160m up. In the form it changes the value.
- **Press** in Contacts opens the contact. In the form it types. In Heard it opens the entry, and Listen to in there tunes to where the station was heard, in that mode, and the app stays open.
- **Hold** does nothing.
- **The big knob, BAND and the rest** work as always. In a new contact, Frequency, Mode and Power follow the radio until you type a callsign.
- **APP** goes to the apps menu, **GEN** to the main screen.
- You can log while transmitting. Tuning from Heard then says "Wait until the radio has finished sending."

## Empty, waiting and error

| When | Words | Where |
|---|---|---|
| No contacts | "No contacts yet. New adds one, and Digital modes adds its own." | middle, `text_dim` |
| Nothing found | "Nothing with ANNA in it." On one band: "No contacts on 20m. Turn the inner ring for other bands." | middle |
| No recordings | "Nothing recorded yet. Record starts one." | middle |
| Nothing heard | "Nothing heard yet. New adds one, and Digital modes adds what it reads." On the map, with a Time: "Nothing heard in the last hour. Time shows more." | middle |
| Map without your grid square | "Choose your town first, in Settings, System, Grid square." | in the map's place |
| No callsign of your own | "Your callsign is empty. Add it here, or for good in Settings, System." `warn` | second status line of the form |
| Saved | "Saved to Contacts.", or where it goes: "Adding by hand" | message |
| Can't be written | "Couldn't save it. The card may be full." The form stays | message |
| The clock isn't set | Date and Time are empty and must be typed: "Add the date and time first." No contact gets an end | message on Save QSO |
| A date or time that can't be | see "What's checked" in "Adding by hand" | message |
| Its part isn't up yet, or has restarted | as in notices.md, section 5 | |

## Remembered

For good: the contacts, Heard (the newest 10,000 rows the decoders made; the oldest go), the list, View, Time, Zoom, the form you haven't saved. Until you switch off: the band, the row.

Contacts are never lost to a system update or going back to an older version, and they're in the backup if Logbook is on there.

## What it borrows

Nothing.

## Data and actions

**Logbook**, on its own database, in the Settings program.

A contact has ADIF's own fields and values (the last section says why and lists them all):

| On the screen | Fields |
|---|---|
| | `id`, our own number, and `at`, UTC seconds, for sorting |
| Callsign, yours | `call`, `station_callsign` as it was at the time |
| Time, and when it was saved | `qso_date`, `time_on`, `qso_date_off`, `time_off` |
| Frequency, band | `freq` in MHz, `band` |
| Mode: "USB", "CW", "FT8", "Olivia 8/250" | `mode`, `submode` |
| Reports | `rst_sent`, `rst_rcvd` |
| Name, Place, Note | `name`, `qth`, `notes` |
| Grid square, yours | `gridsquare`, `my_gridsquare` |
| Their hill or park, yours | `sota_ref`, `pota_ref`, `wwff_ref`, or `sig` and `sig_info` for the other kinds; the same with `my_` |
| Power | `tx_pwr` |
| Country, flag, distance | `dxcc`, `country`; flag and distance are worked out when shown |

| Heard | Type | Unit, values |
|---|---|---|
| `call`, `grid`, `hz`, `band`, `mode` | as above | |
| `strength` | text | "-14 dB", "S7", or empty |
| `first`, `last`, `times` | whole number | UTC seconds, UTC seconds, count |
| `country`, `flag`, `km`, `lat`, `lon`, `placed` | | `placed` is `grid`, `country` or empty |
| `id`, `source`, `corrected`, `decoded`, `signal`, `name`, `note` | | "Data and calls" in "Adding by hand" |

| Door | Calls |
|---|---|
| Look | `contacts {search, band, since, until, limit, offset}` with `total`; `contact {id}`; `bands {list}`; `worked {calls, band, mode}` (for each: country, new country or not, how often, last time, worked on this band and mode); `summary {by}`; `heard {search, mode, band, since, limit, offset}`; `heard_map {band, since}` |
| Change | `contact_add`, `contact_change {id, ...}`, `contact_delete {id}`, `heard_add [{call, grid, hz, mode, snr or dbm, time}]` (only from the decoders), `heard_clear` (only from the web page), `export_adif {search, band, since, until}` |

Digital modes uses `worked` too, for its New and Contacted tags. Recordings come from Sound, Pictures from Digital, Weather and Display (below).

**From others:** Radio `state` (`hz`, `mode`), `tune {hz, mode}`. Stations `country_of`, `place`. Settings: callsign, grid square, units, power. Digital: the mode that's open.

## Export (ADIF)

From the web page: **Export** takes the contacts shown there, so all of them, one band, some dates, or what Find found. One text file, `OX62-contacts-2026-12-31.adi`, that every logging program and online log reads.

Every column goes out under its own name, with what came in from another log (`fields`). Dates are YYYYMMDD, times HHMMSS, frequencies MHz with 6 decimals.

| Field | From |
|---|---|
| MODE, SUBMODE, set when the contact is saved | LSB, USB: SSB with the sideband. FT4, JS8: MFSK. PSK31, PSK63: PSK. Olivia: OLIVIA with "OLIVIA 8/250". CW, AM, FM, RTTY, FT8, SSTV: themselves |
| SOTA_REF, MY_SOTA_REF | hills |
| SIG and SIG_INFO, MY_SIG and MY_SIG_INFO; for parks POTA_REF and MY_POTA_REF as well | the other kinds, with the names in `src/field/flog.c`, `field_prog_sig()` |

Empty ones are left out. Accents are written as plain letters, because ADIF's ordinary fields only allow those. The distance doesn't go in, as it's worked out by the radio. The same writer and tests as OpenX6X00's `src/field/flog.c`.

## On the web page

Both lists as tables, with Find, dates and band above. Everything can be added, corrected and deleted there, as "Adding by hand" says. The map is as wide as the window and can be dragged. **Export** and **Bring in a file** are only here, because a file is no use on the radio itself. MCP can read both lists and count contacts by band, mode, country, day and so on. It can't add, change or delete.

## It never

Sends a contact to a site you haven't turned on, changes a contact because of what a site says, or turns a heard station into a contact by itself.

## From OpenX6X00

- **As it is:** what a contact holds, the default reports, the shapes of references, ADIF, one row a station heard, the map. `src/qso_log.c`, `src/field/flog.c`, `src/adif.c`, `src/map_draw.c`, and the web page's Logs.
- **Refined:** OpenX6X00 could only show the log of one activation on the radio, and the rest on the web page; here every contact is in one list you can search. One form in place of typing everything on one line with commas. One database in place of a file a day and a file a mode. FT8's two maps are here, for every mode.
- **Left out:** sending straight to Wavelog, World Radio League and others (the ADIF file goes to all of them). A log for each activation on the radio (on the web page, Find with your reference shows it, and Export saves just that). Colours for distance on the map (the distance is written).

## Not certain

Finding in 20,000 contacts, and drawing 500 stations on the map, haven't been timed on the radio's processor.

## Recordings and Pictures (asked for by the owner, 31 December; wins over anything above)

Button 1, List, has four choices: **Contacts, Heard, Recordings, Pictures**.

- **Recordings** is the list in `playback.md` 4. Playback's Recordings button opens Logbook here; GEN returns to the main screen.
- **Pictures**: what SSTV and WeFax received, newest first, in the layout of the SSTV list in `digital-modes.md` (picture at the left, list at the right). Columns: time, frequency, kind ("Robot 36", "Weather chart"). A press, or Open on button 3, shows it as big as the screen allows. Then only **Back** is left, on button 1, and a press is the same. Delete, on button 4, asks. One file each, shared with Digital modes and Weather through their services; Logbook keeps no copies.
- **Screenshots** (owner, 31 December): GEN held takes one on any screen, Print Screen on a keyboard too. A short press of GEN acts on release, so a hold never also changes the row or leaves an app. PNG, 800 x 480, made by Display from the picture it has just drawn, before the message "Screenshot saved in Logbook" appears. Kind in the list: "Screenshot". 500 at most, the oldest go first. Refused with "The card is nearly full." under 500 MB. Passwords, keys and the six-digit code are drawn as blanks in the file. Listed and downloadable on the web page; MCP doesn't get them.
- No video of the screen in 1.0.

## Online logbooks (asked for by the owner, 31 December: "a complete solution that will be compatible with these kind of sites")

Picture: `docs/images/logbook.png` in the ox62 repository, made by `$S/ox62ui/ideas/doc_log.js`. The last column of Contacts is now **Online** (65, 10): Waiting `text_dim`, Sent `text_dim`, Confirmed `accent`, Refused `warn`; empty when the contact goes nowhere. The kind of place (Hill, Park) moved to the status line. With several sites the word shown is the first that is true of any: Refused, Waiting, Confirmed, Sent.

**Buttons in Contacts:** List, **View** (see "View" at the end), **Sites** (one word, no value and no count: the owner's choice; the Online column says what waits or was refused), New. The middle one is **Open** and Delete is inside the opened contact (decision 48). **Sites** opens a level in the same frame, one row a site: Site (0), Sending On/Off (21), Sent (to 37), Waiting (to 48), Confirmed (to 61). Header right: "Synced 00:02 UTC", the last time. Status: "LoTW: working. Confirmations fetched today at 00:02 UTC." and "Each one is off until you turn it on." With Auto sync off, the second line is "Auto sync is off. Sync now sends what's waiting." Buttons: Back, Sync now, Open. A press opens the site: Send contacts, what it needs (key, login, certificate, address), Get confirmations, Older contacts, Test. Buttons: Back, Forget login (it asks first: "Forget your login for QRZ?" with "Nothing more is sent there until you add it again. Your contacts stay.", Cancel, Forget), then in the middle what a press does on that row, and Test on 4. The middle says Change on Send contacts and Get confirmations, Type on a key, a login or an address, Send on Older contacts and Test on Test, and is empty on the certificate. The certificate's row in LoTW says "Add it on the web page, x6200.local", and "On the radio" once it's there. This is the only place they are set up on the radio; the pages Connect and System in Settings are full, and one place is enough. The web page has the same.

**Sites in 1.0: LoTW, QRZ, eQSL and Club Log, and no others** (owner, 31 December: "the three most popular ones", then "we'll add club log as well as an option"). Listed in that order. The rows for Wavelog and World Radio League below are notes for later: don't build them, show them or keep columns for them. Those sites read the ADIF file.

| Site | Send | Confirmations | From the user | Known, and where from |
|---|---|---|---|---|
| QRZ | Logbook API, INSERT, one contact a request, HTTPS POST name=value with ADIF | yes: ACTION=FETCH, OPTION=MODSINCE:date;STATUS:CONFIRMED;TYPE:ADIF, with the same key, as Wavelog does it (application/controllers/Qrz.php, about line 466). In ADIF: `qrzcom_qso_download_status` and `_date` | API key per callsign and per logbook; paid (XML) subscription | OpenX6X00 `rootfs/usr/sbin/x6100-qrz` works, with tests in `tools/qrz_auto` |
| LoTW | sign with TrustedQSL's library (open source C++), then POST the signed file to https://lotw.arrl.org/lotw/upload | GET https://lotw.arrl.org/lotwuser/lotwreport.adi, with qso_qslsince | callsign certificate (.p12, put on by the web page), station place from the contact's own grid square (not the one in Settings) and country, web password only for confirmations | lotw.arrl.org/lotw-help/developer-submit-qsos and developer-query-qsos-qsls. OpenX6X00 has none. The password goes in the address: never write that address to any log. Never send a contact twice |
| eQSL | POST a file to https://www.eQSL.cc/qslcard/ImportADIF.cfm, with `PROGRAMID` OX62 in its header, which eQSL asks for | DownloadInBox.cfm, a page that links to an ADIF file | username, password, nickname of the place | eqsl.cc ImportADIF.txt, DownloadInBox.txt; `x6100-eqsl`, `tools/eqsl` |
| Club Log | its REST service, https://clublog.org/api/v1: `POST /qso` for one (a JSON body, or the ADIF record as text in `adif`), `POST /qso/batch` for up to 100 (its rules want older contacts sent this way, never one at a time) | `GET /logs/{call}/matches`, with `since` (the day the match was made) and `cursor`; only where both stations use Club Log | a token, made in Club Log under Settings, API. Never their password | clublog.org/support/knowledgebase/rest-api. **OX62 needs no key of its own** (clublog.org/requestapikey.php). The older way (realtime.php, putlogs.php, getmatches.php with a program's key), as OpenX6X00, QLog and Wavelog have it, is closed to new programs: don't copy it. 201 created, 200 duplicate or updated: all count as sent. 401 or 403: stop at once until the token is changed, or Club Log blocks the address. 429: wait as long as Retry-After says. 60 requests a minute, 500 a day besides sending, 10,000 contacts a day. Never send `clear=1`: it empties the user's log. Its Test mode tokens check without changing anything: use one for the real test |
| Wavelog | api/qso, JSON with ADIF | api/get_contacts_adif with qsl_filter | address, read and write key, station profile (or by callsign) | docs.wavelog.org; `x6100-wavelog` |
| World Radio League | POST /v1/contacts, 60 a minute, 5,000 a day | none in its guide | key, logbook | api.worldradioleague.com/v1/llms.txt; `x6100-wrl`, `tools/wrl_auto` |

**By file:** POTA (its guide names only its own upload page and email), SOTA (its programming interface needs permission first for software written with AI: ask before using), GMA (live logging needs a number it gives to each program; OpenX6X00 has its own), and anything else that reads ADIF. **Export by activation:** the web page offers "Your hill or park" as a choice, one file for each.

**Who does what.** Logbook keeps, for each contact and site, a row: `contact`, `site`, `state` (waiting, sending, sent, confirmed, refused, unknown), `at`, `reason`. It makes the rows when a contact is saved, for the sites that are on. A contact saved in Morse's Chat before it's over (`open`) makes them when it's over: after a goodbye, on another band or mode, when you close Chat, after 10 minutes without a word, or at the next start. The Online service does everything on the network, and signs for LoTW: it asks Logbook what waits (`uploads {site, limit}`), and reports each answer (`upload_done {id, site, state, reason}`). Logbook itself never touches the network. Sending wakes when a contact's hour is up, when the network comes, and every five minutes while something waits; the wait doubles after each failure, up to an hour. Confirmations once a day, and with Sync now. With Auto sync off, neither happens until Sync now.

**Rules**
- **A contact waits an hour before it's sent** (owner, 31 December), so that a mistake can still be put right. The hour runs from when it was saved, or from when it was over if it was saved during the contact; a correction doesn't start it again, and time with the radio off counts. It's kept with the contact as `send_after` (UTC seconds), and `uploads` gives out nothing before then. **Sync now** (owner, 31 December, in place of Send now) sends everything that waits at once and fetches the confirmations; with no site turned on it's dimmed, "Turn on a site first." **Auto sync** (Settings, Connect, Logbook; `logbook.auto_sync`, on) can be turned off: then contacts stay Waiting, and can be edited, until Sync now is pressed. Turned on again: what has waited its hour goes. The Online column says Waiting meanwhile. No network by then: it goes when there is one. The clock not set: the hour runs on the radio's own running time, and starts again after a restart.
- One way of working for all four, in place of OpenX6X00's five separate ones. Only the part that talks to a site differs.
- **Sync now tries refused ones again too,** corrected or not, because the key or login may have been what was wrong. One that's on another site already is locked, so nothing else would ever send it. Its status line: "QRZ refused it: ... It's on LoTW, so it can't be changed here."
- `sending` is written to disk before the request goes, so a power cut can't make a second copy. After a start, `sending` becomes `unknown`: ask the site where it can be asked, else show "Sent, not confirmed by QRZ. Check there." and don't send it again by itself.
- A duplicate counts as sent. Three refusals of a key or login in a row stop that site, with a notice, until it is changed.
- From the moment it is on: only contacts saved since then, whatever their own date. Older contacts: "Send 248 older contacts to LoTW?" Cancel, Send. Those already marked for that site are left out.
- **A contact can be edited until it has gone to a site** (owner, 31 December: "allow editing of all the details in a contact until it's been synced. As soon as it's been synced to any provider, editing is disabled"). On the radio and on the web page alike:
  - Every row can be corrected while the contact is on the radio only: no site on, Waiting, or Refused.
  - From the moment it is being sent to any one site (`sending`, `sent`, `unknown`, `confirmed`) no row can be changed. The form opens to read; Save QSO and Correct are dimmed: "It's on QRZ, so it can't be changed here." LoTW never deletes what was sent (lotw.arrl.org/lotw-help/submitting-qsos): with the same callsign, date, time to the second, band and mode it takes over the rest, such as a grid square, and anything else becomes a second one beside the wrong one. So never send a corrected one by itself. The way to put it right is to delete it here and add it again with New, in that order, because the same callsign, band, mode and minute would be refused. The sites may keep what they had; a wrong one simply never gets confirmed. eQSL turns down a duplicate and documents no change; Club Log deletes by its own number; QRZ's page couldn't be read (QLog replaces there). The service refuses too (`contact_change`), not only the screen, and the check and the start of sending can't cross.
  - **Locked by its own marks too,** because a contact from a file or a backup may have no row in the queue: `lotw_qsl_sent` or `eqsl_qsl_sent` Y, `qrzcom_` or `clublog_qso_upload_status` Y or M, `lotw_` or `eqsl_qsl_rcvd` Y, `qrzcom_qso_download_status` Y, or a Club Log match. M (changed since it was sent) only ever comes in with another program's log. The queue is in the backup, and `sending` comes back as `unknown`.
  - Still possible: deleting it from the radio (the question says it stays on the site), and marking that a paper card was sent or came, which isn't a detail of the contact and comes weeks later.
  - Heard: rows you added, everything; rows the decoders made, callsign, name and note. Recordings and Pictures: name and note. None of these goes to a site.
- What comes back only marks a contact as confirmed (`confirmed` {site, date}); it never changes, adds or deletes one.
- CB contacts (11 m) and contacts without a mode are never sent.
- **What a site says,** on its page and in its row, is one of these, and a site's own reason comes after its name as it is:

| Site | Words |
|---|---|
| LoTW | "Add your certificate on the web page first.", "Add your username and password from LoTW to get confirmations.", "LoTW refused the username or the password.", "LoTW doesn't answer as it should." For one contact: "LoTW doesn't know this mode.", "LoTW doesn't know this band.", "LoTW doesn't know this satellite.", "LoTW doesn't take a callsign like this.", "It has no day or time." |
| The certificate, on the web page | "That isn't a certificate file. It ends in .p12.", "That isn't the password of this file.", "There's no callsign certificate in that file.", "This certificate has ended. Ask LoTW for a new one." |
| QRZ | "Add your API key from QRZ first.", "QRZ refused the key. Is it the right one, and is your subscription paid?", "QRZ doesn't say why.", "QRZ doesn't answer as it should." |
| eQSL | "Add your username from eQSL first.", "Add your password from eQSL first." |
| Club Log | "Type your callsign first, in Settings.", "Add your token from Club Log first.", "Club Log refused the token.", "That's a token for trying out: Club Log keeps nothing that is sent with it.", "Club Log doesn't say why.", "Club Log doesn't answer as it should." |
| Sync now | "There's no internet." or, straight after another one, "Try again in a moment." |
- Keys, passwords and the certificate: with the other secrets, never shown again, never in logs, fault reports, screenshots or MCP; in a backup only when Backup's "passwords" is on. HTTPS always checked.
- Nothing is sent to a site that isn't on. MCP can see the states and can't start anything.

**Name and place from HamQTH:** its free callbook, `/api/v2/callbook/{callsign}` after a login with the user's own account (hamqth.com/developers.php). Online asks once for each callsign, when the callsign row is left, and fills only empty rows; the note says "filled in from HamQTH". Off without an account. Its answer's fields must be looked up when building.

**ADIF in** (web page): "Bring in a file" shows how many are new, how many are there already and how many can't be read, and only then adds them. They are never sent to a site by themselves. **Already there:** a contact saved before has the same callsign, band and mode within 15 minutes. Each saved contact counts for one line only, the nearest in time, and two lines of the same file are only the same when the minute is: you may talk to somebody again straight away. This rule is for files; what a person types goes by the minute.

**Tests:** a pretend server for each site that accepts, says duplicate, refuses, answers rubbish, drops the line before and after taking the contact; power cut at each step; all four at once with 300 waiting. A real account is needed once for each before it is called working.

## ADIF: the logbook's format (owner, 31 December; wins over the names in "Data and actions" above)

ADIF 3.1.8, https://www.adif.org/318/ADIF_318.htm. ADIF is made for passing logs between programs and says itself that it is "not a database schema definition", so the log is kept in SQLite and only its words are ADIF's. QLog (SQLite, `res/sql/migration_016.sql`) and Wavelog (MySQL, `COL_...`) do the same.

- **One column for each ADIF field we use** (and those in "Data and calls" below), in small letters, with ADIF's own values: `call`, `qso_date`, `time_on`, `qso_date_off`, `time_off`, `band`, `freq` (MHz), `mode`, `submode`, `rst_sent`, `rst_rcvd`, `name`, `qth`, `gridsquare`, `comment`, `notes` (the note on the form), `tx_pwr`, `station_callsign`, `my_gridsquare`, `dxcc`, `country`, `sota_ref`, `my_sota_ref`, `pota_ref`, `my_pota_ref`, `wwff_ref`, `my_wwff_ref`, `sig`, `sig_info`, `my_sig`, `my_sig_info`.
- **Where a contact stands online too:** `lotw_qsl_sent`, `lotw_qslsdate`, `lotw_qsl_rcvd`, `lotw_qslrdate`, the same four for `eqsl_`, `qrzcom_qso_upload_status` and `_date`, `qrzcom_qso_download_status` and `_date`, `clublog_qso_upload_status` and `_date`. For a Club Log match, ADIF's own field if it has one (look it up), else `app_ox62_clublog_match_date`. Values from ADIF: sent Y, N, R, Q (queued), I; received Y, N, R, I; upload Y, N, M (changed since it was sent). So the marks go along when a log moves to another program. "Refused", "sending", the reason and the time of the next try belong to the queue, not to the contact.
- **Every other field in a log that is brought in** goes in `fields` (JSON, name and value, as it came) and comes out again on export. ADIF doesn't ask for that, and nothing of yours gets lost.
- **Screen words** (USB, FT4, Olivia 8/250) are made from `mode` and `submode`, never kept. Search and sorting use a stored `at` (UTC seconds), worked out from the date and time.
- **The doors use the same names** as the columns. Radio's `hz` stays Hz everywhere else; Logbook turns it into `freq` in one place, with 6 decimals.
- **Heard is not a log of contacts** and isn't ADIF: it is our own small table and never leaves with an export.
- **Files:** ADI is read and written (plain ASCII, as ADIF asks). ADX, its XML form, isn't needed: ADIF says programs don't have to.
- **Tests:** ADIF's own test file in and out again with nothing lost; logs from Wavelog, QLog, WSJT-X and OpenX6X00; a field we don't know; wrong lengths; 20,000 contacts.

## View: list or map, in Contacts and in Heard (owner, 31 December; wins over everything above)

"All relevant pages on the logbook should have the second button be the show map / show list toggle", in place of Find. Button 2 is **View** (31 December: "rather than show list, it should say view list, view map"), with List or Map under it, in both. Recordings and Pictures have no places, so no View there.

| | 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|
| Contacts, list | List Contacts | View List | Open | Sites | New |
| Contacts, map | List Contacts | View Map | Open | Sites | Zoom |
| Heard, list | List Heard | View List | Open | Delete | New |
| Heard, map | List Heard | View Map | Open | Time | Zoom |

- **The Contacts map is the Heard map with other dots:** one for each station on the band shown. Filled: at least one contact confirmed. Ring: none yet. With no site on and nothing confirmed, all are filled and the two words under the map go. No grid square: a small square in the middle of the country, as in Heard.
- **At the right:** callsign; country and grid square; distance and direction; frequency and mode; "Sent 55, received 57"; date and time UTC; "Confirmed on LoTW", "Sent", "Waiting", "Refused" or nothing. Several contacts with one station: the newest, and "3 contacts" after the callsign.
- **Knobs:** the outer ring steps through the stations from west to east, the inner ring through the bands, a press opens the newest contact. The chosen contact stays chosen when View is pressed.
- **View, Zoom** are remembered for Contacts and Heard apart.
- **There is no Find on the radio.** It is on the web page, for both lists. "Contacted twice, 12 Dec" still shows as soon as a callsign is typed in New contact.
- Logbook gets `contacts_map {band, since}`, the same shape as `heard_map` with `confirmed` added.

## Adding by hand (owner, 31 December; wins over everything above)

"The logbook should have full support for manually adding entries to basically anywhere that makes sense inside the logbook app", "both on the web page and in the radio". Pictures: `$S/ox/byhand/radio.png` and `$S/ox/byhand/web.png`, made by `doc_byhand.js` and `doc_byweb.js` there.

| Page | On the radio | On the web page |
|---|---|---|
| Contacts | **New**, for now or for any earlier day | **New contact**, **Type in a paper log** (many at once), **Bring in a file** (ADIF) |
| Heard | **New**, for what you heard yourself: a voice, Morse by ear, a broadcast station | **New in Heard**, **Type in a paper log**, and what a file marks as only heard |
| Recordings | **Record** what you're tuned to; a name and a note | the name and note, **Add a recording** |
| Pictures | hold GEN for a screenshot; a name and a note | the name and note, **Add a picture** |

Whatever you added can be corrected and deleted, one at a time, in the same place on every page. A contact that's on a site is the one exception ("Rules" above): only its paper card can still be marked.

### The five buttons

| Where | 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|
| Contacts, list | List Contacts | View List | Open | Sites | New |
| Contacts, map | List Contacts | View Map | Open | Sites | Zoom |
| Heard, list | List Heard | View List | **Open** | **Delete** | **New** |
| Heard, map | List Heard | View Map | **Open** | **Time** | Zoom |
| Recordings | List Recordings | **Add** or **Correct**, "Name, note" | Play or Stop | **Delete** | **Record**, then **Stop** with the time |
| Pictures | List Pictures | **Add** or **Correct**, "Name, note" | Open | **Delete** | empty |
| New contact | Cancel; Back once it's saved | Save QSO | Correct or Add, with the row's name | empty | empty |
| A saved contact | Back | Save QSO | Correct or Add, with the row's name | empty | **Delete** |
| New in Heard | Back | **Save** | Correct or Add, with the row's name | empty | empty |
| An entry in Heard | Back | Save, dimmed until something is changed | Correct or Add, with the row's name | **Listen to**, with the frequency | empty |
| Name and note | Back | empty | Correct or Add, with the row's name | empty | empty |

- **What moved, and why.** Adding is on 5 in every list. Delete is on 4 in Heard, Recordings and Pictures; a contact is deleted from inside, on 5, after a look at it (decision 48), so stepping through List never puts Delete under a finger that wanted New. In Heard a press opens the row, as in Contacts, because a row can be corrected now; tuning there is one press further, on 4. Time is only on the map: the list has the time in every row, newest first. Zoom is only on the map, where it works.
- **Clear is only on the web page.** On the radio nothing needs it: the oldest go by themselves. Beside Delete it would be one slip away from an empty list.
- **Button 3 on a row that can't be changed** is dimmed and says why: "It's on QRZ, so it can't be changed here." or "The radio measured this." It's empty only on Mode, where nothing is typed.

**Delete asks** (notices.md: 1 Cancel, 5 Delete, the rest empty):

| What | Question | Under it |
|---|---|---|
| A contact | "Delete the contact with DL0CALL?" | "31 December 14:31 UTC, 14.285 MHz USB. You can't bring it back." |
| One that's on a site | the same | "It stays on LoTW and QRZ. You can't bring it back here." |
| Heard, read by a decoder | "Delete JA0CALL from Heard?" | "14.074 MHz FT8, heard 6 times. It comes back if it's heard again." |
| Heard, added by you | "Delete Radio Habana Cuba from Heard?" | "31 December 00:12 UTC, 11.760 MHz AM. You can't bring it back." |

### New contact

**Holding APP** opens it while you talk on a ham band, with the keyboard for the callsign open (decision 62, `apps-menu.md`).

16 rows. The outer ring goes round, so from Callsign one click back is Time and two is Date. Under button 3 the row's name is short: Report, Hill or park, Frequency, Your grid, Paper card.

| Row | Starts as | Inner ring | A press types |
|---|---|---|---|
| Callsign | empty, or from Activity | the last six callsigns in Heard on this band, with their grid square: your choice, nothing comes over by itself | the callsign |
| Report sent, Report received | 59, 599 or empty, by the mode, until you touch them | as above | 12 at most. A number or letters given in a contest go behind it: "59 001" |
| Name, Place, Grid square, Their hill or park, Note | as above | as above | as above |
| Your hill or park | as above; empty for an earlier contact | the last five | 15 at most |
| Frequency or band | where the radio sends (with SPL or XIT on, that isn't where it listens) | the band, 160m to 70cm. On an empty row it starts on the band the radio is on; back on the first band, the frequency is there again | "14.285, or just 20m", as the note on an empty row says. Also what this radio can't tune |
| Mode | the radio's | SSB, USB, LSB, CW, AM, FM, RTTY, PSK31, PSK63, FT8, FT4, JS8, Olivia, SSTV, and the one it has | nothing |
| Power | what it's set to | 0.5 W a click | watts, or nothing |
| Your callsign, Your grid square | as in Settings | nothing | an earlier callsign, or where you were: LoTW needs them right |
| Date | today, as "31 Dec 2026" | a day a click | eight figures, year first; the pad puts the dashes in: 2019-05-03 |
| Time | when the callsign was typed | a minute a click | four figures: 14:31 |

- **SSB** is there for old logs, which don't say which side. It stays SSB; nothing is guessed.
- **The note on Date** is the weekday and how long ago: "Thursday, today", "Tuesday, 2 days ago". Where your own day is another one: "UTC. 1 Jan where you are". **On Time:** "UTC. 15:31 your time", or "UTC, the same as yours".
- **On the number pad** button 5 is **Done** and Point is dimmed for a date and a time; the unit's place says "year, month, day" (`go-to-frequency.md`).

**The status line** says the first of these that's true: what's missing ("An earlier contact: add its time, frequency and mode.", only what still is); that it's locked ("It's on LoTW and QRZ, so only the paper card can be marked."); "Turn the inner ring to change it."; "More below: ...". The second line, on a contact that waits: "Can be corrected until 01:14 UTC.", with Auto sync off "Can be corrected until you press Sync now." On a locked one: "Something wrong? Delete it and add it again with New."

**An earlier contact.** There's no second kind of form. It's an earlier contact as soon as you set Date, or Date and Time, to more than an hour ago. Frequency, mode and power that came from the radio are emptied then, because they say nothing about back then, and with another day the time too. What you typed stays, and turned back to now it all fills in again. The first click of the inner ring on an empty Time brings back the one it had. The header says the day, "New contact, 3 May 2019".

**The end** is the moment of saving, when that's less than an hour after Time. Otherwise there's none.

**Near midnight.** Turning Time past midnight takes the date with it. A time you type that's still to come, with Date untouched, is yesterday's, and the header says the day.

**Several in a row.** After saving an earlier contact, the next New starts with the same date, frequency or band, mode, power, your callsign, your grid square and your hill or park. Time is empty, and the inner ring's first click brings the last contact's, to go on from. It ends when you turn Date to today, when the radio sends, and when you leave Logbook. Activity's Log always starts from now. A contact you've just had, saved after midnight UTC, isn't an earlier one: nobody set its time.

**Correcting.** On a saved contact only what you change is checked, and whether it's now the same as another: one from an old log without a mode can still get a note or a paper card.
- Another callsign: country and distance are worked out again, and what was filled in for the wrong one goes. So does what an old log said about the other station: COUNTRY, DXCC, CQZ, ITUZ, CONT, STATE, CNTY, PFX, REGION, ADDRESS, EMAIL, QSL_VIA.
- Another time: the end moves with it. An end without a date that's earlier than the start is the next day, as in ADIF.
- Another hill or park: only the reference that's shown changes. Others the contact has stay, and the status line names them.
- A callsign with something added (F0CALL/P) gets only the name from an earlier contact or HamQTH, not the place, because they're somewhere else today.

**Cancel or Back** with something unsaved asks "Save the contact with DL0CALL?", "Save the changes to DL0CALL?" or "Save Radio Habana Cuba to Heard?": **Keep editing** (1), **Don't save** (4), **Save** (5; for a contact Save QSO). What the radio filled in by itself is nothing to ask about.

**After saving** the list opens on the new entry. When the band shown would hide it, the list goes to All bands. The message is "Saved to Contacts.", and where it goes to a site "Saved. It goes to LoTW and QRZ in an hour.", or with Auto sync off "Saved. It goes to LoTW and QRZ with Sync now."

**Paper cards.** A saved contact has two rows more at the end, **Paper card sent** and **Paper card received**: empty, or a date. On an empty one button 3 is Add, and one press puts today in. After that the inner ring moves it by a day, and Correct types another date; emptied, it's gone. They can be marked at any time, also on a contact that's locked, which opens on Paper card received: the list shows the rest already. A card received counts as Confirmed, in the list and on the map, and the status line says "Paper card came 12 Dec 2026". Marking one never sends anything. What came in with a file is shown as it is until you change it: "Yes" without a date, "Asked for", "To be sent", "Doesn't count".

**To the sites.** What you save with New or type in goes to the sites you've turned on, after its hour, whatever its date. What comes in with a file goes only when you ask (Older contacts). A contact a site can't take, under another callsign or from outside the certificate's dates, waits for that site and doesn't count among the refusals that stop it. The status line says why: "QRZ's key is for N0CALL.", "LoTW's certificate is for contacts from 1 June 2026." The Online column then goes by the other sites, if there are any.

**The note is yours.** It's kept as ADIF's `notes`, which is for your own eyes; `comment` is meant for the other station. A comment that came in with a file stays, Find looks in it, and the status line shows it when there's no note. No site gets either, nor anything else a file said. A site gets: both callsigns, date and time, band, frequency, mode, reports, power, name, place, both grid squares, hills, parks and islands.

**With no callsign of your own set** Logbook opens on Heard the first time, and empty Contacts says "Contacts are people you've talked to. What you've heard is under List, Heard." In the form: "Your callsign is empty. Add it here, or for good in Settings, System."

### What's checked

Logbook checks, so the words are the same on the radio and on the web page. Refused, the form stays, and the ring goes to the row it's about; on the web page the cursor goes into that box.

| When | Words |
|---|---|
| No callsign; not one | "Add their callsign first." "That isn't a callsign." |
| No time, frequency or mode; the clock isn't set | "Add the time first." "Add the frequency first." "Add the mode first." "Add the date and time first." |
| More than 5 minutes ahead (not checked while the clock isn't set) | "That time is still to come." |
| 31 February; 25:10; before 1930 | "There's no such date. Type it like 2019-05-03." "There's no such time." "The logbook goes back to 1930." |
| Grid square, power, band, frequency or mode that can't be | "A grid square looks like this: IO91WM." "That power isn't right." "That isn't a band." "That isn't a frequency." "That isn't a mode." |
| The same callsign, band, mode and minute, also after correcting | "That contact is saved already." |
| Heard: no station; the same station, band, mode and minute as another of yours | "Add a callsign or a name first." "That entry is saved already." |
| Gone meanwhile | "That entry isn't there any more." |

Only a note beside the row, because it can be right: "No country found. Check it.", "Not a ham band, so it goes to no site.", "Saved already at 14:31" (same band and mode, less than 15 minutes apart).

- **A callsign** has 3 to 15 letters, figures and /, at least one letter and one figure, and no / at either end. On 11m (CB) a name will do, "Silver Fox", because it goes to no site.
- **Frequency or band** reads what paper logs say. In a contact 1.8, 3.5, 7, 10, 14, 18, 21, 24, 28, 50 and 144 are the band, not 14.000 MHz. A whole number from 500 to 29999 is kHz, as on the number pad, apart from 902 to 928 and 1240 to 1300, which are ham bands in MHz. The note shows what it became: "14.285 MHz, 20m".
- **Hills and parks:** a park has 4 or 5 figures (DE-0123), also with an area behind it (US-0001@US-ME) or two with a comma between them. AF, AN, AS, EU, NA, OC or SA with three figures (EU-005) is an **Island**. Today's rule takes that for a park.
- **A mode a file brings** is kept as it is. Only what's typed or chosen has to be one of ADIF's.

### New in Heard

For whoever listens: no decoder writes down a voice or a broadcast station. The same form with 9 rows. On a known station it's New, then Save.

| Row | Starts as | Inner ring | A press types |
|---|---|---|---|
| Station | the station's name, when Stations knows who this is; else empty | nothing | a callsign or a name, 31 at most: "DL0CALL", "Radio Habana Cuba". One word with a letter and a figure is put in capitals |
| Signal | the strongest of the last minute on this frequency, "S7": by now they may have stopped talking | S1 to S9, S9+10, S9+20, S9+40 | 6 at most, such as 57 or 45444 |
| Their name, Grid square, Note | empty; the note is empty or Activity's hill or park | nothing | as in a contact |
| Frequency or band, Mode, Date, Time | as in a contact, with the same rules for an earlier one. Station and Signal are emptied then as well, unless you typed them | | |

- **Country and flag** come from Stations: by the name when it knows it; by the callsign only when it is one and on a ham band. Else they're empty, and nothing is said: a pilot has no country here.
- **Distance:** from the grid square, or from the transmitter's place when Stations knows it; else empty.
- **With no callsign of your own set, Activity's Log opens this form** instead of New contact: you can't have had a contact yet.
- **What you added** can be corrected in every row. **What a decoder read:** the callsign, name and note. A corrected callsign that has a row already on that band and mode: the two become one, with the corrected row's name and note where it has any.
- **Yours stay.** Rows you added are never joined with a decoder's. They, and rows with a name, a note or a callsign of yours, don't count towards the 10,000 and stay when the list is cleared.
- **Yours are easy to find.** In Heard the inner ring steps through All bands, **Added by you**, then the bands; otherwise FT8 has pushed them down within the hour. The page's list of bands has it too.
- **Status line** for one of yours: "Radio Habana Cuba. 11.760 MHz AM. Added by you.", then the note. In the form, a name too long for the note beside it moves that note there: "Cuba, 7,500 km. More below: date, time". The column is called **Station** now. A long name runs on into Band, which is empty outside the ham bands, and is cut with "...".
- **Report stations heard** sends only what a decoder read under that very callsign, never rows you added or a callsign you corrected: the public map is for what radios really decoded.
- Empty: "Nothing heard yet. New adds one, and Digital modes adds what it reads."

### Recordings and Pictures

- **Name** (31 at most) stands in the last column in place of "20m" or "Screenshot"; what the radio had stands in the status line, "Empty the name and it says 20m again.", and comes back when you do. **Note** (63 at most) is in the status line. Both are kept in the file itself, so they go along when it's downloaded. The file's own name stays.
- **Typed is saved.** Button 5 of the keyboard says **Save** here, so the page has no Save of its own and nothing is ever unsaved.
- **Record** is the same as in Playback, from 5 seconds ago. Leaving Recordings stops and saves it: "Recording saved in Logbook." While it runs, Play says "Stop the recording first."
- Empty: "Nothing recorded yet. Record starts one." "No pictures yet. Hold GEN for a screenshot, or add one on the web page."
- **Add a recording** (web page), for what your phone or another radio recorded, so that it's all in one place: any sound file the browser can play, 10 minutes at most. The browser turns it into WAV of the same kind as the radio's own, so the radio needs nothing for that. Name and note, and the date and time from the file; frequency and mode if you know them.
- **Add a picture** (web page), such as a photo of a paper card. The browser makes it a JPEG of 2,000 dots at most along the longer side, so nobody has to think about size or kind. Below it: "To mark that the card came, open the contact." It's the same store as Add picture in SSTV, so it can be sent too. "What it is": "Your own".

### The web page

- **Above every list:** Contacts, Heard, Recordings, Pictures, then the buttons that add. A click on a row or dot opens the same form, with the rows in the radio's order on one page. **Cancel, then Save QSO,** in that order everywhere; Listen to and Delete behind them. Only what you changed is sent.
- **On a phone** the page scrolls, with all its rows, and Cancel and Save QSO stay at the bottom. The notes are cut short there: "Thu", "UTC". After saving you're back in the list. Find is above the list, with the bands and dates behind the button beside it. Whatever else the page can do (Bring in a file, Export, Sites, Clear) is behind the button with three dots.
- **Date and Time** are plain boxes that show "3 May 2019" and "14:31", and take 2019-05-03 and 1431 too. The small calendar opens the browser's own. A phone uses its own for both. Mode is the browser's list.
- After an earlier contact the form stays open for the next where the window is wide enough to show the list as well, with the same things kept as on the radio.
- **Type in a paper log** is a table: Date, UTC, Callsign, MHz or band, Mode, Sent, Received, Name, Note. In Heard: Station and Signal in place of Callsign and the reports. Your callsign, grid square, power and hill or park stand once above it, for all lines. Enter starts a new line with the cursor in UTC. It takes date, band and mode from the one above, and the reports start at 59 or 599, as in the form. Above it: "Times are UTC. Each new line starts like the one above."
- **Each line says how it stands:** its country, what's missing ("Add the time first."), "Saved already at 14:31" where that may be right, or "Already there", by the same rule as New: the same callsign, band, mode and minute. The small cross at its end takes a line out. Nothing is saved until you press **Save 34 contacts**, and then: "Saved 34 contacts. They go to LoTW and QRZ in an hour. Until then you can correct them." Saved lines and those already there go, and lines with something missing stay. Until it's saved, all of it is kept in that browser only, also when the page is closed. 500 lines at most. Where the window is too narrow for the table, as on a phone, the button isn't there and New contact does it, one after the other.
- **Bring in a file** says "248 new contacts, 12 only heard, 3 already there". Entries with ADIF's `SWL` = Y go to Heard as yours, with callsign, time, band, mode, report, name and note. That's less than the file has and doesn't come out with Export, so it adds: "Keep the file."
- **Clear,** above Heard: "Delete the 1,192 stations the radio read by itself?" with "The 12 you added or wrote in stay.", Cancel, Delete.
- **In the list of Heard** a row of yours has "you" behind the station; on a phone it says "added by you". A frequency outside the ham bands stands under Band.
- Adding and correcting don't need control of the radio. Listen to does.

### Data and calls

- **New ADIF columns:** `qsl_sent`, `qslsdate`, `qsl_rcvd`, `qslrdate`, `iota`, `my_iota`, `stx`, `stx_string`, `srx`, `srx_string`, `notes`. The two reports are taken apart at the first space: only figures go to `stx` and `srx`, anything else to the `_string` ones. Where a file has both, the number is shown and the other stays. The report itself has 10 at most, with the contest number 12. Others about cards from a file stay in `fields`.
- **A paper card:** a date is written as Y with the date; an empty row as N without one. `qsl_rcvd` V is only for reading: it becomes Y, with DXCC:card, DXCC_BAND:card and DXCC_MODE:card in `credit_granted`, as ADIF asks. LoTW's and eQSL's V the same, with `:lotw` and eQSL's own.
- **Our own column `filled`:** the names of the fields that HamQTH or an earlier contact filled in. One you type leaves it. Never in a file.
- **Heard's own table:** `id`, `source` (`you`, `digital` or `morse`, set by Logbook from who asks), `corrected`, `decoded` (when a decoder last read that callsign itself; Report stations heard goes by this), `call` (or a name), `band`, `mode`, `hz` (0 with only a band), `grid`, `snr`, `dbm`, `signal`, `name`, `note`, `first`, `last`, `times`, `country`, `flag`, `lat`, `lon`. One row for each callsign, band and mode only where `source` isn't `you`. Hearing it again never touches `name` and `note`. A deleted `id` never comes back. Never in an ADIF file.
- **A backup** has Heard with every column, and the queue. Names and rows with only a band come back too; a row that can't be read is left out and never stops the rest. The same entry of yours doesn't come in twice.
- **Files** have a route of their own on the web server, which writes them to `/data/ox62/web` as they arrive (not to memory) and hands on the name. Refused under 500 MB free. Everything else keeps the limit of 64 KB, apart from typed lines (500) and an ADIF file (4 MB). Ten minutes of sound are 29 MB (one channel, 24 kHz, 16 bit).

| Door | Call | Who |
|---|---|---|
| Look | `contacts`, `heard` also take `around {id}`, for the page of the list with that entry; `heard` also takes `source`; its rows have `id`, `source`, `name`, `note` | everyone. MCP reads `source` too, so it can tell what a person wrote |
| Change | `contact_add`, `contact_change {id, …}` | Display, Web, Digital, Morse: Morse and the digital modes add what comes later to the same entry |
| Change | `contact_delete {id}` | Display, Web |
| Change | `contacts_add {contacts, only_check}`, `heard_write {entries, only_check}`, at most 500: for each line `id`, or `already`, or `why`, and the country | Display, Web |
| Change | `heard_change {id, …}`, `heard_delete {id}` | Display, Web |
| Change | `heard_clear` | Web |
| Listen, as in docs/services.md | `heard_add` | Digital, Morse |
| Change of Sound | `recording_change {file, name, note}`, `recording_add {file, …}` | Display, Web |
| Change of Digital, Weather, Display | `picture_change {file, name, note}`; Digital's `picture_add {file}` | Display, Web |

MCP and the user `ox62` have no Change door. So neither can add, correct or delete a contact, write in Heard, or change or delete a recording or a picture. What the decoders read while MCP listens goes in Heard as always, and MCP can make a recording.

### Tests

- A contact for 2019 typed on 40m only: saved with no frequency, no end, and nothing from the radio. The next New has its date and no time, and Save QSO is refused until there is one; after GEN it's today again. The radio sends in between: today again. Date turned back to today: the radio's frequency is there.
- Begun 23:58, saved 00:03, New at 00:05: today's date, 00:05, the radio's frequency. At 00:10 23:50 typed: yesterday. Typed yesterday, saved today after a restart: no end.
- A callsign corrected: the wrong one's name, country and DXCC are gone, a name you typed stays. ADIF's 2355 to 0100: the name corrected, a card marked, moved by three days: always 65 minutes long. A second park is still there after the hill was corrected.
- Each refusal above, on the radio, on the web page and in the table, with the same words. A saved contact stays as it was when a correction is refused.
- On a site, by the queue or only by its marks: every field refused, the two card rows taken, nothing sent again. Deleted and added again: saved. A note or a comment never reaches a pretend site.
- Refused by QRZ, taken by LoTW: Sync now tries QRZ again.
- A log with the same station at 14:00 and 14:10: two contacts; brought in again: both already there; a log whose clock was 4 minutes off: already there.
- A hearing typed in for last year beside a decoded one gives two rows; 11,000 decodes and Clear leave it; PSK Reporter doesn't get it.
- "Speedbird 12" on 121.5 MHz: no country. "Radio Habana Cuba": Cuba.
- A decoded row's note stays when it's heard again. DL0CAL corrected to DL0CALL, already there: one row, times added up; DL0CALL decoded again is reported, before that not.
- MCP's user and `ox62`: every call on Change refused by D-Bus, `heard_add` too.
- 500 typed lines: saved in one go or, with the card full, not at all; time it on the radio's processor. Saved twice: the second time 500 already there.
- A backup with "Radio Habana Cuba", a row with only a band and one damaged row: everything but the damaged one is back.
- ADIF's own test file in and out again with nothing lost, apart from entries with `SWL` = Y.
- Two presses of button 4 in Heard: nothing is gone.
- A name and note survive a download, a restart and a system update.

### Left out

A second mode for old contacts, contest numbers that count up, more about paper cards (by bureau, printing, a picture tied to a contact: name it "Card from DL0CALL"), marking LoTW, QRZ, eQSL or Club Log by hand, a button that makes a contact of a station heard, correcting many at once, undo (Delete asks first, and there's the backup).
