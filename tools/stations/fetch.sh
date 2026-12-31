#!/bin/sh
# Downloads what the station lists are made from: fetch.sh FOLDER. The UK's local stations are not among them: a person
# has to fetch those, see the README.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$1"
cd "$1"

get() {  # get FILE ADDRESS
	curl --fail --silent --show-error --location --retry 3 --max-time 600 --output "$1.new" "$2" && mv "$1.new" "$1"
}

# The shortwave timetable has a new file each season, from the last Sunday of March and of October. For the first days of
# a season there may be none yet, and the last one is better than nothing. The site's https certificate has expired.
seasons=$(python3 -I - <<'EOF'
import datetime
def last_sunday(year, month):
    day = datetime.date(year, month, 31)
    return day - datetime.timedelta(days=(day.weekday() + 1) % 7)
day, found = datetime.date.today(), []
while len(found) < 2:
    summer = last_sunday(day.year, 3) <= day < last_sunday(day.year, 10)
    year = day.year - (not summer and day.month < 6)
    name = "%s%02d" % ("a" if summer else "b", year % 100)
    if name not in found:
        found.append(name)
    day -= datetime.timedelta(days=30)
print(*found)
EOF
)
rm -f sked-*.csv
for season in $seasons; do
	get "sked-$season.csv" "http://www.eibispace.de/dx/sked-$season.csv" && break
done

get cty.dat https://www.country-files.com/bigcty/cty.dat

places="&dist=&dlat2=&mlat2=&slat2=&dlon2=&mlon2=&slon2="
get us_am.txt "https://transition.fcc.gov/fcc-bin/amq?state=&call=&city=&freq=530&fre2=1700&type=0&facid=&class=&list=4$places&size=9"
get us_fm.txt "https://transition.fcc.gov/fcc-bin/fmq?call=&arn=&state=&city=&freq=0.0&fre2=107.9&serv=&vac=&facid=&asrn=&class=&list=4$places&NS=N&EW=W&size=9"
rm -f local_us.csv
python3 -I "$here/make_list.py" --fm us_fm.txt --am us_am.txt -o local_us.csv

get cities500.zip https://download.geonames.org/export/dump/cities500.zip
unzip -o -q cities500.zip cities500.txt
get admin1CodesASCII.txt https://download.geonames.org/export/dump/admin1CodesASCII.txt
get countryInfo.txt https://download.geonames.org/export/dump/countryInfo.txt
rm -f cities500.zip us_am.txt us_fm.txt
