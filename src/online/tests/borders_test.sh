#!/bin/bash
# That what comes from the internet stays where it's looked at, and can't send: borders_test.sh SOURCE_FOLDER
set -u
wrong=0

# Prints the lines that are where they must not be.
look() { # SOURCE_FOLDER
    cd "$1/src/online" || exit 1
    all=(--include=*.cpp --include=*.hpp)
    # Nothing here sends with the radio, or asks anybody else to.
    grep -rnE 'Door::send|\.send\("|"hold"' . "${all[@]}" | grep -vE '^\./tests/'
    # Only Borrow takes the radio, and it never leaves out that nothing may be sent meanwhile.
    grep -rnE '"(borrow|give_back|tune|filter|receive|vfo|mode_set)"' . "${all[@]}" | grep -vE '^\./(borrow\.cpp|([a-z]+/)?tests/)'
    grep -q '{"no_sending", true}' borrow.cpp || echo "borrow.cpp: sending isn't blocked"
    # Only the fetcher opens anything to the internet, and only sites.cpp knows where the sites are.
    grep -rnE '#include <(curl/|netdb\.h|sys/socket\.h)|\b(socket|connect|getaddrinfo|sendto)\(' . "${all[@]}" | grep -vE '^\./(fetch/|tests/)'
    grep -rnE '"(https?|udp)://' . "${all[@]}" | grep -vE '^\./(fetch/sites\.[ch]pp|([a-z]+/)?tests/)'
    # Answers are only read with what hostile.hpp has for it, which takes any nonsense.
    grep -rnE 'json::parse\(' . "${all[@]}" | grep -vE '^\./(hostile\.cpp|([a-z]+/)?tests/)'
    # Nobody turns off what makes sure that a site is the real one.
    grep -rnE 'SSL_VERIFY|INSECURE|verify_none' . "${all[@]}"
    # The parts don't know each other.
    for part in */; do
        part=${part%/}
        case $part in fetch | sky | tests) continue ;; esac
        for other in */; do
            other=${other%/}
            case $other in fetch | sky | tests | "$part") continue ;; esac
            grep -rnE "#include \"([^\"]*/)?$other/" "$part" "${all[@]}"
        done
    done
}

found=$(look "$1")
[ -z "$found" ] || { echo "This belongs somewhere else:" && echo "$found" && wrong=1; }

# The same with one of each planted, so that a pattern that finds nothing any more is noticed.
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
mkdir -p "$dir/src/online"/{activity,bands,fetch,sky}
cd "$dir/src/online" || exit 1
echo '{"why", why}, {"touch", "end"}' >borrow.cpp
echo 'radio.send("start", {});' >bands/a.cpp
echo 'radio.listen("tune", {});' >bands/b.cpp
echo 'const int fd = socket(AF_INET, SOCK_STREAM, 0);' >activity/c.cpp
echo 'fetch("https://example.org/");' >activity/d.cpp
echo 'const json j = json::parse(body);' >activity/e.cpp
echo 'curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L);' >fetch/transfer.cpp
echo '#include "../bands/beacons.hpp"' >activity/f.cpp
echo 'socket(AF_INET, SOCK_STREAM, 0);' >fetch/fine.cpp
planted=$(look "$dir")
[ "$(echo "$planted" | wc -l)" = 8 ] || { echo "Of the 8 that were planted this was found:" && echo "$planted" && wrong=1; }
exit $wrong
