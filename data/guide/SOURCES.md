# Sources of the Field guide

One line each: where, and which fact. The guide's own pages don't show them. Written 31 December 2026, and checked by a second reader the same day, except for the pages that were added after that: handy, noise-kinds, noise-hunt and earth. Nothing here was tried on a real X6200.

"DESIGN.md" is OX62's own design, and "spec/" and "maps/" are the working papers that go with it (not in this repository): what an app or a button does was taken only from there, unless a line says otherwise. "stations.db" is what tools/stations makes from the lists in data/stations and from the EiBi list B26 (25 October 2026 to 28 March 2027).

"Search extract" means that only a search engine's summary of the page was read, because the site refused the download. "Worked out" means that we calculated it. "No source" marks what is general experience of listeners.

What gets old, and has to be looked at again: the sunspots (10m, sun-and-sky and the forecasts), everything from the EiBi list, the American weather fax, 909 kHz, and the examples of licences.

## Used often

- **Manual**: Xiegu X6200 User Manual, Rev. 05, https://radioddity.s3.amazonaws.com/Xiegu_X6200_Manual_20240925.pdf
- **IARU Ethics**: IARU Ethics and Operating Procedures for the Radio Amateur, 4th edition, v4.2.0 (2026), https://www.iaru-r1.org/wp-content/uploads/2026/07/IARU-Ethics-and-Operating-Procedures-for-the-Radio-Amateur-4th-Ed-v4.2.0_F.pdf
- **ITU RR**: ITU Radio Regulations, edition of 2020, Volume I, https://eclass-b.uoa.gr/modules/document/file.php/LAW835/RR-2020-00013-Vol.I-EA5.pdf
- **ITU Handbook 52**: Amateur and amateur-satellite services, edition of 2026, https://www.itu.int/dms_pub/itu-r/opb/hdb/R-HDB-52-2026-PDF-E.pdf
- **Table**: the international table of frequencies as printed by the FCC, https://transition.fcc.gov/oet/spectrum/table/fcctable.pdf (1 July 2022): the edges of every band in the three regions
- **R1 plan**: IARU Region 1 HF band plan, https://www.iaru-r1.org/wp-content/uploads/2021/06/hf_r1_bandplan.pdf
- **R2 plan**: IARU Region 2 band plan, https://www.iaru-r2.org/wp-content/uploads/2020/02/IARU-Region-2-Band-plan.pdf
- **R3 plan**: IARU Region 3 band plans, November 2024, https://iaru-r3.org/wp-content/uploads/2025/01/R3-004-Band-Plans-IARU-Region-3.pdf, and the edition before it, https://www.iaru-r3.org/wp-content/uploads/2020/01/R3-004-IARU-Region-3-Bandplan-rev.2.pdf
- **ARRL plan**: https://www.arrl.org/band-plan
- **BoM**: Australian Bureau of Meteorology, Introduction to HF Radio Propagation, https://www.sws.bom.gov.au/Category/Educational/Other%20Topics/Radio%20Communication/Intro%20to%20HF%20Radio.pdf
- **RSGB**: Understanding LF and HF Propagation, https://rsgb.org/main/files/2012/10/Understanding_LF_and_HF_propagation.pdf
- **RSGB dipole**: https://rsgb.org/main/get-started-in-amateur-radio/antennas/your-first-antenna-the-half-wave-dipole/
- **EMC 4**: RSGB EMC Leaflet 4, Interference to Amateur Radio Reception, v1.0, https://rsgb.org/main/files/2019/09/EMC-Leaflet-4-Interference-to-Amateur-Radio-Reception-v1.0.pdf
- **EMC 7**: RSGB EMC Leaflet 7, Earthing and the Radio Amateur, basic version, April 2025, https://wiki.oarc.uk/_media/emc-leaflet-7-earthing-and-the-radio-amateur-basic-version-6.6-april-2025.pdf
- **P.533**: our own runs of the ITU's program for Recommendation P.533, tools/guide/forecast_bands.py: when each band brings stations from 300, 1500 and 5000 km
- **NOAA sun**: https://services.swpc.noaa.gov/json/solar-cycle/observed-solar-cycle-indices.json and predicted-solar-cycle.json, fetched in December 2026
- **ES**: https://en.wikipedia.org/wiki/Sporadic_E_propagation
- **WSJT-X**: the user guide of WSJT-X, chapter Protocols, https://raw.githubusercontent.com/WSJTX/wsjtx/master/doc/user_guide/en/protocols.adoc
- **marks**: data/stations/marks.csv: the usual places of FT8, FT4, JS8, WSPR, PSK31 and others, with its own sources in it
- **SM.1138**: ITU-R Recommendation SM.1138-3, https://www.itu.int/dms_pubrec/itu-r/rec/sm/R-REC-SM.1138-3-201910-I!!PDF-E.pdf: how much room each kind of signal needs
- **EiBi**: the shortwave schedule for the winter of 2026 to 2027, sked-b26.csv, http://www.eibispace.de/ (hobby list, the copy OX62's station lists are built from)

## start-here

### this-radio

- DESIGN.md: receives 0.1 to 55 MHz and 87.5 to 137 MHz, sends on 160 m to 6 m with up to 8 W, FM radio and airband are receive only, one receiver
- Manual: up to 8 W on outside power, 5 W on the battery
- https://www.worlddab.org/dab/spectrum-regulation (search extract): DAB is at 174 to 230 MHz (to 240 MHz in some countries)
- ITU RR, Article 5, the table of frequencies: medium wave broadcasting ends at 1 606.5 kHz in Region 1 and 1 705 kHz in Region 2, FM radio is 87.5 to 108 MHz, and aircraft are from 108 MHz (talking from 117.975 MHz)
- data/stations/aero.csv: aircraft on shortwave

### the-screen

- DESIGN.md, "The main screen": every part and its place, dim icons, the line where you are tuned
- maps/ui-parts.md: the newest line of the waterfall is at the top

### knobs

- DESIGN.md, "Knobs and buttons": both knobs, GEN, APP and its row with RX only last, the buttons on top, ATU held tunes the antenna, MSG sends
- Manual, pages 7 to 10: where everything is, the POWER button, PTT, the two band arrows; held for about a second it switches the radio off (spec/care.md says the same for OX62)
- src/radio/tuning.cpp and src/display: the steps of FST, and the short line under the digit that turns. data/settings.json: a voice starts with steps of 1 kHz, AM with 10 kHz

### antenna

- Manual: ANT is a BNC socket on the left side; the list of what is in the box has no antenna; no use in lightning weather; unplug the charger too
- https://wiki.radioreference.com/index.php/Basic_HF_Antennas (search extract): 20 or 30 feet of wire is enough for a start, away from sources of noise
- https://www.arrl.org/random-wires (search extract): a second wire on the ground side, laid around the room
- https://www.arrl.org/single-band-dipoles: a quarter wave is 234 feet divided by MHz, so 0.73 m at 98 MHz and 0.58 m at 122 MHz
- https://www.universal-radio.com/catalog/hamants/safeham.html: any overhead line can kill, keep far away. 16 CFR 1204.4, https://www.gpo.gov/fdsys/pkg/CFR-2014-title16-vol2/pdf/CFR-2014-title16-vol2-sec1204-4.pdf, the warning that has to be on antennas in the USA: let go, stay away, call the electricity company
- EMC 4: chargers, LED lamps and televisions as sources of noise, and keeping the antenna away from the house's wiring

### first-evening

- DESIGN.md: the band buttons end at FM radio and airband, List and its lists in Broadcasts, filled dot, the second page of apps with the button Apps, Explore
- https://www.nist.gov/node/1861401 (questions about WWV): the lower shortwave frequencies are best at night, the higher ones by day
- stations.db: most evening broadcasts are between 5.9 and 12.1 MHz
- R1, R2 and R3 plan: voice on 7.150 MHz in all three regions, LSB below 10 MHz
- https://rsgb.org/main/?p=6070: 40 m reaches nearby countries by day and the world at night
- marks: FT8 on 7.074 MHz, the same in every region
- spec/digital-modes.md: 15 seconds a turn, what a row shows. DESIGN.md: FT8 needs the clock right to about a second, and it is set over the internet

### handy

- DESIGN.md: Playback and what it does on the speaker, Memory under GEN, Memories, Wi-Fi under Connect, the battery's time left
- Manual: the charger, about 7 hours for a full charge, and that it can disturb reception

### licence

- ITU RR 18.1: no private person may set up or use a station that sends without a licence from the government of the country
- ITU RR 25.6: countries check what a future ham knows. ITU RR 17.1 to 17.3: countries forbid taking in and passing on messages that aren't for the public
- USA: https://www.law.cornell.edu/uscode/text/18/2511, (2)(g): anyone may listen to stations for the public, hams, ships and aircraft
- UK: https://www.legislation.gov.uk/ukpga/2006/36/section/48: not to learn, or pass on, the contents of messages that aren't for you
- Germany: https://dejure.org/gesetze/TDDDG/5.html: only messages for you, for radio amateurs, for the public or for an open group
- Ireland: https://revisedacts.lawreform.ie/eli/1926/act/45/revised/en/pdf, section 3, and https://www.comreg.ie/industry/radio-spectrum/spectrum-compliance/enforcement/ (search extract): having a radio needs a licence unless it is exempt
- DESIGN.md, "Transmitting": TX allowed is wider than some countries allow, RX only stops everything

## things-to-hear

### shortwave-stations

- stations.db: Channel 292 on 6070, World Music Radio on 5930, WRMI on 9395 and Shortwave Australia on 4835 kHz, all day; WWCR on 4840 kHz, 01:00 to 13:00 UTC; RNZ Pacific on 17675 kHz, 20:59 to 05:58 UTC
- https://www.channel292.de/: 6070 kHz still in use
- Table: the broadcast bands
- P.533 and BoM: below 10 MHz after dark, above it by day
- https://en.wikipedia.org/wiki/Interval_signal: stations play a short tune again and again
- EiBi's seasons (B26 ends on 28 March 2027, A26 ended on 25 October 2026): frequencies change twice a year
- spec/broadcasts.md: the app shows who is on now, the language and the country
- No source: most stations say their name on the full hour
- src/radio/tuning.cpp and src/display: the steps of FST, and the short line under the digit that turns. data/settings.json: a voice starts with steps of 1 kHz, AM with 10 kHz

### am-at-night

- BoM: the D region is there only in daylight and takes away the lower frequencies; at night the F region sends them back
- https://en.wikipedia.org/wiki/MW_DX (search extract): far stations at night, best in winter; people collect them
- stations.db, table local: BBC Radio 5 Live on 909 kHz from many places, WLW Cincinnati on 700 kHz with 50 kW
- https://radiotoday.co.uk/2026/07/bbc-radio-5-live-to-close-more-am-transmitters/: 909 kHz goes on, but transmitters close one by one, all by the end of 2027
- https://en.wikipedia.org/wiki/NHK_AM (search extract): Tokyo, 594 kHz, 300 kW, since 30 March 2026 under the name NHK AM
- https://www.acma.gov.au/sites/default/files/2026-07/3%20MF%20AM%20Radio%20in%20Frequency%20Order.pdf and the edition of February 2026 (search extract): ABC Melbourne, 774 kHz, 50 kW
- https://www.worlddab.org/news/17252/france:-last-am-transmitter-switched-off and https://www.worlddab.org/newsroom/17165/radio-nacional-de-espana-(rne)-switches-off-medium-wave (search extracts): France and Spain's public radio have left medium wave

### ocean-flights

- https://www.airnav.ie/AIRAC/2026-11-26-AIRAC/html/eAIP/EI-GEN-3.4-en-IE.html: Shanwick's frequencies and hours (5598 kHz all day, 8906 kHz 09:00 to 21:00 UTC), USB, position reports, SELCAL check
- NAT Doc 007 as quoted by https://en.wikipedia.org/wiki/North_Atlantic_Tracks and https://ops.group/blog/wp-content/uploads/2026/02/NAT-FLAS.pdf (search extracts): westbound 11:30 to 19:00 UTC, eastbound 01:00 to 08:00 UTC, both at 30 degrees west
- https://www.faa.gov/air_traffic/publications/atpubs/aip_html/part1_gen_section_3.4.html: what SELCAL is
- https://migflug.com/afterburner/hf-radio-and-selcal-explained-how-airliners-talk-across-oceans/ and https://en.wikipedia.org/wiki/SELCAL: two pairs of tones, about a second each with 0.2 seconds between them, and the tones' frequencies (picture and example)
- https://www.faa.gov/air_traffic/publications/atpubs/aip_html/part2_enr_section_7.1.html: with a data link, no voice reports are needed
- data/stations/aero.csv: 8867 kHz South Pacific, 11384 kHz Central West Pacific
- spec/broadcasts.md, spec/scanner.md: the list Aircraft, and HF aircraft in Scanner
- https://www.legislation.gov.uk/ukpga/2006/36/section/48: the United Kingdom's law, for "some countries don't allow listening"

### nearby-aircraft

- Table and https://en.wikipedia.org/wiki/Airband: 117.975 to 137 MHz for speech, in AM
- Worked out: the radio horizon is 4.12 times the square root of the height in metres, so 412 km from 10,000 m
- spec/scanner.md: the list Airband and Start. spec/flights.md: the aircraft around you, over the internet
- https://www.legislation.gov.uk/ukpga/2006/36/section/48: in the United Kingdom, listening to messages that aren't meant for you is an offence without authority
- https://www.faa.gov/air_traffic/publications/atpubs/aim_html/chap4_section_1.html: ATIS is a recording that repeats, with wind, clouds and runway

### pilot-weather

- https://www.airnav.ie/AIRAC/2026-11-26-AIRAC/html/eAIP/EI-GEN-3.5-en-IE.html: Shannon Volmet, 5505 and 8957 kHz all day, blocks of five minutes that start again every hour
- stations.db: Trenton 6754 kHz 00:30 to 11:00 and 15034 kHz 11:00 to 02:00 UTC; Hong Kong, Tokyo and Auckland on 6679, 8828 and 13282 kHz, at different minutes
- https://www.navcanada.ca/en/flight-planning/service-notices/2025-06-12-gander.aspx: Gander's Volmet ended, so it isn't named
- Worked out: a knot is 1.852 km/h
- spec/weather.md: the view Volmet
- http://www.mail-archive.com/hard-core-dx@hard-core-dx.com/msg67915.html (1 September 2026): Trenton pauses within the hour

### ships

- https://assets.publishing.service.gov.uk/media/697c7ec82ff8d10a830d5dab/MSI_Leaflet.pdf (2026): Cullercoats on 1925 kHz at 07:50 and 19:50, controlled by Humber. The leaflet's times are local, so the page says British time. EiBi has the same hours as UTC, which is wrong in summer
- https://www.weather.gov/marine/uscg_broadcasts: Chesapeake at 03:30, 09:30, 15:30 and 21:30 UTC, 8764 kHz at each of them, a synthesized voice, USB
- https://www.bom.gov.au/weather-and-climate/specialised-forecasts-and-observations/coasts-and-oceans/marine-weather-safety/weather-information-at-sea: Charleville on 8176 kHz at any time of day, warnings every hour
- stations.db: Taupo Maritime Radio on 6224 kHz at 09:03 and 21:03 UTC. https://www.linz.govt.nz/sites/default/files/2026-06/hydro_202627-almanac_ANTM-9_pdf_0.pdf (search extract): 6224 kHz is still one of its frequencies
- spec/weather.md: NavTex on 518 kHz, a station every 4 hours, and WeFax. DESIGN.md: nothing is received above 137 MHz

### time-signals

- https://www.nist.gov/pml/time-and-frequency-division/time-distribution/radio-station-wwv and .../radio-station-wwvh: frequencies, AM, a tick every second, the voices before each minute, the woman on WWVH first
- https://www.nist.gov/time-and-frequency-services/wwv-broadcast-outages (December 2026): both are on the air
- https://webtai.bipm.org/ftp/pub/tai/annual-reports/bipm-annual-report/TIMESIGNALS/timesignals_2025.pdf: RWM and BPM, their frequencies and hours, one beep a second in part of each hour
- https://nrc.canada.ca/en/certifications-evaluations-standards/canadas-official-time/nrc-shortwave-station-broadcasts-chu: CHU closed on 22 June 2026, so it isn't named
- DESIGN.md, Clock: Set from radio, with RWM or WWV

### number-stations

- https://priyom.org/number-stations: what they are, the one-time list, groups of numbers, and that they are believed to be for spies
- https://webarchive.library.unt.edu/eot2008/20090118012353/http:/www.fbi.gov/pressrel/pressrel01/092101.pdf (the FBI's statement of 21 September 2001) and https://www.fbi.gov/history/famous-cases/ana-montes-cuba-spy (search extracts): Ana Montes, military intelligence, Cuba, numbers over a shortwave radio
- stations.db: New Star on 13974 kHz at 12:00 to 13:00 UTC every day; lengths from 5 to 60 minutes
- https://priyom.org/number-stations/other/v13: New Star has days off
- https://priyom.org/number-stations/digital/hm01 and https://www.numbersoddities.nl/HM01-schedules.pdf: Cuba's HM01 has been silent since the end of August 2024, so it isn't on the page
- spec/broadcasts.md: the list Special, on now and next
- https://en.wikipedia.org/wiki/Numbers_station: the few times that a government spoke about them, and the court cases

### the-buzzer

- https://priyom.org/military-stations/russia/the-buzzer and its FAQ: 4625 kHz, all day, military, voice messages, sites near Saint Petersburg and Moscow
- https://en.wikipedia.org/wiki/UVB-76: about 25 buzzes a minute, 1.2 seconds each; the channel marker explanation; heard since the late 1970s, recorded in 1982
- data/stations/special_stations.csv: The Pip (5448 kHz by day, 3756 kHz at night), the letters and where each one stands

### ham-talk

- R1 plan and R3 plan: Morse at the low end, then digital, then voice; LSB below 10 MHz, USB above
- ITU RR 25.2A: amateurs in different countries may not hide the meaning of what they send
- IARU Ethics: CQ and reports
- data/stations/marks.csv: FT8 on 14.074 MHz
- spec/morse.md, spec/digital-modes.md, spec/activity.md: what the apps show
- No source: busiest at weekends

### beacons

- https://www.ncdxf.org/beacon/beaconschedule.html and https://www.iaru.org/on-the-air/beacons/: 18 places, five frequencies, 10 seconds each, 3 minutes a round, 22 words a minute, 100, 10, 1 and 0.1 watts, and which are off
- RSGB: the same, and that 0.1 W can be heard
- spec/bands.md: Beacons listens and names them

### pirates

- data/stations/special_stations.csv: Europe 6200 to 6340 kHz at weekends, the Dutch most evenings on 1611 to 1638 kHz, North America around 6925 kHz, any night and most at weekends
- stations.db: World Music Radio on 5930 kHz all day; Scandinavian Weekend Radio on 6170 and 11690 kHz
- https://www.swradio.net/: Scandinavian Weekend Radio sends mostly on the first Saturday of a month, not in every one
- ITU RR 18.1: no station without a licence
- No source: that some answer with a card. We found nothing we could use about pirates in Asia and the Pacific, so the page has none

## the-bands

### sun-and-sky

- BoM: the layers, absorption by day, higher frequencies by day and lower at night, more absorption in summer, the solar cycle
- https://www.swpc.noaa.gov/phenomena/ionosphere: sunlight makes the layers
- https://www.sidc.be/article/solar-cycle-25-reached-its-maximum-october-2024 and NOAA sun: the highest smoothed number, 160.9, was in October 2024; about 81 for December 2026; 8 for December 2030

### medium-wave

- Table: 526.5 to 1606.5 kHz, in Region 2 535 to 1705 kHz. https://en.wikipedia.org/wiki/AM_band (search extract): steps of 9 and 10 kHz
- BoM: ground waves reach about 100 km over land, 300 km over sea; absorption is greatest when the sun is active
- https://en.wikipedia.org/wiki/Longwave: since September 2026 only Romania, Poland, Algeria and Mongolia are left; 153 to 279 kHz
- spec/noise-finder.md: what the app does

### shortwave

- Table: 5900 to 6200, 7200 to 7450 (7300 to 7400 in Region 2), 9400 to 9900, 11600 to 12100, 13570 to 13870, 15100 to 15800, 17480 to 17900, 18900 to 19020, 21450 to 21850, 25670 to 26100 kHz, and the tropical bands
- P.533: hours and seasons
- stations.db: Latin America, China and the Pacific between 4750 and 5060 kHz

### 160m

- Table: 1800 to 2000 kHz, in Region 1 from 1810 kHz. ITU RR 5.96: above 1850 kHz only where a country allows it
- RSGB: needs darkness on the way, sunrise and sunset, a long antenna. BoM: less absorption in quiet years
- P.533, worked out for 2 MHz. Worked out: half a wave at 1.9 MHz is 79 m

### 80m

- Table: the end at 3800, 3900 and 4000 kHz. R1 plan, R3 plan: voices from 3600 kHz (Region 3 from 3535 kHz)
- RSGB: talk inside one country by day, far away in the dark. P.533: hours

### 60m

- Table and https://iaru-r1.org/: 5351.5 to 5366.5 kHz, secondary, 15 W e.i.r.p. R3 plan: USB for voice
- https://www.law.cornell.edu/cfr/text/47/97.303 and https://public-inspection.federalregister.gov/2026-00587.pdf: the American channels, their middles at 5332, 5348, 5373 and 5405 kHz, so in USB the radio is 1.5 kHz lower, and the shared piece since February 2026
- DESIGN.md: the BAND buttons go from 3.5 to 7 MHz, and Go to is in Memories. P.533: hours

### 40m

- Table: 7000 to 7200 kHz, in Region 2 to 7300 kHz, broadcasting above 7200 kHz elsewhere
- RSGB: near by day, far at night, near stations gone late at night. R1 plan: contests. P.533: hours

### 30m

- R1 plan: Morse and narrow digital only, no contests. R3 plan: some countries allow voice
- Table: secondary, the same in all regions. RSGB: open to somewhere nearly always. P.533: hours

### 20m

- Table and R1 plan: the edges and the parts, 14195 kHz for expeditions, 14230 kHz for pictures (marks.csv), the beacons
- RSGB: open by day, closes after dark. P.533: hours, and few stations from nearby

### 17m, 15m, 12m

- Table and R1 plan: the edges, where voices start, no contests on 18 and 24 MHz
- P.533 with 10, 60 and 150 sunspots, and NOAA sun: how much they need the sun, and where it stands
- RSGB: 15 and 12 m by season. ES: the thin patches in summer, which reach 12 m too

### cb

- https://docdb.cept.org/document/430 (ECC/DEC/(11)03) and https://en.wikipedia.org/wiki/Citizens_band_radio: 26.965 to 27.405 MHz, channels 9, 11 and 19, Australia's 8 and 11, 5 to 30 km
- https://www.law.cornell.edu/cfr/text/47/95.931: channel 9 is for emergencies in the United States
- spec/cb-channels.md: Germany's 80 channels, the 40 extra British ones, FM first in Europe and AM first in the Americas, one click a channel
- The set must be an approved one: ECC/DEC/(11)03 (search extract: equipment to EN 300 433) and the FCC's part 95. Other countries weren't looked up

### 10m

- NOAA sun: the picture. RSGB: silent in quiet years, open to all parts of the world in good ones, the beacons above 28.1 MHz
- https://www.arrl.org/news/a-summer-of-e-skip: May into July, a second small season in December, distances. ES: 800 to 2200 km, hardly tied to sunspots. BoM: mostly in summer, by day and in the early evening
- R1 plan: voices from 28.3 MHz, FM on 29.6 MHz (marks.csv)
- Turned round for the southern half of the world: "November to February" follows from "summer"

### 6m

- The same three for the thin patches
- Table: 50 to 54 MHz in Regions 2 and 3. ITU RR 5.166E, 5.167, 5.169 and 5.169A and https://iaru-r1.org/wiki/VHF: less in some countries of Asia, 50 to 54 MHz in many of Africa and Arabia, and 50 to 52 MHz or less in Europe
- data/stations/marks.csv: 50.313 MHz

### fm-radio

- Table: 87.5 to 108, 88 to 108 and 87 to 108 MHz. DESIGN.md: the radio starts at 87.5 MHz
- https://en.wikipedia.org/wiki/FM_broadcasting: 50 to 60 km, further from a height, and the two exceptions
- https://en.wikipedia.org/wiki/Tropospheric_ducting: calm, warm weather with high pressure, and fog. ES: the summer one, up to 2200 km
- https://en.wikipedia.org/wiki/FM_broadcast_band: odd steps of 0.2 MHz in the USA and others, 0.1 MHz elsewhere, Japan from 76 MHz

### airband

- Table: 108 to 117.975 MHz for navigation, 117.975 to 137 MHz for speech
- https://en.wikipedia.org/wiki/Airband: steps of 25 and 8.33 kHz, 118.010 is really 118.0083 MHz, and why AM
- Worked out: the radio horizon, as in nearby-aircraft

## signals

### ft8

- WSJT-X: 50 Hz wide, sent in turns of 15 seconds, readable far below what a voice needs; FT4: turns of 7.5 seconds, 83 Hz
- https://www.arrl.org/news/major-wsjt-x-upgrade-boosts-ft4-into-a-finished-protocol-for-hf-contesting (search extract): FT4 is made for contests
- marks: 14.074, 7.074, 3.573 and 28.074 MHz, FT4 on 14.080 and 7.0475 MHz
- https://raw.githubusercontent.com/WSJTX/wsjtx/master/doc/user_guide/en/tutorial-example3.adoc: what the two people send each other
- spec/digital-modes.md and DESIGN.md: the callsigns appear after each turn, the clock must be right to about a second and is set over the internet
- https://raw.githubusercontent.com/saitohirga/WSJT-X/master/doc/user_guide/en/make-qso.adoc: six messages in a usual contact, so a minute and a half

### morse

- ITU-R Recommendation M.1677-1, https://www.itu.int/dms_pubrec/itu-r/rec/m/R-REC-M.1677-1-200910-I!!PDF-E.pdf, as used in data/guide/sheets.json: the letters
- SM.1138: 100 Hz wide at 25 words a minute
- R1 plan and R3 plan: 7.030 MHz, and the first part of each band is for Morse
- https://www.ncdxf.org/beacon/ and https://www.ncdxf.org/beacon/beaconschedule.html: beacons on 14.100 MHz, a new one every 10 seconds
- DESIGN.md: the Morse app reads and has Practice

### voice

- SM.1138: a voice in SSB takes up to 2.7 kHz
- https://en.wikipedia.org/wiki/Single-sideband_modulation: half of the signal, more reach for the same power, and the voice that is too high or too low
- R1 plan: LSB below 10 MHz, USB above (60 m is USB too, and is left out here)
- ITU-R Recommendation M.1173-1, https://www.itu.int/dms_pubrec/itu-r/rec/m/R-REC-M.1173-1-201203-I!!PDF-E.pdf: ships and coast stations use only USB; aircraft: things-to-hear/ocean-flights above
- R1 plan, R2 plan, R3 plan: voice on 7.130, 7.200 and 14.200 MHz
- EiBi: Shannon on 5505 and 8957 kHz and Hong Kong, Tokyo and Auckland on 8828 kHz, day and night; Trenton on 6754 kHz, 00:30 to 11:00 UTC
- DESIGN.md: the button SSB changes between LSB and USB, the radio picks the mode as you tune
- src/radio/tuning.cpp and src/display: the steps of FST, and the short line under the digit that turns. data/settings.json: a voice starts with steps of 1 kHz, AM with 10 kHz
- things-to-hear/pilot-weather above: which Volmet never stops

### am

- https://en.wikipedia.org/wiki/Amplitude_modulation: a carrier that stays, the same sound on both sides
- SM.1138: 8 kHz for speech, more for music. Stations are 5 kHz apart on shortwave, 9 or 10 kHz on medium wave (the-bands/medium-wave)
- EiBi: Channel 292 on 6070, WRMI on 9395 and Shortwave Australia on 4835 kHz, all day
- https://www.nist.gov/pml/time-and-frequency-division/time-distribution/radio-station-wwv: WWV on 10 MHz, in AM, with a voice
- things-to-hear/am-at-night: 909 kHz and 594 kHz; airband: AM from 118 to 137 MHz

### fm

- ITU-R Recommendation BS.450-4, https://www.itu.int/dms_pubrec/itu-r/rec/bs/R-REC-BS.450-4-201910-I!!PDF-E.pdf, and SM.1138: music stations take about 180 to 200 kHz
- SM.1138: a voice in narrow FM takes up to 16 kHz; CB channels are 10 kHz apart (the-bands/cb)
- R1 plan and R3 plan: 29.600 MHz is the FM calling place
- the-bands/cb: channel 19, 27.185 MHz, in FM in Europe
- DESIGN.md: squelch is behind the volume knob, the mode is picked as you tune
- No source: how fast FM goes from clear to gone

### rtty

- https://www.arrl.org/w1aw-operating-schedule: hams use 45.45 baud
- https://en.wikipedia.org/wiki/Radioteletype: about 60 words a minute, two tones 170 Hz apart, how machines typed by radio
- https://www.sigidwiki.com/wiki/RTTY: about 250 Hz wide
- https://www.dwd.de/EN/specialusers/shipping/broadcast_en/broadcast_rtty_1_092023.pdf: 4583, 7646 and 10100.8 kHz, day and night, 50 baud, tones 450 Hz apart, reports in English and long lists of coded ones; EiBi has it in December 2026 too
- ARRL plan: RTTY on 14.070 to 14.095 and 7.080 to 7.125 MHz; R1 plan: 7.040 to 7.050 MHz; R3 plan: 7.040 MHz
- spec/digital-modes.md: Ham and Weather
- No source: how many RTTY stations there are on a day without a contest

### psk31

- https://www.arrl.org/psk31-spec: about 50 words a minute, about 60 Hz wide, for typing to each other
- https://www.arrl.org/files/file/Technology/tis/info/pdf/x9907003.pdf: Peter Martinez, G3PLX, England, on why he made it: live contacts, letter by letter. First printed in RadCom, December 1998 and January 1999
- marks: 14.070 MHz everywhere, on 40 m a different place in each region
- spec/digital-modes.md: the mark, moved with the big knob

### sstv

- https://www.sstv-handbook.com/download/sstv_04.pdf: 1500 Hz is black and 2300 Hz white, the beginning, the times: Robot 36 takes 36 s, Scottie S1 110 s, Martin M1 114 s
- R1 plan: 3.735, 7.165 and 14.230 MHz; R3 plan: the places for pictures there; ARRL plan: 3.845, 7.171 and 14.230 MHz
- ARISS's and AMSAT's news of 2025 and 2026, https://www.ariss.org/ (search extract): pictures from the space station on 145.800 MHz
- DESIGN.md: the radio receives up to 137 MHz on VHF

### weather-fax

- https://www.dwd.de/EN/specialusers/shipping/broadcast_en/broadcast_fax_092023.pdf: 3855, 7880 and 13882.5 kHz, 120 lines a minute, the hours
- https://www.weather.gov/media/marine/rfax.pdf: Northwood, Boston, Point Reyes and Japan, their frequencies and hours, 2 to 23 MHz in all
- EiBi: Northwood on 4610 and 8040 kHz and Japan on 3622.5, 7795 and 13988.5 kHz day and night, Boston and Point Reyes at set hours, all still there in December 2026
- https://www.weather.gov/media/notification/pdf_2026/pns26-48_commentsHF__RadioFax_Broadcast.pdf: the question to sailors of 9 June 2026. No decision was on https://www.weather.gov/notification/ on 31 December 2026
- spec/weather.md: Charts, and that the dial is 1.5 kHz below the station's own frequency

### navtex

- https://navcen.uscg.gov/node/228: 518 kHz, English, what is sent, ten minutes every four hours
- https://wwwcdn.imo.org/localresources/en/OurWork/Safety/Documents/Documents%20relevant%20to%20GMDSS/MSC.1-Circ.1403-Rev.2.pdf: ten minutes every four hours, 490 kHz for other languages, ZCZC at the start of a message and NNNN at its end
- https://www.itu.int/dms_pubrec/itu-r/rec/m/R-REC-M.625-4-201203-I!!PDF-E.pdf: 100 baud, each letter twice, 280 ms apart
- spec/weather.md: Ship warnings, and that the dial is 1 kHz below

### js8-wspr

- https://js8call.com/ and https://raw.githubusercontent.com/js8call/js8call/main/README.md: chatting with signals like those of FT8, in pieces of 15 seconds
- WSJT-X: WSPR sends callsign, place and power in 110.6 s, 6 Hz wide, four tones 1.46 Hz apart
- https://raw.githubusercontent.com/WSJTX/wsjtx/master/doc/user_guide/en/wspr.adoc: two-minute turns, and the reports that go to WSPRnet
- https://en.wikipedia.org/wiki/WSPR_(amateur_radio_software): you say it like whisper
- marks: 14.0956, 7.0386, 14.078 and 7.078 MHz

### olivia

- https://oliviadigitalmode.org/: 8/250, the usual places, how weak a signal may be
- https://en.wikipedia.org/wiki/Olivia_MFSK: 64 tones carry a block of letters; from it 88 letters a minute for 8/250 was worked out (three letters in 2.05 s)
- https://bpk.pzk.org.pl/2011/[05]Lacznosci-cyfrowe-na-falach-krotkich.pdf and https://adl612.oevsv.at/export/oevsv/technik-folder/oe5_vm/bin/Olivia_MixW.pdf (search extracts): Pawel Jalocha, SP9VRC, a Polish ham; named after his daughter Olivia. Sources give 2003, 2004 and 2005 as the year, so the page gives none
- https://nw7us.us/olivia01/Freq_de_Olivia_01.jpg, the chart of calling frequencies that https://oliviadigitalmode.org/ links to (July 2023), and https://en.wikipedia.org/wiki/Olivia_MFSK: the dial at 14.0715, 14.106 and 7.0715 MHz, the signal 1.5 kHz higher. An older list and marks have 14.071 and 14.107 MHz. R2 plan for 7.0385 MHz

### hfdl

- https://raw.githubusercontent.com/szpajder/dumphfdl/master/etc/systable.conf: the 16 ground stations with their frequencies; EiBi has them in December 2026 too
- https://www.sigidwiki.com/wiki/High_Frequency_Data_Link_(HFDL): about 2.4 kHz wide, USB, 1440 Hz
- https://docs.airframes.io/docs/technology/hfdl/intro: places and messages, for airlines and air traffic control, far from other radio
- spec/digital-modes.md: within 20 Hz, BAND steps through a station's frequencies, the list of aircraft
- start-here/first-evening: lower frequencies at night, higher by day

### wide-noises

- https://www.iaru-r1.org/spectrum/monitoring-system/iarums-wiki/radars/: the radars of Russia (40 sweeps a second), Britain on Cyprus (20 kHz, 25 or 50 sweeps), China (10 to 160 kHz, 10 to 67 sweeps) and Iran (45 kHz, near 28 MHz, over 100 sweeps), and on which bands they are heard
- https://www.dst.defence.gov.au/innovation/jindalee-operational-radar-network (search extract): Australia's radar, which finds aircraft and ships 1000 to 3000 km away by way of the sky
- https://www.sigidwiki.com/wiki/Digital_Radio_Mondiale_(DRM): mostly 10 kHz wide; EiBi: over a hundred entries this winter, marked DIGITAL. DESIGN.md: no DRM among the radio's modes
- https://www.arrl.org/power-line-noise: noise from electrical things nearby. DESIGN.md: Noise finder
- https://armyrecognition.com/news/army-news/2026/u-s-navy-extends-rothr-long-range-radar-to-2031-with-212m-raytheon-sustainment-contract and https://en.wikipedia.org/wiki/Over-the-horizon_radar: the USA have such radars too

### steady-lines

- https://arrl.org/files/file/RFI/WHAT%20IS%20IT.pdf: chargers and other small supplies: every 10 to 200 kHz, with a hum, slowly moving, mostly from the listener's own home
- EMC 4: steady and wandering tones, switch things off one at a time
- spec/birdies.md: what a birdie is, and that the antenna comes off for the search. DESIGN.md: Notch is under DFN

## antennas

### what-it-does

- https://en.wikipedia.org/wiki/Loop_antenna: below about 10 MHz the noise from outside is stronger than the receiver's own, so small antennas are enough for listening
- IARU Ethics, chapter 6: chargers, LED lamps and solar equipment make noise
- Manual: the socket is BNC, 50 ohm
- Worked out: a wave in metres is 300 divided by MHz, so half a wave at 14.15 MHz is 10.6 m in free air, and about 10.1 m of wire

### first-wire

- RSGB dipole: 143 divided by MHz, cut long and shorten, coax of 50 ohm, high voltage at the ends, ends at least 3 m up, sloping ends, best spot too low means too long
- data/guide/sheets.json, wire-lengths: the lengths agree with it
- DESIGN.md: Antenna check sends, and only after Start

### small

- https://www.darc.de/fileadmin/filemounts/distrikte/c/Tagung_2023/Text_AFU_M_March_2023_15p-HB9CVQ.pdf: short antennas on cars, at best about 15% on 40 m and 5% on 80 m. One paper only
- https://www.arrl.org/news/view/tuning-electrically-short-antennas-for-field-operation-is-research-topic: a whip needs its other half, radials of a quarter wave, one to four of them
- https://rsgb.org/main/get-started-in-amateur-radio/antennas/end-fed-wire-antennas/: one support, a tuner, a wire on the ground, more noise from the house
- https://en.wikipedia.org/wiki/Loop_antenna: a small sending loop has high voltages, and is tuned again for each move. Worked out for loops of copper from 7 to 21 MHz: more than a thousand volts with a few watts
- Manual: an antenna with one arm needs a ground connection

### earth

- https://www.arrl.org/grounding: three jobs that need different things: the mains, lightning, and the antenna; which antennas need it, and that a few wires do better than a rod
- https://www.arrl.org/random-wires (search extract): a second wire for listening
- EMC 7: never take off or misuse the mains earth, and why an earth of your own can become dangerous in a house whose earth comes with the supply: ask an electrician
- Manual: ground the antenna and the radio properly, and unplug in lightning weather
- No source: not to use a gas pipe. We took it as a matter of course

### height

- https://www.qsl.net/aa3rl/ant2.html: a table of the angle for each height: half a wave gives 28 degrees, a quarter wave or less goes straight up, and low down the direction hardly matters
- https://antenna2.github.io/cebik/content/wire/nvisht.html: low wires for short distances
- https://en.wikipedia.org/wiki/Near_vertical_incidence_skywave: 0 to 650 km, on 1.8 to 8 MHz
- RSGB dipole: strongest to both sides, the middle in the highest place

### swr

- https://www.arrl.org/files/file/Technology/tis/info/pdf/q1106037.pdf: a table of how much power comes back: 4% at 1.5, 11% at 2, 25% at 3
- https://en.wikipedia.org/wiki/Antenna_tuner: a tuner changes what the radio sees, not the antenna or the cable's losses
- IARU Ethics, 20.1: the dummy load
- DESIGN.md, spec/antenna-check.md and maps/radio-chip.md: the limits 2 and 4, 1 watt, Start, Keep, and that OX62 lowers the power with a bad fit

### safe

- https://rsgb.org/main/get-started-in-amateur-radio/antennas/antenna-safety/: power lines, twice the height, not alone
- 16 CFR 1204.4, https://www.gpo.gov/fdsys/pkg/CFR-2014-title16-vol2/pdf/CFR-2014-title16-vol2-sec1204-4.pdf, the warning that has to be on antennas in the USA: let go, stay away, call the electricity company
- https://www.osha.gov/sites/default/files/publications/electrical_safety.pdf: treat overhead lines as live
- https://www.weather.gov/safety/lightning-safety-overview, https://www.weather.gov/safety/lightning-tips and https://www.weather.gov/safety/lightning-indoors: if you hear thunder you're in reach, go indoors, 30 minutes, unplug before the storm
- IARU Ethics, 6.2 and 6.4: burns with low power too, the ends are worst, out of reach, static, unplug when not in use
- Manual: not in lightning weather, the charger too; don't touch the antenna while sending; very hot after sending for long, as with FT8, so 5 W or less
- https://hpfriedrichs.com/radioroom/bleeder/rr-bleeder.htm: wind and dust charge a wire, and a path to the ground drains it

## ham-radio

### what-it-is

- ITU Handbook 52: what it's for, no money, help in disasters, most astronauts are licensed
- IARU Ethics: the word ham, 20 m by day, 40 m, where voices and Morse are
- https://rsgb.org/main/?p=21977 and https://www.bundesnetzagentur.de/DE/Fachthemen/Telekommunikation/Frequenzen/SpezielleAnwendungen/Amateurfunk/start.html: no licence needed for listening to hams. Countries with rules of their own: the lines under start-here/licence
- data/stations/marks.csv: voices around 14.200 and 7.150 MHz, Morse around 14.030

### licence

- https://www.iaru.org/reference/member-societies/: the list
- ITU Handbook 52: a licence from your own country, an exam, levels, agreements for travel
- UK: https://rsgb.org/main/faq-2/exam-candidates-faq/: three levels, 26 questions, no lowest age
- USA: https://www.arrl.org/getting-licensed and https://www.law.cornell.edu/cfr/text/47/97.503: three levels, 35 questions, 26 right
- Germany: the Bundesnetzagentur page above: classes N, E and A; N on 10 m, 2 m and 70 cm
- Japan: https://www.tele.soumu.go.jp/e/sys/operator/obtain/index.htm (any age, courses), https://www.jarl.org/English/2_Outline/A-2-0.htm (four classes; an old page), https://kids.gakken.co.jp/en/shinro/shikaku/license027/ (a course for the 4th class), https://www.soumu.go.jp/main_content/001099557.pdf (no course for the highest class)

### callsigns

- ITU RR, 19.68 to 19.69: how a ham callsign is built
- https://rsgb.org/main/operating/licensing-novs-visitors/international-prefixes/ and stations.db: JA, VE, DL, VK, G, K, N, W, EA
- IARU Ethics, 12.2 and 18.2 to 18.4: /P, /M, /MM, /AM, a visitor's prefix in front, rules differ
- DESIGN.md and spec/logbook.md: HamQTH fills in name and place. https://www.hamqth.com/: the account is free

### first-contact

- IARU Ethics, chapters 12, 13 and 15: the order of a contact, asking twice, callsign once
- DESIGN.md: the ATU button, New in Logbook, RX only under APP
- data/guide/sheets.json, first-contact: the lines

### manners

- IARU Ethics, chapters 9, 12, 13 and 15: listening, callsign every 5 to 10 minutes, pauses, pile-ups, subjects to leave out, no music and no selling, speed in Morse, staying calm
- IARU Ethics, the lines on business and broadcasting, and ITU RR, Article 25: no money, no broadcasting

### low-power

- https://www.qsl.net/ta2mbd/help/sysop/other_docs/Technical_Recommendation.pdf (IARU Region 1, R.1) and https://en.wikipedia.org/wiki/S_meter: an S unit is 6 dB. Worked out: 100 W against 8 W is 11 dB, so 1.8 S units
- https://en.wikipedia.org/wiki/QRP_operation: 5 watts, many sets have 100. https://www.arrl.org/qrp-dxcc: the award
- IARU Ethics, 14.2: FT8 copes with weak signals
- marks and the R2 plan: the low power frequencies. https://www.law.cornell.edu/cfr/text/47/97.305: voices only from 7.125 MHz in the USA, so 7.285 MHz in the Americas
- DESIGN.md and spec/settings.md: 8 W, 5 W on battery, Speech compression

### hills-and-parks

- https://en.wikipedia.org/wiki/Summits_On_The_Air and https://www.arrl.org/radio-operating-from-summits: 4 contacts. SOTA's own site couldn't be read
- https://docs.pota.app/docs/rules.html: 10 contacts in one UTC day
- https://wwff.co/wwff_cont/uploads/2025/09/WWFF-Global-Rules-V_5.10.pdf: 44 contacts, more than one visit, listeners' certificates
- spec/activity.md and spec/logbook.md: Show, Hills and parks, Your hill or park, midnight UTC, ADIF
- IARU Ethics, 18.2: ask, and leave nothing behind

### logging

- https://lotw.arrl.org/lotw-help/frequently-asked-questions/ and https://www.arrl.org/logbook-of-the-world: LoTW. https://www.arrl.org/dxcc: 100 countries
- https://clublog.org/about.php: Club Log
- https://www.qrz.com/i/subscriptions.html: a program needs a paid subscription for the QRZ logbook
- eQSL: only read about on other sites (essexham.co.uk, electronics-notes.com), because eqsl.cc didn't let us in
- https://rsgb.org/main/get-started-in-amateur-radio/operating-your-new-station/how-to-send-and-receive-qsl-cards/: the bureau, cheap and slow
- https://en.wikipedia.org/wiki/QSL_card: cards from broadcast stations for listeners
- DESIGN.md, Logbook: what it does by itself, Sites, Heard

## problems

### no-sound

- DESIGN.md: the volume knob steps through volume, squelch and RF gain; Playback and back to live
- spec/settings.md: Bluetooth headphones mute the speaker, the Speaker switch in Tone and levels, Side socket
- Manual: S/P on the right side is a 3.5 mm stereo socket, and a mono plug can mean no sound or a short circuit

### noise

- EMC 4: what makes noise, listening on batteries while things are switched off one at a time, on and off again to be sure, noise rising towards 2 MHz, moving the antenna away from the house's wiring
- Manual, page 10: the charger that comes with the radio can disturb reception
- DESIGN.md: Noise finder and Hunt, the DFN button

### noise-kinds

- EMC 4: power supplies make peaks at even steps that drift, fast internet on phone lines an even hiss with an edge, and solar panels noise that follows the sun
- https://rsgb.org/main/technical/emc/emerging-emc-problems/: internet through the mains leaves the ham bands out
- https://www.arrl.org/power-line-noise and https://nediv.arrl.org/rfi-troubleshooting-guide/: a buzz at twice the mains frequency, stronger on low frequencies; dimmers, motors, bad joints on power lines
- https://arrl.org/files/file/RFI/WHAT%20IS%20IT.pdf: the steps of small power supplies
- spec/birdies.md: what the radio makes itself. BoM and RSGB: lightning, by night and on the low bands

### noise-hunt

- EMC 4 and https://nediv.arrl.org/rfi-troubleshooting-guide/: a small receiver on its battery, a short antenna when you get nearer, higher frequencies close by, wires that carry noise along
- https://www.arrl.org/power-line-noise: note the pole, never hit it, tell the electricity company; it isn't always the pole you think
- spec/noise-finder.md: Hunt, Mark, Band

### not-clear

- R1, R2 and R3 plan: LSB below 10 MHz, USB above, USB on 60 m
- Ships: ITU-R M.1173-1, https://www.itu.int/dms_pubrec/itu-r/rec/m/R-REC-M.1173-1-201203-I!!MSW-E.docx, only the upper side band. Search extract. Aircraft: data/stations/aero.csv, made from ITU RR Appendix 27, gives USB frequencies
- Worked out: what you hear in USB is the signal minus the dial, and in LSB the dial minus the signal. So squeaky means turn up in USB and down in LSB
- tools/guide/make_examples.py, make_voice: the order of the four parts of voice.flac
- src/radio/tuning.cpp and src/display: the steps of FST, and the short line under the digit that turns. data/settings.json: a voice starts with steps of 1 kHz, AM with 10 kHz

### nobody-answers

- DESIGN.md: RX only, TX allowed, the meter while sending, lower power with a bad match, Split, Bands
- IARU Ethics 15 and 15.2: call once with the full callsign, wait, not over a contact; "up" means it listens higher
- Worked out: 8 W is 11 dB below 100 W; an S unit is 6 dB, see the sheet "reports"
- https://pskreporter.info: stations that hear you are shown on a map. Answers on 31 December 2026
- Manual, Important tips: the radio gets very hot when it sends for long, as with FT8, so 5 W or less

## words

What the radio shows and does (AGC, ATT, ATU, Break-in, Compression, DNF, Filter, Hotspot, MCP, Memory, NB, Notch, NR, OX62, Playback, PRE, PTT, RF gain, RIT, RX, Split, Squelch, Step, Terminal, TX, VFO, VOX, Waterfall, WFM, XIT, and each line that names an app): DESIGN.md, data/settings.json and spec/. The rest:

- 59, 599, RST, Report: IARU Ethics, 13.4, and https://en.wikipedia.org/wiki/R-S-T_system
- 73, DE, K, OM, CQ: IARU Ethics, table 10-B, and https://en.wikipedia.org/wiki/Morse_code_abbreviations
- 44, WWFF: the WWFF rules above, and https://wwff.co/rules/
- All Q codes: IARU Ethics, table 10-A, and ITU-R M.1172, https://www.itu.int/dms_pubrec/itu-r/rec/m/R-REC-M.1172-0-199510-I!!PDF-E.pdf. Q code itself: https://en.wikipedia.org/wiki/Q_code (1909, British ships)
- Activator, POTA, SOTA: the pages under hills-and-parks above
- ADIF: https://www.adif.org/317/ADIF_317.htm
- AGC: https://en.wikipedia.org/wiki/Automatic_gain_control and https://www.arrl.org/files/file/Education/HRLM%20Online%20Glossary.pdf
- Airband: ITU RR, Article 5: 117.975 to 137 MHz. Countries where listening isn't allowed: start-here/licence above
- AM, FM, SSB, LSB, USB, Mode, Band plan, Contest, DX, DXpedition, Net, Over, Phonetic, Pile-up, Ragchew: IARU Ethics. USB on 60 m: the IARU band plans
- Beacon: https://www.ncdxf.org/beacon/: 18 of them
- CB: spec/cb-channels.md, and https://www.law.cornell.edu/cfr/text/47/95.335 (approved sets only, USA); other countries as under the-bands/cb
- Club Log, eQSL, LoTW, QRZ, QSL, HamQTH: the pages under logging above
- dB, dBm, S unit: IARU Region 1, R.1 (S9 is -73 dBm up to 30 MHz, 6 dB a step). Worked out: S1 is -121 dBm
- DXCC: https://www.arrl.org/dxcc: 100 countries. The 340 entries were counted in stations.db
- Fading, Skip, HF, VHF, Shortwave, Ionosphere: https://www.swpc.noaa.gov/phenomena/ionosphere (80 to 600 km), https://www.weather.gov/jetstream/ion and https://en.wikipedia.org/wiki/Skip_distance
- Flare: https://www.swpc.noaa.gov/noaa-scales-explanation: shortwave silent on the day side, M and X
- FT8, WSPR, JS8, Olivia, PSK31, RTTY, SSTV, Digital modes: IARU Ethics, chapter 14; ITU Handbook 52, 2.5; https://en.wikipedia.org/wiki/WSPR_(amateur_radio_software); https://en.wikipedia.org/wiki/Olivia_MFSK; https://en.wikipedia.org/wiki/Radioteletype; https://www.sigidwiki.com/wiki/FT8 (15 seconds, and JS8 as its variant; search extract)
- Grey line: https://en.wikipedia.org/wiki/Greyline and https://en.wikipedia.org/wiki/Gray_line_propagation
- Grid square: https://en.wikipedia.org/wiki/Maidenhead_Locator_System. Worked out: IO91 is 139 by 111 km, and IO91WM holds the middle of London
- HFDL: https://en.wikipedia.org/wiki/High_Frequency_Data_Link
- IARU: https://www.iaru.org/
- ITU region: ITU RR, 5.2 to 5.9
- K index: https://www.swpc.noaa.gov/products/planetary-k-index: 0 to 9, a storm from 5
- Long wave: https://en.wikipedia.org/wiki/Longwave: ground waves, and as of September 2026 only Romania, Poland, Algeria and Mongolia still broadcast
- Medium wave: the sources of the-bands/medium-wave
- NavTex: https://en.wikipedia.org/wiki/Navtex: 518 kHz in English
- Number station: https://en.wikipedia.org/wiki/Numbers_station and https://www.fbi.gov/history/famous-cases/ana-montes-cuba-spy: the court cases, and the few governments that have spoken about them
- Antenna, Radial, Whip, Dipole, Coax, Dummy load, Earth, Static, SWR, Wavelength: the pages under antennas above
- SELCAL, ATIS: things-to-hear/ocean-flights and nearby-aircraft above
- SNR: IARU Ethics, 14.2.2
- Solar flux, Sunspots: https://www.swpc.noaa.gov/phenomena/f107-cm-radio-emissions; quiet at about 70 and 200 at a strong peak: https://www.spaceweathertracker.com/learn/f10-7 (search extract)
- Squawk: https://en.wikipedia.org/wiki/Transponder_(aeronautics): 7700
- UTC: https://www.nist.gov/pml/time-and-frequency-division/how-utcnist-related-coordinated-universal-time-utc-international: Zulu
- Volmet: https://en.wikipedia.org/wiki/VOLMET
- Watt: DESIGN.md, and http://www.eibispace.de/dx/README.TXT: shortwave broadcasters with 100 to 500 kW
- WeFax: https://www.weather.gov/media/marine/rfax.pdf and https://en.wikipedia.org/wiki/Radiofax (120 lines a minute, about ten minutes a map; search extract)
- WPM: https://www.arrl.org/code-practice-files: practice from 5 to 40; the beacons send at 22
- Common knowledge, not looked up one by one: Contact, Iambic, Key, Paddle, Transverter, Spot, SWL, Birdie, Carrier, Decoder

## sheets

- **alphabet**: ITU-R M.1677-1, https://www.itu.int/dms_pubrec/itu-r/rec/m/R-REC-M.1677-1-200910-I!!PDF-E.pdf, for the Morse; IARU Ethics, chapter 11, for the words (they are those of ITU RR Appendix 14, which wasn't read itself)
- **first-contact**: IARU Ethics, 12.5 and chapter 15: ask twice whether the frequency is in use, then call. The name and the town are made up
- **q-codes**: IARU Ethics, the table of Q codes, and ITU-R M.1172, https://www.itu.int/dms_pubrec/itu-r/rec/m/R-REC-M.1172-0-199510-I!!PDF-E.pdf
- **reports**: IARU Ethics, the RST tables. The meter: IARU Region 1 VHF Handbook 10.03, https://www.iaru-r1.org/wp-content/uploads/2026/02/VHF_Handbook_V10_03_final.pdf, page 104: S9 is -73 dBm below 30 MHz and an S unit is 6 dB
- **short-forms**: IARU Ethics, the table of abbreviations, ITU-R M.1172, and https://ema.arrl.org/arrl-nts-communications-procedures-and-phonetics (73, OM)
- **numbers**: ITU-R M.1677-1
- **this-radio**: DESIGN.md, "Knobs and buttons"; tools/guide/check_guide.py compares the two. "Power, held, switches off" is from the manual and spec/care.md
- **wire-lengths**: https://www.arrl.org/single-band-dipoles: half a wave in feet is 468 divided by MHz, a little more to begin with, then trim. The frequencies are close to the middle of each band, or of its part for all regions; the metres are the feet times 0.3048

## Pictures and examples

- tools/guide/draw_start.py: what-it-hears, the-screen, the-front (its layout after the Manual, page 8), a-first-wire, side-bands, noise-kinds
- tools/guide/draw_antennas_ham.py: the pictures of Antennas and Ham radio. ham-card uses the made-up callsign DL0CALL, as the design's pictures do
- tools/guide/draw_bands.py: the pictures of Things to hear and The bands, and the four examples hear-*. WWV's sound follows NIST Special Publication 432, https://nvlpubs.nist.gov/nistpubs/Legacy/SP/nistspecialpublication432e2002.pdf (1000 Hz, 5 milliseconds a tick, 0.8 seconds on the minute, no tick on second 59, a tone in between), without the voice that you'd hear before the minute. The Buzzer's sound only has the right rhythm: 1.2 seconds on, 1.2 off
- tools/guide/make_examples.py: the pictures and examples of Signals, from made-up words, so what the text says about them comes from there. The voices are those of flite, a free speech program

Nothing was recorded, and there is no real station, no real aircraft's code and no real callsign in any of them. All examples are equally loud, -20 LUFS as ITU-R BS.1770, https://www.itu.int/rec/R-REC-BS.1770/, measures it.
