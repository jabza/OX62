# The station lists

The radio has two lists, both SQLite files that it only reads:

| File | What it holds | Where it comes from |
|---|---|---|
| `stations.db` | Who is on which frequency and when, local FM and AM stations, and whose country a callsign is | The system, or a newer one from **Settings > System > Updates > Station lists** |
| `towns.db` | Towns, with their place, country and time zone | The system only |

They are made, so they aren't in git:

```
tools/stations/fetch.sh inputs                                  # downloads about 40 MB
python3 -I tools/stations/make_stations.py inputs outputs       # 5 seconds
```

**In a build**, give CMake the folder that `fetch.sh` filled, and it makes and installs both:
`cmake -DOX62_STATION_INPUTS=/path/to/inputs ...`. Without it the radio starts with no lists, and shows only your Memories
and the band plan.

## Offering radios a newer list

1. Run both commands above. Add `--last OLD/stations.db` to the second: it stops if the new list is much shorter, which means that a
   source changed its format.
2. Sign it: `tools/stations/sign.sh outputs/stations.db SECRET-KEY os/keys/release.crt`. That writes `stations.db.sig`.
3. Put both files in the GitHub release called `stations`, in place of the ones there.

A radio takes the list only if the signature is good, the file is whole, and it is newer than the one it has.
It looks in the repository it was built from. A build on GitHub knows which one that is, any other is told with
`cmake -DOX62_REPOSITORY=owner/name`.

**The signature** is a file of its own: a detached CMS signature (RFC 5652) in DER form over the exact bytes of `stations.db`, with
SHA-256, and with the signer's certificate in it. It is made with the key that signs OX62's updates, and the radio checks it against the
same certificate, `/etc/rauc/keyring.pem`. The date on the certificate doesn't count, because the radio's clock can be wrong.

## What is kept by hand, in `data/stations`

| File | What | When to look at it |
|---|---|---|
| `special_stations.csv` | Time signals, markers, jammers and the like | At each new season, on the last Sunday of March and of October |
| `priyom/number_stations.csv` | Number stations | At each new season, on the last Sunday of March and of October |
| `local_uk.csv` | The UK's transmitters | A few times a year. Their regulator's site doesn't allow programs, so **a person** has to download the file "TxParams" in a browser. Then `make_list.py --uk TxParams.xlsx -o data/stations/local_uk.csv` |
| `marks.csv` | Calling frequencies, and where the digital modes are | When a band plan changes |
| `aero.csv` | Aircraft frequencies on HF | Every few years |
| `words.csv` | What the timetable's codes for countries, languages and areas mean | When a name shows up as a code |
| `dxcc.csv` | Flags and shorter names for the countries of callsigns | When a new country appears |

## Whose work this is

These belong on the radio's page of licences and sources.

- Shortwave timetable: EiBi list by Eike Bierwirth, www.eibispace.de.
- Special stations: EiBi, ITU monitoring reports, NCDXF/IARU, shortwavedx.blogspot.com.
- Number stations: Priyom.org, CC BY-NC-SA 4.0. That licence is not for money and not OX62's, so they have a folder of their own.
  Whoever sells OX62 leaves `data/stations/priyom` out; the lists are also made without it.
- US local stations: FCC.
- UK local stations: Contains public sector information licensed under the Open Government Licence v3.0.
- Callsigns: `cty.dat`, Copyright (c) 1994- Jim Reisert AD1C, MIT licence.
- Towns: GeoNames, geonames.org, CC BY 4.0.
